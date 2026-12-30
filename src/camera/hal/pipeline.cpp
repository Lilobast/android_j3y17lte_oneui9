/*
 * Galaxy J3 2017 camera HAL: frames from the fimc-is driver (v3.20, Exynos 7570).
 *
 * sensor -> CSIS/FLITE (SSx) -OTF-> 3AA (30S) -OTF-> ISP (I0S) -OTF-> scaler (M0S) -> NV21 pictures in RAM (M0P)
 *
 * Only two video nodes exchange buffers: 30S takes one "shot" (controls in, 3A results out) per frame, M0P gives the
 * picture. The other nodes are opened, configured and started because the driver builds its graph from them; they get
 * no memory (their buffer type is DMABUF and nothing is queued). The size of the picture is chosen per shot: a still
 * picture and the preview use the same buffers. Buffers are the driver's own (MMAP).
 */
#define LOG_TAG "j3_camera"

#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <log/log.h>
#include <poll.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <deque>
#include <mutex>

#include "source.h"

namespace {

/* videodev2_exynos_camera.h */
constexpr uint32_t kCidIsBase = V4L2_CTRL_CLASS_CAMERA | 0x1000;
constexpr uint32_t kCidStream = kCidIsBase + 14;
constexpr uint32_t kCidForceDone = kCidIsBase + 50;
constexpr uint32_t kCidEndOfStream = kCidIsBase + 58;
constexpr uint32_t kCidHalVersion = kCidIsBase + 902;
constexpr int kHalVersion32 = 1;

constexpr int kSensorName[2] = {8 /* S5K3L2 */, 17 /* S5K5E3 */};
enum { VID_SS0 = 1, VID_30S = 10, VID_30P = 12, VID_I0S = 30, VID_I0P = 32, VID_M0S = 60, VID_M0P = 70 };
constexpr int kLeaders = 8, kPictures = 6;
constexpr int kStartShots = 3; /* the driver wants some shots before the sensor starts */


static_assert(sizeof(camera2_shot_ext) <= 32 * 1024, "larger than the driver's metadata plane");

int xioctl(int fd, unsigned long request, void* arg) {
    int ret;
    do {
        ret = ioctl(fd, request, arg);
    } while (ret < 0 && errno == EINTR);
    return ret < 0 ? -errno : 0;
}

struct Node {
    int vid = 0;
    int fd = -1;
    bool output = false; /* V4L2 direction of the queue */
    bool streaming = false;
    int buffers = 0;
    int planes = 0;

    uint32_t type() const {
        return output ? V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    }

    int open(int id, bool out) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/video%d", 100 + id);
        vid = id;
        output = out;
        fd = ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            int err = errno;
            ALOGE("open %s: %s", path, strerror(err));
            return -err;
        }
        return 0;
    }

    int control(uint32_t id, int value) {
        v4l2_control c = {.id = id, .value = value};
        int ret = xioctl(fd, VIDIOC_S_CTRL, &c);
        if (ret) ALOGE("video%d: control %x=%d: %s", 100 + vid, id, value, strerror(-ret));
        return ret;
    }

    int input(uint32_t value) {
        int ret = xioctl(fd, VIDIOC_S_INPUT, &value);
        if (ret) ALOGE("video%d: input %x: %s", 100 + vid, value, strerror(-ret));
        return ret;
    }

    int format(uint32_t fourcc, int w, int h, int n) {
        v4l2_format f = {};
        f.type = type();
        f.fmt.pix_mp.width = w;
        f.fmt.pix_mp.height = h;
        f.fmt.pix_mp.pixelformat = fourcc;
        f.fmt.pix_mp.colorspace = V4L2_COLORSPACE_JPEG; /* full range */
        f.fmt.pix_mp.num_planes = planes = n;
        int ret = xioctl(fd, VIDIOC_S_FMT, &f);
        if (ret) ALOGE("video%d: format %dx%d: %s", 100 + vid, w, h, strerror(-ret));
        return ret;
    }

    int request(int count, uint32_t memory) {
        v4l2_requestbuffers r = {};
        r.count = count;
        r.type = type();
        r.memory = memory;
        int ret = xioctl(fd, VIDIOC_REQBUFS, &r);
        if (!ret && count && (int)r.count < count) ret = -ENOMEM;
        if (ret) ALOGE("video%d: %d buffers: %s", 100 + vid, count, strerror(-ret));
        buffers = ret ? 0 : count;
        return ret;
    }

    int stream(bool on) {
        int t = type();
        int ret = xioctl(fd, on ? VIDIOC_STREAMON : VIDIOC_STREAMOFF, &t);
        if (ret) ALOGE("video%d: stream %s: %s", 100 + vid, on ? "on" : "off", strerror(-ret));
        if (!ret || !on) streaming = on;
        return ret;
    }

    void close() {
        if (fd < 0) return;
        if (streaming) stream(false);
        if (buffers) request(0, memory);
        ::close(fd);
        fd = -1;
        buffers = 0;
    }

    /* no picture memory for nodes that only pass data on in hardware */
    uint32_t memory = V4L2_MEMORY_DMABUF;
};

