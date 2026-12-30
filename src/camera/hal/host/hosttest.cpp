/* runs the HAL on the PC with a made-up framework: requests, results, sizes, JPEGs, flush, flash, zoom */
#include <assert.h>
#include <condition_variable>
#include <hardware/camera3.h>
#include <hardware/gralloc.h>
#include <map>
#include <mutex>
#include <set>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <system/camera_metadata.h>
#include <ui/GraphicBufferMapper.h>
#include <unistd.h>
#include <vector>

#include <log/log.h>
#include "gralloc_priv.h"

std::map<std::string, std::string> gProps;
extern "C" int property_get(const char* k, char* v, const char* d) { return strlen(strcpy(v, gProps.count(k) ? gProps[k].c_str() : d ? d : "")); }
extern "C" int8_t property_get_bool(const char* k, int8_t d) { return gProps.count(k) ? gProps[k] == "1" : d; }
extern "C" int __android_log_print(int prio, const char* tag, const char* fmt, ...) {
    va_list a; va_start(a, fmt); if (prio >= (getenv("V") ? 0 : 5)) { printf("    [%s %d] ", tag, prio); vprintf(fmt, a); puts(""); } va_end(a); return 0; }
extern "C" int __android_log_error_write(int, const char*, int32_t, const char*, uint32_t) { return 0; }
extern "C" void __android_log_assert(const char*, const char*, const char* f, ...) { puts(f); abort(); }

static std::set<const void*> gLocked; static std::mutex gLockedLock;
namespace android {
GraphicBufferMapper& GraphicBufferMapper::get() { static GraphicBufferMapper m; return m; }
status_t GraphicBufferMapper::lock(buffer_handle_t h, uint32_t, const Rect& r, void** out) {
    auto* p = (private_handle_t*)h; std::lock_guard<std::mutex> l(gLockedLock); assert(gLocked.insert(h).second);
    if (r.w > p->width || r.h > p->height) { printf("lock %dx%d of %dx%d\n", r.w, r.h, p->width, p->height); abort(); }
    if (p->format == HAL_PIXEL_FORMAT_YCrCb_420_SP) return -22; *out = (void*)p->base; return 0; }
status_t GraphicBufferMapper::lockYCbCr(buffer_handle_t h, uint32_t, const Rect&, android_ycbcr* y) {
    auto* p = (private_handle_t*)h; std::lock_guard<std::mutex> l(gLockedLock); assert(gLocked.insert(h).second);
    auto* b = (uint8_t*)p->base; int s = p->stride, c = s * p->height;
    if (p->format == HAL_PIXEL_FORMAT_YV12) *y = {b, b + c + s / 2 * p->height / 2, b + c, (size_t)s, (size_t)s / 2, 1, {}};
    else if (p->format == 0x105) *y = {b, b + c, b + c + 1, (size_t)s, (size_t)s, 2, {}};
    else *y = {b, b + c + 1, b + c, (size_t)s, (size_t)s, 2, {}};
    return 0; }
status_t GraphicBufferMapper::unlock(buffer_handle_t h) { std::lock_guard<std::mutex> l(gLockedLock); assert(gLocked.erase(h)); return 0; }
}

struct Buf { std::vector<uint8_t> mem; private_handle_t* h; buffer_handle_t handle; };
static Buf* alloc(int w, int h, int format) {
    auto* b = new Buf; int stride = format == HAL_PIXEL_FORMAT_BLOB ? w : (w + 15) & ~15;
    b->mem.assign(format == HAL_PIXEL_FORMAT_BLOB ? w : format == 1 ? stride * h * 4 : stride * h * 3 / 2, 0xEE);
    b->h = new private_handle_t(-1, -1, -1, b->mem.size(), 0, 0, 0, w, h, format, 0, 0, stride, h, 0); b->h->base = (uint64_t)b->mem.data();
    b->handle = b->h; return b; }