struct Buffer {
    void* addr[3] = {};
    size_t length[3] = {};
    bool queued = false; /* in the driver */
    bool busy = false;   /* leader: waiting for its picture; picture: in use by the HAL */
};

class Pipeline : public FrameSource {
  public:
    ~Pipeline() override { stop(); }

    int start(const SourceConfig& config) override {
        std::lock_guard<std::mutex> l(mLock);
        if (mStarted) return -EBUSY;
        int ret = startLocked(config);
        if (ret) stopLocked();
        return ret;
    }

    void stop() override {
        std::lock_guard<std::mutex> l(mLock);
        stopLocked();
    }

    int freeSlots() override {
        std::lock_guard<std::mutex> l(mLock);
        int n = 0, spare = sparePicturesLocked();
        for (auto& b : mPictures) n += !b.queued && !b.busy;
        int leaders = 0;
        for (auto& b : mLeaders) leaders += !b.queued && !b.busy;
        n += spare;
        return n < leaders ? n : leaders;
    }

    int queue(const Shot& shot) override {
        std::lock_guard<std::mutex> l(mLock);
        if (!mStarted) return -ENODEV;
        int leader = -1;
        for (int i = 0; i < kLeaders && leader < 0; i++)
            if (!mLeaders[i].queued && !mLeaders[i].busy) leader = i;
        if (leader < 0) return -EBUSY;
        /* a cancelled shot leaves its picture buffer in the driver: use that one first */
        if (!sparePicturesLocked()) {
            int picture = -1;
            for (int i = 0; i < kPictures && picture < 0; i++)
                if (!mPictures[i].queued && !mPictures[i].busy) picture = i;
            if (picture < 0) return -EBUSY;
            int ret = queueBuffer(mM0p, mPictures[picture], picture);
            if (ret) return ret;
        }

        auto* ext = static_cast<camera2_shot_ext*>(mLeaders[leader].addr[1]);
        memset(ext, 0, sizeof(*ext));
        ext->drc_bypass = ext->dis_bypass = ext->dnr_bypass = ext->fd_bypass = 1;
        ext->setfile = 0; /* ISS_SUB_SCENARIO_STILL_PREVIEW */
        const Rect& c = mConfig.mode.crop;
        camera2_node& in = ext->node_group.leader;
        in.vid = VID_30S;
        in.request = 1;
        setRect(in.input.cropRegion, c);
        setRect(in.output.cropRegion, {0, 0, c.w, c.h});
        camera2_node& p = ext->node_group.capture[0]; /* size between 3AA and ISP; no memory output */
        p.vid = VID_30P;
        p.request = 0;
        setRect(p.input.cropRegion, {0, 0, c.w, c.h});
        setRect(p.output.cropRegion, {0, 0, c.w, c.h});
        camera2_node& m = ext->node_group.capture[1];
        m.vid = VID_M0P;
        m.request = 1;
        setRect(m.input.cropRegion, shot.zoom);
        setRect(m.output.cropRegion, {0, 0, shot.outW, shot.outH});
        ext->shot.ctl = shot.ctl;
        ext->shot.ctl.request.frameCount = shot.seq;
        ext->shot.ctl.request.metadataMode = METADATA_MODE_FULL;
        ext->shot.magicNumber = SHOT_MAGIC_NUMBER;
        mShots[leader] = {shot.seq, shot.outW, shot.outH, false, false};
        mLeaders[leader].busy = true;
        int ret = queueBuffer(m30s, mLeaders[leader], leader);
        if (ret) {
            mLeaders[leader].busy = false;
            return ret;
        }
        if (!mSensorOn && ++mQueued >= kStartShots) {
            ret = mSs.control(kCidStream, 1);
            if (ret) return ret;
            mSensorOn = true;
            ALOGI("sensor on");
        }
        return 0;
    }

    int wait(Frame* frame, int timeout_ms) override {
        pollfd fds[2];
        {
            std::lock_guard<std::mutex> l(mLock);
            if (!mStarted) return -ENODEV;
            if (popLocked(frame)) return 0;
            /* a queue without buffers reports an error at once: leave it out */
            fds[0] = {anyQueued(mLeaders) ? m30s.fd : -1, POLLOUT, 0};
            fds[1] = {anyQueued(mPictures) ? mM0p.fd : -1, POLLIN, 0};
        }
        int n = poll(fds, 2, timeout_ms);
        if (n < 0 && errno != EINTR) return -errno;
        std::lock_guard<std::mutex> l(mLock);
        if (!mStarted) return -ENODEV;
        if (n <= 0) return -EAGAIN;
        if ((fds[0].revents | fds[1].revents) & (POLLERR | POLLNVAL)) {
            /* also seen for a moment after the last buffer came back */
            usleep(5000);
        }
        while (dequeueLeader()) {}
        while (dequeuePicture()) {}
        return popLocked(frame) ? 0 : -EAGAIN;
    }

    void release(int index) override {
        std::lock_guard<std::mutex> l(mLock);
        if (index < 0 || index >= kPictures || !mPictures[index].busy) return;
        mPictures[index].busy = false;
        if (mPartner[index] >= 0) mLeaders[mPartner[index]].busy = false;
        mPartner[index] = -1;
    }

  private:
    struct ShotInfo {
        uint32_t seq;
        int w, h;
        bool ok, lost;
    };

    static void setRect(uint32_t* to, const Rect& r) {
        to[0] = r.x;
        to[1] = r.y;
        to[2] = r.w;
        to[3] = r.h;
    }

    template <int N>
    static bool anyQueued(const Buffer (&b)[N]) {
        for (auto& i : b)
            if (i.queued) return true;
        return false;
    }

    bool hasPicture(int leader) const {
        for (int j = 0; j < kPictures; j++)
            if (mPictures[j].busy && mPartner[j] == leader) return true;
        return false;
    }

    /* pictures in the driver that no shot in the driver will fill */
    int sparePicturesLocked() const {
        int pictures = 0, shots = 0;
        for (auto& b : mPictures) pictures += b.queued;
        for (int i = 0; i < kLeaders; i++) shots += mLeaders[i].busy && !mShots[i].lost && !hasPicture(i);
        return pictures > shots ? pictures - shots : 0;
    }