struct Framework : camera3_callback_ops {
    std::mutex m; std::condition_variable cv; int64_t lastTime = 0; int metas = 0, errors = 0, bufErrors = 0, devErrors = 0, inflight = 0;
    std::map<uint32_t, int> left; uint32_t lastMeta = 0, lastShutter = 0; std::map<uint32_t, int> ae; std::map<uint32_t, uint8_t> flash; std::set<uint32_t> failed;
    static Framework* F(const camera3_callback_ops* c) { return (Framework*)c; }
    Framework() { notify = [](const camera3_callback_ops* c, const camera3_notify_msg_t* n) { F(c)->onNotify(n); };
        process_capture_result = [](const camera3_callback_ops* c, const camera3_capture_result_t* r) { F(c)->onResult(r); };
        request_stream_buffers = nullptr; return_stream_buffers = nullptr; }
    void onNotify(const camera3_notify_msg_t* n) { std::lock_guard<std::mutex> l(m);
        if (n->type == CAMERA3_MSG_SHUTTER) { assert(n->message.shutter.frame_number > lastShutter); lastShutter = n->message.shutter.frame_number;
            assert((int64_t)n->message.shutter.timestamp > lastTime); lastTime = n->message.shutter.timestamp; }
        else switch (n->message.error.error_code) { case CAMERA3_MSG_ERROR_DEVICE: devErrors++; break; case CAMERA3_MSG_ERROR_BUFFER: bufErrors++; break;
            default: errors++; failed.insert(n->message.error.frame_number); } }
    void onResult(const camera3_capture_result_t* r) { std::lock_guard<std::mutex> l(m);
        assert(left.count(r->frame_number));
        if (r->result) { metas++; assert(r->partial_result == 1 && r->frame_number > lastMeta); lastMeta = r->frame_number; assert(!validate_camera_metadata_structure(r->result, nullptr));
            camera_metadata_ro_entry_t e; assert(!find_camera_metadata_ro_entry(r->result, ANDROID_SENSOR_TIMESTAMP, &e) && e.data.i64[0] == lastTime);
            assert(!find_camera_metadata_ro_entry(r->result, ANDROID_CONTROL_AE_STATE, &e)); ae[r->frame_number] = e.data.u8[0];
            assert(!find_camera_metadata_ro_entry(r->result, ANDROID_FLASH_STATE, &e)); flash[r->frame_number] = e.data.u8[0]; }
        for (uint32_t i = 0; i < r->num_output_buffers; i++) { assert(r->output_buffers[i].acquire_fence == -1); left[r->frame_number]--; }
        assert(left[r->frame_number] >= 0); if (!left[r->frame_number]) inflight--; cv.notify_all(); }
    void waitAll() { std::unique_lock<std::mutex> l(m); assert(cv.wait_for(l, std::chrono::seconds(10), [&] { return !inflight; })); }
};

extern camera_module_t HAL_MODULE_INFO_SYM;
static uint32_t gFrame = 0;
struct Session {
    camera3_device_t* d; Framework f; std::vector<camera3_stream_t> s;
    Session(int cam) { hw_device_t* h = nullptr; std::string id = std::to_string(cam); int r = HAL_MODULE_INFO_SYM.common.methods->open(&HAL_MODULE_INFO_SYM.common, id.c_str(), &h);
        if (r) { printf("open: %d\n", r); abort(); } d = (camera3_device_t*)h; assert(!d->ops->initialize(d, &f)); }
    ~Session() { d->common.close(&d->common); assert(!f.inflight); }
    int configure(std::vector<std::array<int, 3>> v, uint32_t usage = 0) { s.clear(); for (auto& a : v) { camera3_stream_t t = {}; t.width = a[0]; t.height = a[1]; t.format = a[2]; t.usage = usage; s.push_back(t); }
        std::vector<camera3_stream_t*> p; for (auto& t : s) p.push_back(&t); camera3_stream_configuration_t c = {}; c.num_streams = p.size(); c.streams = p.data(); return d->ops->configure_streams(d, &c); }
    uint32_t request(std::vector<int> which, std::vector<Buf*> b, const camera_metadata_t* m) { std::vector<camera3_stream_buffer_t> o;
        for (size_t i = 0; i < which.size(); i++) { camera3_stream_buffer_t x = {}; x.stream = &s[which[i]]; x.buffer = &b[i]->handle; x.acquire_fence = x.release_fence = -1; o.push_back(x); }
        camera3_capture_request_t r = {}; r.frame_number = ++gFrame; r.settings = m; r.num_output_buffers = o.size(); r.output_buffers = o.data();
        { std::lock_guard<std::mutex> l(f.m); f.left[gFrame] = o.size(); f.inflight++; } int ret = d->ops->process_capture_request(d, &r); if (ret) { printf("request: %d\n", ret); abort(); } return gFrame; }
};
static camera_metadata_t* with(const camera_metadata_t* m, std::vector<std::pair<uint32_t, std::vector<int>>> v) {
    camera_metadata_t* c = allocate_camera_metadata(100, 4000); append_camera_metadata(c, m);
    for (auto& [tag, val] : v) { std::vector<uint8_t> u(val.begin(), val.end()); const void* p = get_camera_metadata_tag_type(tag) == TYPE_BYTE ? (void*)u.data() : (void*)val.data();
        camera_metadata_entry_t e; if (!find_camera_metadata_entry(c, tag, &e)) update_camera_metadata_entry(c, e.index, p, val.size(), nullptr); else add_camera_metadata_entry(c, tag, p, val.size()); }
    return c; }