    int startLocked(const SourceConfig& config) {
        mConfig = config;
        mConfig.maxW = (config.maxW + 15) & ~15;
        const int cam = config.camera, module = kSensorName[cam];
        const int ss = VID_SS0 + cam;
        const uint32_t otf = 1 << 4 | module << 16;
        int ret;
#define TRY(x) \
    if ((ret = (x))) return ret
        mStarted = true;
        TRY(mSs.open(ss, true));
        TRY(m30s.open(VID_30S, true));
        TRY(m30p.open(VID_30P, false));
        TRY(mI0s.open(VID_I0S, true));
        TRY(mI0p.open(VID_I0P, false));
        TRY(mM0s.open(VID_M0S, true));
        TRY(mM0p.open(VID_M0P, false));
        TRY(m30s.control(kCidHalVersion, kHalVersion32));
        TRY(mM0p.control(kCidEndOfStream, 1)); /* graph complete: loads the library */

        TRY(mSs.input(module)); /* powers the sensor and reads its ID */
        TRY(mSs.format(V4L2_PIX_FMT_SBGGR10, config.mode.sw, config.mode.sh, 2));
        /* stream leader, OTF input from SSx, 30P and I0P (the driver's names of the links) */
        TRY(m30s.input(otf | ss << 8 | 1));
        TRY(mI0s.input(otf | VID_30P << 8));
        TRY(mM0s.input(otf | VID_I0P << 8));
        TRY(m30s.format(V4L2_PIX_FMT_SBGGR10, 32, 64, 2));
        TRY(mI0s.format(V4L2_PIX_FMT_SBGGR10, 32, 64, 2));
        TRY(mM0s.format(V4L2_PIX_FMT_YUYV, 32, 64, 2));
        TRY(mM0p.format(V4L2_PIX_FMT_NV21M, mConfig.maxW, config.maxH, 3));

        TRY(mSs.request(2, V4L2_MEMORY_DMABUF));
        TRY(mI0s.request(2, V4L2_MEMORY_DMABUF));
        TRY(mM0s.request(2, V4L2_MEMORY_DMABUF));
        m30s.memory = mM0p.memory = V4L2_MEMORY_MMAP;
        TRY(m30s.request(kLeaders, V4L2_MEMORY_MMAP));
        TRY(mM0p.request(kPictures, V4L2_MEMORY_MMAP));
        for (int i = 0; i < kLeaders; i++) TRY(map(m30s, mLeaders[i], i));
        for (int i = 0; i < kPictures; i++) TRY(map(mM0p, mPictures[i], i));
        for (auto& p : mPartner) p = -1;

        TRY(mM0p.stream(true));
        TRY(mM0s.stream(true));
        TRY(mI0s.stream(true));
        TRY(mSs.stream(true));
        TRY(m30s.stream(true)); /* the leader last */
#undef TRY
        mQueued = 0;
        mSensorOn = false;
        ALOGI("camera %d: sensor %dx%d, pictures up to %dx%d", cam, config.mode.sw, config.mode.sh, mConfig.maxW,
              config.maxH);
        return 0;
    }

    void stopLocked() {
        if (!mStarted) return;
        if (mSensorOn) mSs.control(kCidStream, 0);
        if (m30s.streaming) m30s.control(kCidForceDone, 0x1000);
        for (Node* n : {&m30s, &mI0s, &mM0s, &mM0p, &mSs})
            if (n->streaming) n->stream(false);
        for (auto& b : mLeaders) unmap(b);
        for (auto& b : mPictures) unmap(b);
        for (Node* n : {&mM0p, &mM0s, &mI0p, &mI0s, &m30p, &m30s, &mSs}) n->close();
        mReady.clear();
        mSensorOn = mStarted = false;
    }

    int map(const Node& node, Buffer& b, int index) {
        v4l2_plane planes[3] = {};
        v4l2_buffer v = {};
        v.index = index;
        v.type = node.type();
        v.memory = V4L2_MEMORY_MMAP;
        v.m.planes = planes;
        v.length = node.planes;
        int ret = xioctl(node.fd, VIDIOC_QUERYBUF, &v);
        if (ret) return ret;
        for (int i = 0; i < node.planes; i++) {
            b.length[i] = planes[i].length;
            void* p = mmap(nullptr, b.length[i], PROT_READ | PROT_WRITE, MAP_SHARED, node.fd, planes[i].m.mem_offset);
            if (p == MAP_FAILED) {
                ret = -errno;
                ALOGE("video%d: mmap of %zu: %s", 100 + node.vid, b.length[i], strerror(-ret));
                return ret;
            }
            b.addr[i] = p;
        }
        if (node.output && b.length[1] < sizeof(camera2_shot_ext)) {
            ALOGE("metadata plane of %zu bytes is too small", b.length[1]);
            return -EINVAL;
        }
        return 0;
    }

    static void unmap(Buffer& b) {
        for (int i = 0; i < 3; i++)
            if (b.addr[i]) munmap(b.addr[i], b.length[i]);
        b = {};
    }

    int queueBuffer(const Node& node, Buffer& b, int index) {
        v4l2_plane planes[3] = {};
        v4l2_buffer v = {};
        v.index = index;
        v.type = node.type();
        v.memory = V4L2_MEMORY_MMAP;
        v.m.planes = planes;
        v.length = node.planes;
        for (int i = 0; i < node.planes; i++) {
            planes[i].length = b.length[i];
            if (node.output) planes[i].bytesused = b.length[i];
        }
        int ret = xioctl(node.fd, VIDIOC_QBUF, &v);
        if (ret) ALOGE("video%d: queue %d: %s", 100 + node.vid, index, strerror(-ret));
        else b.queued = true;
        return ret;
    }

    static int dequeueBuffer(const Node& node, bool* error) {
        v4l2_plane planes[3] = {};
        v4l2_buffer v = {};
        v.type = node.type();
        v.memory = V4L2_MEMORY_MMAP;
        v.m.planes = planes;
        v.length = node.planes;
        int ret = xioctl(node.fd, VIDIOC_DQBUF, &v);
        if (ret) return ret;
        *error = v.flags & V4L2_BUF_FLAG_ERROR;
        return v.index;
    }

    /* the driver logs an error for each try without a buffer, so ask first */
    static bool pending(const Node& node, short events) {
        pollfd p = {node.fd, events, 0};
        return poll(&p, 1, 0) == 1 && (p.revents & events);
    }

    bool dequeueLeader() {
        if (!anyQueued(mLeaders) || !pending(m30s, POLLOUT)) return false;
        bool error = false;
        int i = dequeueBuffer(m30s, &error);
        if (i < 0 || i >= kLeaders) return false;
        mLeaders[i].queued = false;
        auto* ext = static_cast<camera2_shot_ext*>(mLeaders[i].addr[1]);
        mShots[i].ok = !error && !ext->invalid;
        if (!mShots[i].ok) ALOGW("shot %u failed", mShots[i].seq);
        /* no picture will follow (or it came back empty): the shot is over */
        if ((!mShots[i].ok || mShots[i].lost) && !hasPicture(i)) mLeaders[i].busy = false;
        return true;
    }

    bool dequeuePicture() {
        if (!anyQueued(mPictures) || !pending(mM0p, POLLIN)) return false;
        bool error = false;
        int j = dequeueBuffer(mM0p, &error);
        if (j < 0 || j >= kPictures) return false;
        mPictures[j].queued = false;
        const auto* s = static_cast<const camera2_stream*>(mPictures[j].addr[2]);
        const uint32_t i = s->findex;
        if (error || !s->fvalid || i >= kLeaders || !mLeaders[i].busy) {
            ALOGW("picture of frame %u is not valid", s->fcount);
            if (i < kLeaders && mLeaders[i].busy && !hasPicture(i)) {
                mShots[i].lost = true;
                if (!mLeaders[i].queued) mLeaders[i].busy = false;
            }
            return true;
        }
        /* pictures come in order: older shots that still wait for one have lost it */
        for (int k = 0; k < kLeaders; k++)
            if (mLeaders[k].busy && !mLeaders[k].queued && !hasPicture(k) && (int32_t)(mShots[k].seq - mShots[i].seq) < 0)
                mLeaders[k].busy = false;
        mPictures[j].busy = true;
        mPartner[j] = i;
        mReady.push_back(j);
        return true;
    }

    /* a picture whose shot came back too */
    bool popLocked(Frame* f) {
        if (mReady.empty()) return false;
        const int j = mReady.front(), i = mPartner[j];
        if (mLeaders[i].queued) return false;
        mReady.pop_front();
        const ShotInfo& s = mShots[i];
        auto* ext = static_cast<const camera2_shot_ext*>(mLeaders[i].addr[1]);
        *f = {};
        f->index = j;
        f->seq = s.seq;
        f->ok = s.ok;
        f->w = s.w;
        f->h = s.h;
        f->stride = (s.w + 15) & ~15;
        f->y = static_cast<const uint8_t*>(mPictures[j].addr[0]);
        f->vu = static_cast<const uint8_t*>(mPictures[j].addr[1]);
        f->dm = &ext->shot.dm;
        f->timestamp = f->dm->sensor.timeStamp;
        return true;
    }