static size_t jpegSize(Buf* b) { camera3_jpeg_blob_t t; memcpy(&t, b->mem.data() + b->mem.size() - sizeof(t), sizeof(t)); assert(t.jpeg_blob_id == CAMERA3_JPEG_BLOB_ID); return t.jpeg_size; }
static void save(const char* name, const void* p, size_t n) { FILE* f = fopen(name, "wb"); fwrite(p, 1, n, f); fclose(f); }

int main(int argc, char**) {
    const bool pipeline = argc > 1, raw = getenv("RAW"); /* RAW=1: the sizes of the raw source */
    if (!raw) gProps["debug.j3cam.source"] = "lib";
    camera_info info; int32_t jpegMax[2];
    if (!pipeline) { assert(!HAL_MODULE_INFO_SYM.get_camera_info(0, &info)); /* cached: torch only */ hw_device_t* h; assert(HAL_MODULE_INFO_SYM.common.methods->open(&HAL_MODULE_INFO_SYM.common, "0", &h) == -ENODEV); puts("torch only: ok"); gProps["debug.j3cam.test"] = "1"; }
    extern camera_metadata_t* buildCharacteristics(int);
    for (int c = 0; c < 2; c++) { auto* m = buildCharacteristics(c); assert(m && !validate_camera_metadata_structure(m, nullptr)); camera_metadata_ro_entry_t e;
        assert(!find_camera_metadata_ro_entry(m, ANDROID_JPEG_MAX_SIZE, &e)); jpegMax[c] = e.data.i32[0];
        printf("camera %d: %zu entries, %zu bytes, jpeg max %d\n", c, get_camera_metadata_entry_count(m), get_camera_metadata_size(m), jpegMax[c]); free_camera_metadata(m); }
    if (getenv("MODE")) { /* large sensor mode for photos, binned one while recording: same field, zoom in the coordinates of the characteristics */
        gProps["debug.j3cam.full"] = "1"; Session s(0); std::vector<uint8_t> shot[2][2]; auto* pre = s.d->ops->construct_default_request_settings(s.d, 1);
        auto* zoom = with(pre, {{ANDROID_SCALER_CROP_REGION, {512, 184, 1024, 768}}, {ANDROID_CONTROL_AE_REGIONS, {900, 700, 1100, 800, 1000}}});
        for (int round = 0; round < 4; round++) { const int video = round & 1; std::vector<std::array<int, 3>> c = {{1280, 720, 0x22}, {1280, 720, 0x22}}; if (!video) c[1] = {2048, 1536, 0x21};
            assert(!s.configure(c, video ? GRALLOC_USAGE_HW_VIDEO_ENCODER | GRALLOC_USAGE_HW_TEXTURE : 0)); assert(s.s[0].format == 1); std::vector<Buf*> b; for (int i = 0; i < 6; i++) b.push_back(alloc(1280, 720, 1));
            for (int z = 0; z < 2; z++) { const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 40; i++) { { std::unique_lock<std::mutex> l(s.f.m); assert(s.f.cv.wait_for(l, std::chrono::seconds(5), [&] { return s.f.inflight < 5; })); } s.request({0}, {b[i % 6]}, z ? zoom : pre); }
                s.f.waitAll(); shot[video][z] = std::vector<uint8_t>(b[3]->mem.begin(), b[3]->mem.begin() + 1280 * 720 * 4); printf("round %d %s zoom %d: %.1f fps\n", round, video ? "video" : "photo", z, 40 / std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count()); } }
        for (int z = 0; z < 2; z++) { double d = 0, own = 0; for (size_t i = 0; i < shot[0][z].size(); i++) d += abs(shot[0][z][i] - shot[1][z][i]), own += abs(shot[0][z][i] - shot[0][!z][i]); d /= shot[0][z].size(); own /= shot[0][z].size(); printf("zoom %d: photo and video field differ by %.1f, zoomed and not by %.1f\n", z, d, own); save(z ? "mode-video-zoom.rgba" : "mode-video.rgba", shot[1][z].data(), shot[1][z].size()); save(z ? "mode-photo-zoom.rgba" : "mode-photo.rgba", shot[0][z].data(), shot[0][z].size()); }
        printf("%d results, %zu failed\n", s.f.metas, s.f.failed.size()); assert(!s.f.devErrors && s.f.failed.empty()); puts("MODE OK"); return 0; }
    if (getenv("LOSSY")) { /* lost frames: every request must come back, with a picture or an error */
        Session s(0); assert(!s.configure({{raw ? 1024 : 1280, raw ? 576 : 720, 0x22}, {640, 480, 0x23}})); auto* pre = s.d->ops->construct_default_request_settings(s.d, 1);
        std::vector<Buf*> a, b; for (int i = 0; i < 8; i++) a.push_back(alloc(raw ? 1024 : 1280, raw ? 576 : 720, 1)), b.push_back(alloc(640, 480, HAL_PIXEL_FORMAT_YCrCb_420_SP));
        for (int i = 0; i < 600; i++) { { std::unique_lock<std::mutex> l(s.f.m); assert(s.f.cv.wait_for(l, std::chrono::seconds(5), [&] { return s.f.inflight < 6; })); } s.request({0, 1}, {a[i % 8], b[i % 8]}, i ? nullptr : pre); }
        s.f.waitAll(); printf("600 requests: %d results, %zu failed\n", s.f.metas, s.f.failed.size()); s.d->ops->dump(s.d, 1); assert(s.f.metas + s.f.failed.size() == 600 && (raw ? s.f.failed.empty() : s.f.failed.size() > 20) && !s.f.devErrors); puts("LOSSY OK"); return 0; }
    for (int cam = 0; cam < 2; cam++) {
        Session s(cam); hw_device_t* h; assert(HAL_MODULE_INFO_SYM.common.methods->open(&HAL_MODULE_INFO_SYM.common, "0", &h) == -EUSERS);
        assert(s.configure({{1920, 1081, 0x22}}) == -EINVAL); assert(s.configure({{640, 480, 0x20}}) == -EINVAL);
        const int W = raw ? (cam ? 640 : 1024) : cam ? 2560 : 2048, H = raw ? (cam ? 480 : 768) : cam ? 1920 : 1536, PW = raw ? 640 : 1280, PH = raw ? 360 : 720, VW = raw ? 640 : 1920, VH = raw ? 360 : 1080; const size_t least = raw ? 3000 : 10000;
        assert(!s.configure({{PW, PH, 0x22}, {W, H, 0x21}, {640, 480, 0x23}})); assert(s.s[0].format == 1 && s.s[0].max_buffers);
        auto* pre = s.d->ops->construct_default_request_settings(s.d, 1); auto* still = s.d->ops->construct_default_request_settings(s.d, 2); assert(pre && still);
        std::vector<Buf*> rgba, yuv; for (int i = 0; i < 6; i++) rgba.push_back(alloc(PW, PH, 1)), yuv.push_back(alloc(640, 480, HAL_PIXEL_FORMAT_YCrCb_420_SP));
        Buf* jpg = alloc(jpegMax[cam], 1, 0x21);
        for (int i = 0; i < 12; i++) { s.request({0}, {rgba[i % 6]}, i ? nullptr : pre); }
        for (int i = 0; i < 6; i++) s.request({0, 2}, {rgba[i % 6], yuv[i]}, nullptr);
        s.f.waitAll(); auto* rot = with(still, {{ANDROID_JPEG_ORIENTATION, {90}}});
        s.request({0, 1}, {rgba[0], jpg}, rot); s.f.waitAll(); size_t n = jpegSize(jpg); printf("camera %d: JPEG %zu bytes\n", cam, n); assert(n > least);
        save(cam ? "front.jpg" : "rear.jpg", jpg->mem.data(), n); save(cam ? "front.rgba" : "rear.rgba", rgba[0]->mem.data(), rgba[0]->mem.size()); save("yuv.nv21", yuv[0]->mem.data(), yuv[0]->mem.size());
        /* zoom 2x into the middle */
        auto* zoom = with(pre, {{ANDROID_SCALER_CROP_REGION, {W / 4, H / 4, W / 2, H / 2}}, {ANDROID_CONTROL_AF_TRIGGER, {1}}}); s.request({0}, {rgba[1]}, zoom); s.f.waitAll(); save("zoom.rgba", rgba[1]->mem.data(), rgba[1]->mem.size());
        /* precapture without flash, exposure settled long ago: PRECAPTURE must still be reported, and must end */
        { auto* np = with(pre, {{ANDROID_CONTROL_AE_MODE, {1}}, {ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, {1}}}); auto* no = with(pre, {{ANDROID_CONTROL_AE_MODE, {1}}}); uint32_t a = s.request({0}, {rgba[0]}, np), b = a;
          for (int i = 0; i < 12; i++) b = s.request({0}, {rgba[i % 6]}, i ? nullptr : no); s.f.waitAll(); int k = 0; for (uint32_t i = a; i <= b; i++) k += s.f.ae[i] == ANDROID_CONTROL_AE_STATE_PRECAPTURE;
          fprintf(stderr, "precapture without flash %d results, last AE state %d, all", k, s.f.ae[b]); for (uint32_t i = a; i <= b; i++) fprintf(stderr, " %d", s.f.ae[i]); fprintf(stderr, "\n"); assert(k >= 2 && k <= 8 && s.f.ae[b] != ANDROID_CONTROL_AE_STATE_PRECAPTURE); }
        /* flash: precapture, then still */
        auto* pc = with(pre, {{ANDROID_CONTROL_AE_MODE, {3}}, {ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, {1}}}); auto* on = with(pre, {{ANDROID_CONTROL_AE_MODE, {3}}});
        uint32_t first = s.request({0}, {rgba[0]}, pc), last = 0; for (int i = 0; i < 24; i++) last = s.request({0}, {rgba[i % 6]}, i ? nullptr : on); s.f.waitAll();
        { int k = 0; for (uint32_t i = first; i <= last; i++) k += s.f.ae[i] == ANDROID_CONTROL_AE_STATE_PRECAPTURE; printf("precapture %d results, last AE state %d, flash %d\n", k, s.f.ae[last], s.f.flash[last]); assert(k >= 5 && s.f.ae[last] != 5); }
        auto* fl = with(still, {{ANDROID_CONTROL_AE_MODE, {3}}}); uint32_t x = s.request({1}, {jpg}, fl); s.f.waitAll(); assert(s.f.flash[x] == ANDROID_FLASH_STATE_FIRED); assert(jpegSize(jpg) > least);
        for (int i = 0; i < 6; i++) x = s.request({0}, {rgba[i]}, i ? nullptr : pre); s.f.waitAll(); assert(s.f.flash[x] == ANDROID_FLASH_STATE_READY);
        /* still with flash and no precapture; reconfigure; flush with requests waiting */
        x = s.request({1}, {jpg}, fl); s.f.waitAll(); assert(s.f.flash[x] == ANDROID_FLASH_STATE_FIRED);
        assert(!s.configure({{VW, VH, 0x22}, {W, H, 0x21}}, GRALLOC_USAGE_HW_VIDEO_ENCODER)); assert(s.s[0].format == 0x22);
        auto* big = alloc(VW, VH, 0x105); auto* yv = alloc(VW, VH, HAL_PIXEL_FORMAT_YV12); s.request({0}, {big}, pre); s.request({0}, {yv}, nullptr); s.f.waitAll(); save("big.nv12", big->mem.data(), big->mem.size()); save("big.yv12", yv->mem.data(), yv->mem.size());
        for (int i = 0; i < 3; i++) s.request({0}, {alloc(VW, VH, 0x105)}, nullptr); s.request({1}, {jpg}, still); s.d->ops->flush(s.d); assert(!s.f.inflight); s.d->ops->dump(s.d, 1);
        Buf* tiny = alloc(raw ? 2500 : 20000, 1, 0x21); s.request({1}, {tiny}, still); s.f.waitAll(); assert(s.f.bufErrors == 1 && jpegSize(tiny) == 0);
        printf("camera %d: %d results, %zu failed requests, %d device errors\n", cam, s.f.metas, s.f.failed.size(), s.f.devErrors); assert(!s.f.devErrors); assert(gLocked.empty());
        /* close with requests in flight */
        s.request({0}, {big}, pre); s.request({0}, {yv}, nullptr);
    }
    puts("ALL OK"); return 0;
}