    std::mutex mLock;
    SourceConfig mConfig = {};
    bool mStarted = false, mSensorOn = false;
    int mQueued = 0;
    Node mSs, m30s, m30p, mI0s, mI0p, mM0s, mM0p;
    Buffer mLeaders[kLeaders], mPictures[kPictures];
    ShotInfo mShots[kLeaders] = {};
    int mPartner[kPictures] = {-1, -1, -1, -1, -1, -1};
    std::deque<int> mReady;
};

}  // namespace

FrameSource* createPipeline() {
    return new Pipeline();
}

bool pipelineAvailable() {
    return access("/dev/video110", F_OK) == 0 && access("/dev/video170", F_OK) == 0;
}

/* the values the stock HAL starts with (3A automatic, everything else at the library's defaults) */
void initControls(camera2_ctl* c, int camera, const SensorMode& mode) {
    memset(c, 0, sizeof(*c));
    c->request.metadataMode = METADATA_MODE_FULL;
    c->lens.aperture = 2.2f;
    c->lens.focalLength = camera ? 2.36f : 3.6f;
    c->lens.opticalStabilizationMode = OPTICAL_STABILIZATION_MODE_OFF;
    c->sensor.frameDuration = 1000000000LL / mode.fps;
    c->flash.flashMode = CAM2_FLASH_MODE_OFF;
    c->noise.mode = PROCESSING_MODE_OFF;
    c->noise.strength = 5;
    c->edge.mode = PROCESSING_MODE_OFF;
    c->edge.strength = 5;
    c->color.mode = COLORCORRECTION_MODE_FAST;
    for (int i = 0; i < 9; i++) c->color.transform[i] = {i % 4 == 0 ? 1 : 0, 1};
    for (float& g : c->color.gains) g = 1.0f;
    c->tonemap.mode = TONEMAP_MODE_FAST;
    for (float* t : {c->tonemap.curveBlue, c->tonemap.curveGreen, c->tonemap.curveRed}) t[2] = t[3] = 1.0f;
    c->scaler.cropRegion[2] = mode.crop.w;
    c->scaler.cropRegion[3] = mode.crop.h;
    c->stats.faceDetectMode = FACEDETECT_MODE_OFF;
    c->stats.histogramMode = STATS_MODE_OFF;
    c->stats.sharpnessMapMode = STATS_MODE_OFF;
    c->aa.captureIntent = AA_CAPTURE_INTENT_CUSTOM;
    c->aa.mode = AA_CONTROL_AUTO;
    c->aa.effectMode = AA_EFFECT_OFF;
    c->aa.sceneMode = AA_SCENE_MODE_DISABLED;
    c->aa.aeMode = AA_AEMODE_CENTER;
    c->aa.aeRegions[4] = c->aa.awbRegions[4] = c->aa.afRegions[4] = 1000;
    c->aa.aeLock = AA_AE_LOCK_OFF;
    c->aa.aeTargetFpsRange[0] = mode.fps / 2;
    c->aa.aeTargetFpsRange[1] = mode.fps;
    c->aa.aeAntibandingMode = AA_AE_ANTIBANDING_AUTO;
    c->aa.vendor_aeflashMode = AA_FLASHMODE_OFF;
    c->aa.awbMode = AA_AWBMODE_WB_AUTO;
    c->aa.awbLock = AA_AWB_LOCK_OFF;
    c->aa.afMode = camera ? AA_AFMODE_OFF : AA_AFMODE_CONTINUOUS_PICTURE;
    c->aa.afTrigger = AA_AF_TRIGGER_IDLE;
    c->aa.vendor_isoMode = AA_ISOMODE_AUTO;
    c->aa.vendor_cameraId = camera ? AA_CAMERAID_FRONT : AA_CAMERAID_REAR;
    c->aa.vendor_aeExpCompensationStep = 0.5f;
}
