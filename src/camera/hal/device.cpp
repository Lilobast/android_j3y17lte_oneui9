/*
 * Galaxy J3 2017 camera HAL: camera3 device (HAL 3.2 semantics).
 *
 * One engine thread keeps the frame source running: every shot carries the newest settings, a request of the framework
 * is tied to the next shot and gets that shot's picture. When the framework has nothing to do, shots without a request
 * keep the 3A going. JPEGs are made by a second thread. The flash is the LED class device, switched here.
 */
#define LOG_TAG "j3_camera"

#include <cutils/properties.h>
#include <errno.h>
#include <hardware/gralloc.h>
#include <log/log.h>
#include <poll.h>
#include <pthread.h>
#include <string.h>
#include <system/graphics.h>
#include <time.h>
#include <ui/GraphicBufferMapper.h>
#include <ui/Rect.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

#include "characteristics.h"
#include "device.h"
#include "image.h"
#include "jpeg.h"
#include "metadata.h"
/* Exynos gralloc: the only way to learn the real size of a buffer; checked by its magic before use */
#include "gralloc_priv.h"

bool testPattern() {
    return property_get_bool("debug.j3cam.test", false);
}
bool camerasUsable() {
    return testPattern() || (useRaw() ? rawAvailable() : pipelineAvailable());
}
bool fullSize(int camera) {
    return (!camera || useRaw()) && property_get_bool("debug.j3cam.full", false);
}

namespace {

using android::GraphicBufferMapper;
using android::status_t;

constexpr int kAhead = 4;       /* shots in the driver */
constexpr int kIdleAhead = 3;   /* of these without a request */
constexpr int kWarmup = 10;     /* frames for the exposure to settle after the LED goes on */
constexpr int kMaxWarmup = 25;
constexpr int64_t kLedTimeout = 3000000000LL;

int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

const private_handle_t* exynosHandle(buffer_handle_t h) {
    const auto* p = static_cast<const private_handle_t*>(h);
    if (!h || h->version != sizeof(native_handle) || h->numFds < 1 || h->numFds + h->numInts < 20) return nullptr;
    return h->numInts + h->numFds == private_handle_t::sNumInts() + private_handle_t::sNumFds &&
                           p->magic == private_handle_t::sMagic
                   ? p
                   : nullptr;
}

/* Samsung Camera's own modes for front cameras without an LED: screen flash automatic, always. The J3 has a front LED. */
int flashMode(const Settings& s) {
    const int mode = s.u8(ANDROID_CONTROL_AE_MODE, 1);
    return mode == 101 ? ANDROID_CONTROL_AE_MODE_ON_AUTO_FLASH
           : mode == 102 ? ANDROID_CONTROL_AE_MODE_ON_ALWAYS_FLASH
           : mode == 103 ? ANDROID_CONTROL_AE_MODE_ON
                         : mode;
}

struct Request {
    uint32_t frame;
    std::shared_ptr<Metadata> settings;
    std::vector<camera3_stream_buffer_t> buffers;
    bool still, flash;
    int aeTrigger = 0;
};

struct Picture { /* for the JPEG thread */
    std::vector<uint8_t> data;
    int w, h;
    std::vector<camera3_stream_buffer_t> buffers;
    uint32_t frame;
    JpegInfo info;
};

class Device {
  public:
    Device(const hw_module_t* module, int camera) : mCamera(camera) {
        memset(&mDevice, 0, sizeof(mDevice));
        mDevice.common.tag = HARDWARE_DEVICE_TAG;
        mDevice.common.version = CAMERA_DEVICE_API_VERSION_3_2;
        mDevice.common.module = const_cast<hw_module_t*>(module);
        mDevice.common.close = [](hw_device_t* d) {
            delete self(reinterpret_cast<camera3_device_t*>(d));
            return 0;
        };
        static camera3_device_ops_t ops = {
                .initialize = [](const camera3_device_t* d, const camera3_callback_ops_t* c) {
                    self(d)->mCallback = c;
                    return 0;
                },
                .configure_streams = [](const camera3_device_t* d, camera3_stream_configuration_t* c) {
                    return self(d)->configure(c);
                },
                .construct_default_request_settings = [](const camera3_device_t* d, int type) {
                    return self(d)->defaults(type);
                },
                .process_capture_request = [](const camera3_device_t* d, camera3_capture_request_t* r) {
                    return self(d)->request(r);
                },
                .dump = [](const camera3_device_t* d, int fd) { self(d)->dump(fd); },
                .flush = [](const camera3_device_t* d) { return self(d)->flush(); },
        };
        mDevice.ops = &ops;
        mDevice.priv = this;
        torchAvailable(camera, false);
    }

    ~Device() {
        flush();
        stopThreads();
        for (auto* t : mTemplates)
            if (t) free_camera_metadata(t);
        setLed(mCamera, 0);
        torchAvailable(mCamera, true);
        std::lock_guard<std::mutex> l(sOpenLock);
        sOpen = false;
    }

    hw_device_t* hw() { return &mDevice.common; }

    static std::mutex sOpenLock;
    static bool sOpen;

  private:
    static Device* self(const camera3_device_t* d) { return static_cast<Device*>(d->priv); }

    const camera_metadata_t* defaults(int type) {
        if (type < 1 || type >= CAMERA3_TEMPLATE_COUNT) return nullptr;
        if (!mTemplates[type]) mTemplates[type] = buildTemplate(mCamera, type);
        return mTemplates[type];
    }

    int configure(camera3_stream_configuration_t* c) {
        if (!c || !c->num_streams || !c->streams) return -EINVAL;
        const auto sizes = outputSizes(mCamera, fullSize(mCamera)), fast = outputSizes(mCamera, false);
        int blobs = 0;
        bool encoder = false, large = false;
        for (uint32_t i = 0; i < c->num_streams; i++) {
            camera3_stream_t* s = c->streams[i];
            if (s->stream_type != CAMERA3_STREAM_OUTPUT || s->rotation) return -EINVAL;
            if (std::none_of(sizes.begin(), sizes.end(),
                             [&](const Size& z) { return z.w == (int)s->width && z.h == (int)s->height; })) {
                ALOGE("no %ux%u output", s->width, s->height);
                return -EINVAL;
            }
            encoder |= (s->usage & GRALLOC_USAGE_HW_VIDEO_ENCODER) != 0;
            large |= std::none_of(fast.begin(), fast.end(),
                                  [&](const Size& z) { return z.w == (int)s->width && z.h == (int)s->height; });
            switch (s->format) {
                case HAL_PIXEL_FORMAT_BLOB:
                    if (++blobs > 1) return -EINVAL;
                    s->max_buffers = 2;
                    break;
                case HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED:
                    /*
                     * The GPU and the display take RGBA for sure; a buffer for the encoder alone gets the YUV layout
                     * gralloc picks.
                     */
                    if (!(s->usage & GRALLOC_USAGE_HW_VIDEO_ENCODER) || (s->usage & (GRALLOC_USAGE_HW_TEXTURE | GRALLOC_USAGE_HW_COMPOSER)))
                        s->format = HAL_PIXEL_FORMAT_RGBA_8888;
                    s->max_buffers = kPipelineDepth;
                    break;
                case HAL_PIXEL_FORMAT_YCbCr_420_888:
                case HAL_PIXEL_FORMAT_RGBA_8888:
                    s->max_buffers = kPipelineDepth;
                    break;
                default:
                    ALOGE("format %x is not supported", s->format);
                    return -EINVAL;
            }
            s->usage |= GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
        }
        /* recording with the rear camera needs no more than the binned sensor, which is twice as fast */
        const bool full = fullSize(mCamera) && (mCamera || !encoder || large);
        flush();
        std::unique_lock<std::mutex> l(mLock);
        if (mRunning && full == mFull) return 0; /* the source runs with its largest size */
        l.unlock();
        stopThreads();
        mSource.reset(testPattern() ? createTestPattern() : useRaw() ? createRawSource() : createPipeline());
        mMode = sensorMode(mCamera, full);
        mFull = full;
        mUnit = sensorMode(mCamera, fullSize(mCamera)).crop.w / mMode.crop.w;
        mZoom = {};
        initControls(&mControls, mCamera, mMode);
        const SourceConfig config = {mCamera, mMode, mMode.crop.w, mMode.crop.h};
        int ret = mSource->start(config);
        if (ret) {
            ALOGE("camera %d does not start: %s", mCamera, strerror(-ret));
            mSource.reset();
            return -ENODEV;
        }
        mExit = false;
        mRunning = true;
        mSettings.reset();
        mShots.clear();
        mAeState = ANDROID_CONTROL_AE_STATE_INACTIVE;
        mEngine = std::thread([this] { engine(); });
        mJpeg = std::thread([this] { jpegLoop(); });
        return 0;
    }

    void stopThreads() {
        {
            std::lock_guard<std::mutex> l(mLock);
            mExit = true;
        }
        mWake.notify_all();
        if (mEngine.joinable()) mEngine.join();
        if (mJpeg.joinable()) mJpeg.join();
        if (mSource) mSource->stop();
        mSource.reset();
        mRunning = false;
    }

    int request(camera3_capture_request_t* r) {
        if (!r || !r->num_output_buffers || !r->output_buffers || r->input_buffer) return -EINVAL;
        std::unique_lock<std::mutex> l(mLock);
        if (r->settings) mSettings = std::make_shared<Metadata>(r->settings);
        if (!mSettings || !mSettings->get()) return -EINVAL;
        if (!mRunning) return -ENODEV;
        Request q;
        q.frame = r->frame_number;
        q.settings = mSettings;
        q.buffers.assign(r->output_buffers, r->output_buffers + r->num_output_buffers);
        const Settings s = {mSettings->get()};
        const int intent = s.u8(ANDROID_CONTROL_CAPTURE_INTENT, 0), ae = flashMode(s);
        q.still = intent == ANDROID_CONTROL_CAPTURE_INTENT_STILL_CAPTURE;
        q.flash = ae == ANDROID_CONTROL_AE_MODE_ON_ALWAYS_FLASH ||
                  (ae == ANDROID_CONTROL_AE_MODE_ON && s.u8(ANDROID_FLASH_MODE, 0) == ANDROID_FLASH_MODE_SINGLE);
        q.aeTrigger = s.u8(ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, 0);
        mPending.push_back(std::move(q));
        mWake.notify_all();
        mIdle.wait_for(l, std::chrono::seconds(2), [&] { return mPending.size() <= 2 || mExit; });
        return 0;
    }

    /* gives back everything that has not been given to the sensor yet and waits for the rest */
    int flush() {
        std::unique_lock<std::mutex> l(mLock);
        if (!mRunning) return 0;
        mFlushing = true;
        mWake.notify_all();
        const bool done = mIdle.wait_for(l, std::chrono::seconds(3),
                                         [&] { return (mPending.empty() && !mActive && mPictures.empty()) || mExit; });
        mFlushing = false;
        if (!done) ALOGE("flush: timeout");
        return done ? 0 : -ETIMEDOUT;
    }

    void dump(int fd) {
        std::lock_guard<std::mutex> l(mLock);
        dprintf(fd, "J3 camera %d: %s, %zu pending, %d active, frames %u, lost %u, last %lld ms ago, AE state %d, LED %d\n",
                mCamera, mRunning ? "running" : "stopped", mPending.size(), mActive, mFrames, mLost,
                (long long)(mLastFrame ? (now() - mLastFrame) / 1000000 : -1), mAeState, mLed);
    }

    /* ---- engine ---- */

    struct Active {
        uint32_t seq;
        bool real;
        Request request;
        Rect zoom;
    };

    void engine() {
        pthread_setname_np(pthread_self(), "j3cam-engine");
        int64_t lastFrame = now();
        while (true) {
            std::deque<Request> cancelled;
            {
                std::lock_guard<std::mutex> l(mLock);
                if (mExit) break;
                if (mFlushing) cancelled.swap(mPending);
            }
            for (auto& r : cancelled) fail(r);
            if (!cancelled.empty()) mIdle.notify_all();
            while (submit()) {}
            Frame f;
            const int ret = mSource->wait(&f, 100);
            if (ret == 0) {
                lastFrame = now();
                finish(f);
            } else if (ret != -EAGAIN || now() - lastFrame > 5000000000LL) {
                ALOGE("no frames from the camera (%d)", ret);
                deviceError();
                break;
            }
        }
        /* nothing may stay with us */
        std::deque<Request> rest;
        {
            std::lock_guard<std::mutex> l(mLock);
            rest.swap(mPending);
            for (auto& a : mShots)
                if (a.real) rest.push_back(std::move(a.request));
            mShots.clear();
            mActive = 0;
            mExit = true;
        }
        std::sort(rest.begin(), rest.end(), [](const Request& a, const Request& b) { return a.frame < b.frame; });
        for (auto& r : rest) fail(r);
        mWake.notify_all();
        mIdle.notify_all();
    }

    bool submit() {
        std::unique_lock<std::mutex> l(mLock);
        const int queued = mShots.size();
        if (queued >= kAhead || mSource->freeSlots() < 1) return false;
        Active a = {};
        a.seq = ++mSeq;
        const bool dark = mDark;
        if (!mPending.empty()) {
            Request& r = mPending.front();
            const Settings s = {r.settings->get()};
            const int mode = flashMode(s);
            const bool automatic = mode == ANDROID_CONTROL_AE_MODE_ON_AUTO_FLASH;
            /* the LED must be on and the exposure settled before a still picture with flash */
            const bool flash = r.flash || (automatic && dark);
            const bool torch = s.u8(ANDROID_FLASH_MODE, 0) == ANDROID_FLASH_MODE_TORCH &&
                               mode == ANDROID_CONTROL_AE_MODE_ON;
            mTorch = torch;
            if (torch) led(kLedLevels);
            else if (r.still && flash && !mFlashOn) startFlash();
            else if (r.aeTrigger == ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_START && flash && !mFlashOn) startFlash();
            if (r.aeTrigger == ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_START) mPrecapture = true, mPrecaptureFrom = a.seq, mPrecaptureFrames = 0;
            if (r.aeTrigger == ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_CANCEL) mPrecapture = false, stopFlash();
            if (!(r.still && mFlashOn && !mFlashReady)) {
                a.real = true;
                a.request = std::move(r);
                mPending.pop_front();
                mActive++;
                translate({a.request.settings->get()});
            }
        }
        if (!a.real && queued >= kIdleAhead) return false;
        if (mFlashOn && !mPrecapture && mFlashReady && now() - mFlashSince > kLedTimeout) stopFlash();

        Shot shot = {};
        shot.seq = a.seq;
        shot.ctl = mControls;
        shot.zoom = mZoom.w ? mZoom : Rect{0, 0, mMode.crop.w, mMode.crop.h};
        shot.outW = 640;
        shot.outH = 480;
        shot.idle = !a.real;
        if (a.real) chooseSize(a.request, &shot);
        for (auto& b : a.request.buffers) shot.fine |= b.stream->format == HAL_PIXEL_FORMAT_BLOB;
        a.zoom = shot.zoom;
        /* a trigger is for one shot */
        mControls.aa.afTrigger = AA_AF_TRIGGER_IDLE;
        const int ret = mSource->queue(shot);
        if (ret) {
            ALOGE("shot %u: %s", shot.seq, strerror(-ret));
            if (a.real) {
                mActive--;
                l.unlock();
                fail(a.request);
                mIdle.notify_all();
            }
            return false;
        }
        mShots.push_back(std::move(a));
        l.unlock();
        mIdle.notify_all();
        return true;
    }

    /* one picture serves all outputs of a request: as large as the largest, in its shape when all have the same */
    void chooseSize(const Request& r, Shot* shot) {
        int w = 0, h = 0;
        bool same = true;
        for (auto& b : r.buffers) {
            const int bw = b.stream->width, bh = b.stream->height;
            if (w && abs(bw * h - bh * w) > std::max(bw, w) * 2) same = false;
            w = std::max(w, bw);
            h = std::max(h, bh);
        }
        Rect& z = shot->zoom;
        if (same) {
            Image part = centerCrop({nullptr, nullptr, z.w, z.h, 0}, w, h);
            z.x += ((z.w - part.w) / 2) & ~1;
            z.y += ((z.h - part.h) / 2) & ~1;
            z.w = part.w;
            z.h = part.h;
            /* the fast modes are smaller than 720p: smaller in the same shape, or the picture comes out stretched (tester, 2026-12-26) */
            const double shrink = std::min({1.0, (double)mMode.crop.w / w, (double)mMode.crop.h / h});
            w = (int)(w * shrink) & ~1;
            h = (int)(h * shrink) & ~1;
        } else {
            /* the whole field, scaled so that every cut out of it is large enough */
            const double scale = std::min({std::max((double)w / z.w, (double)h / z.h), (double)mMode.crop.w / z.w,
                                           (double)mMode.crop.h / z.h});
            w = std::min((int)(z.w * scale + 1) & ~1, mMode.crop.w);
            h = std::min((int)(z.h * scale + 1) & ~1, mMode.crop.h);
        }
        shot->outW = std::min(w, mMode.crop.w);
        shot->outH = std::min(h, mMode.crop.h);
    }

    void region(const Settings& s, uint32_t tag, uint32_t* to, bool* used) const {
        camera_metadata_ro_entry_t e;
        *used = false;
        if (!s.find(tag, &e) || e.count < 5 || e.data.i32[4] <= 0 || e.data.i32[2] <= e.data.i32[0] ||
            e.data.i32[3] <= e.data.i32[1]) {
            for (int i = 0; i < 4; i++) to[i] = 0;
            to[4] = 1000;
            return;
        }
        for (int i = 0; i < 5; i++) to[i] = std::max(e.data.i32[i], 0) / (i < 4 ? mUnit : 1);
        *used = true;
    }

    void translate(const Settings& s) {
        camera2_ctl& c = mControls;
        bool touched;
        c.aa.captureIntent = (aa_capture_intent)s.u8(ANDROID_CONTROL_CAPTURE_INTENT, 1);
        region(s, ANDROID_CONTROL_AE_REGIONS, c.aa.aeRegions, &touched);
        c.aa.aeMode = touched ? AA_AEMODE_SPOT_TOUCH : AA_AEMODE_CENTER;
        c.aa.aeLock = s.u8(ANDROID_CONTROL_AE_LOCK, 0) ? AA_AE_LOCK_ON : AA_AE_LOCK_OFF;
        c.aa.aeExpCompensation = std::clamp(s.i32(ANDROID_CONTROL_AE_EXPOSURE_COMPENSATION, 0), -4, 4);
        c.aa.aeAntibandingMode = (aa_ae_antibanding_mode)(std::clamp(s.u8(ANDROID_CONTROL_AE_ANTIBANDING_MODE, 3), 0, 3) + 1);
        const int high = std::clamp(s.i32(ANDROID_CONTROL_AE_TARGET_FPS_RANGE, mMode.fps, 1), 1, mMode.fps);
        c.aa.aeTargetFpsRange[0] = std::clamp(s.i32(ANDROID_CONTROL_AE_TARGET_FPS_RANGE, 15, 0), 1, high);
        c.aa.aeTargetFpsRange[1] = high;
        c.sensor.frameDuration = 1000000000LL / high;
        c.aa.awbLock = s.u8(ANDROID_CONTROL_AWB_LOCK, 0) ? AA_AWB_LOCK_ON : AA_AWB_LOCK_OFF;
        c.aa.awbMode = (aa_awbmode)(std::clamp(s.u8(ANDROID_CONTROL_AWB_MODE, 1), 1, 8) + 1);
        if (hasFocus(mCamera)) {
            c.aa.afMode = (aa_afmode)(std::clamp(s.u8(ANDROID_CONTROL_AF_MODE, 0), 0, 5) + 1);
            region(s, ANDROID_CONTROL_AF_REGIONS, c.aa.afRegions, &touched);
            c.aa.afTrigger = (aa_af_trigger)std::clamp(s.u8(ANDROID_CONTROL_AF_TRIGGER, 0), 0, 2);
            /* used with AF_MODE_OFF: the app moves the lens itself */
            camera_metadata_ro_entry_t e;
            const float distance = s.find(ANDROID_LENS_FOCUS_DISTANCE, &e) ? e.data.f[0] : 0;
            c.lens.focusDistance = distance > 0 ? std::min(distance, kNearestFocus) : 0; /* also for NaN */
        }
        const bool filter = s.u8(ANDROID_NOISE_REDUCTION_MODE, 1) != 0;
        c.noise.mode = filter ? PROCESSING_MODE_FAST : PROCESSING_MODE_OFF;
        c.edge.mode = s.u8(ANDROID_EDGE_MODE, 1) ? PROCESSING_MODE_FAST : PROCESSING_MODE_OFF;

        const int fw = mMode.crop.w, fh = mMode.crop.h;
        Rect z = {s.i32(ANDROID_SCALER_CROP_REGION, 0, 0) / mUnit, s.i32(ANDROID_SCALER_CROP_REGION, 0, 1) / mUnit,
                  s.i32(ANDROID_SCALER_CROP_REGION, fw * mUnit, 2) / mUnit,
                  s.i32(ANDROID_SCALER_CROP_REGION, fh * mUnit, 3) / mUnit};
        z.w = std::clamp(z.w, fw / 4, fw) & ~3;
        z.h = std::clamp(z.h, fh / 4, fh) & ~1;
        z.x = std::clamp(z.x, 0, fw - z.w) & ~1;
        z.y = std::clamp(z.y, 0, fh - z.h) & ~1;
        mZoom = z;
        for (int i = 0; i < 4; i++) c.scaler.cropRegion[i] = (&z.x)[i];
    }

    void led(int level) {
        if (level == mLed) return;
        setLed(mCamera, level);
        mLed = level;
    }
    void startFlash() {
        led(kLedLevels);
        mFlashOn = true;
        mFlashReady = false;
        mFlashFrames = 0;
        mFlashFrom = mSeq + 1;
        mFlashSince = now();
    }
    void stopFlash() {
        mFlashOn = mFlashReady = false;
        if (!mTorch) led(0);
    }

    void finish(const Frame& f) {
        Active a = {};
        std::vector<Active> lost;
        bool found = false;
        {
            std::lock_guard<std::mutex> l(mLock);
            mFrames++;
            mLastFrame = now();
            while (!mShots.empty() && (int32_t)(mShots.front().seq - f.seq) <= 0) {
                Active x = std::move(mShots.front());
                mShots.pop_front();
                if (x.seq == f.seq) {
                    a = std::move(x);
                    found = true;
                } else {
                    mLost++;
                    if (x.real) lost.push_back(std::move(x));
                }
            }
            if (f.dm) updateState(f);
        }
        for (auto& x : lost) fail(x.request);
        if (found && a.real) {
            if (f.ok) deliver(a, f);
            else fail(a.request);
        }
        mSource->release(f.index);
        std::lock_guard<std::mutex> l(mLock);
        mActive -= lost.size() + (found && a.real);
        if (found && a.real && a.request.still && mFlashOn) {
            /* further stills of a burst find the LED on again */
            bool more = false;
            for (auto& p : mPending) more |= p.still;
            for (auto& s : mShots) more |= s.real && s.request.still;
            if (!more) stopFlash();
        }
        mIdle.notify_all();
    }

    void updateState(const Frame& f) {
        const camera2_dm& d = *f.dm;
        int ae = d.aa.aeState >= AE_STATE_LOCKED_CONVERGED ? (d.aa.aeState == AE_STATE_SEARCHING_FLASH_REQUIRED
                                                                      ? ANDROID_CONTROL_AE_STATE_SEARCHING
                                                                      : ANDROID_CONTROL_AE_STATE_LOCKED)
                                                           : (int)d.aa.aeState - 1;
        ae = std::clamp(ae, 0, 5);
        const bool settled = ae == ANDROID_CONTROL_AE_STATE_CONVERGED || ae == ANDROID_CONTROL_AE_STATE_LOCKED ||
                             ae == ANDROID_CONTROL_AE_STATE_FLASH_REQUIRED;
        if (!mFlashOn && !mTorch && d.sensor.sensitivity)
            mDark = (double)d.sensor.sensitivity * d.sensor.exposureTime > 400.0 * 30e6;
        if (mFlashOn && !mFlashReady && (int32_t)(f.seq - mFlashFrom) >= 0) {
            mFlashFrames++;
            mFlashReady = (settled && mFlashFrames >= kWarmup) || mFlashFrames >= kMaxWarmup;
        }
        if (mPrecapture && (int32_t)(f.seq - mPrecaptureFrom) >= 0) {  // earlier frames are not in the app's answer
            // at least two results say PRECAPTURE: Samsung's camera waits for that word (up to 5 s) even when exposure is settled already
            if (mFlashOn ? mFlashReady : (++mPrecaptureFrames > 2 && settled) || mPrecaptureFrames > kMaxWarmup) {
                mPrecapture = false;
                mPrecaptureFrames = 0;
            } else {
                ae = ANDROID_CONTROL_AE_STATE_PRECAPTURE;
            }
        }
        if (ae == ANDROID_CONTROL_AE_STATE_PRECAPTURE && !mPrecapture) ae = ANDROID_CONTROL_AE_STATE_CONVERGED;
        if (ae == ANDROID_CONTROL_AE_STATE_CONVERGED && mDark && !mFlashOn) ae = ANDROID_CONTROL_AE_STATE_FLASH_REQUIRED;
        mAeState = ae;
    }

    void deliver(Active& a, const Frame& f) {
        Request& r = a.request;
        const int64_t t = std::max(f.timestamp, mLastTimestamp + 1);
        mLastTimestamp = t;
        camera3_notify_msg_t msg = {};
        msg.type = CAMERA3_MSG_SHUTTER;
        msg.message.shutter = {.frame_number = r.frame, .timestamp = (uint64_t)t};
        mCallback->notify(mCallback, &msg);

        const Settings s = {r.settings->get()};
        Metadata m(s.m, 40, 1024);
        const camera2_dm* d = f.dm;
        int ae, ledOn;
        {
            std::lock_guard<std::mutex> l(mLock);
            ae = mAeState;
            ledOn = mLed;
        }
        m.i64(ANDROID_SENSOR_TIMESTAMP, {t});
        m.u8(ANDROID_REQUEST_PIPELINE_DEPTH, {kAhead});
        m.u8(ANDROID_CONTROL_AE_STATE, {(uint8_t)ae});
        m.u8(ANDROID_CONTROL_AF_STATE,
             {(uint8_t)(!hasFocus(mCamera) || !d ? 0 : std::clamp((int)d->aa.afState - 1, 0, 6))});
        m.u8(ANDROID_CONTROL_AWB_STATE, {(uint8_t)(d ? std::clamp((int)d->aa.awbState - 1, 0, 3) : 0)});
        m.u8(ANDROID_FLASH_STATE, {(uint8_t)(ledOn ? ANDROID_FLASH_STATE_FIRED : ANDROID_FLASH_STATE_READY)});
        m.u8(ANDROID_LENS_STATE, {(uint8_t)(d && d->lens.state == LENS_STATE_MOVING ? ANDROID_LENS_STATE_MOVING
                                                                                    : ANDROID_LENS_STATE_STATIONARY)});
        m.f32(ANDROID_LENS_FOCAL_LENGTH, {focalLength(mCamera)});
        m.f32(ANDROID_LENS_APERTURE, {aperture(mCamera)});
        m.f32(ANDROID_LENS_FOCUS_DISTANCE, {hasFocus(mCamera) && d ? d->lens.focusDistance : 0.0f});
        const int64_t exposure = d ? d->sensor.exposureTime : 0;
        const int iso = d ? d->sensor.sensitivity : 0;
        m.i64(ANDROID_SENSOR_EXPOSURE_TIME, {exposure});
        m.i32(ANDROID_SENSOR_SENSITIVITY, {iso});
        m.i64(ANDROID_SENSOR_FRAME_DURATION,
              {d && d->sensor.frameDuration ? (int64_t)d->sensor.frameDuration : 1000000000LL / mMode.fps});
        m.i64(ANDROID_SENSOR_ROLLING_SHUTTER_SKEW, {1000000000LL / mMode.fps - 1000000});
        m.u8(ANDROID_STATISTICS_SCENE_FLICKER, {ANDROID_STATISTICS_SCENE_FLICKER_NONE});
        m.u8(ANDROID_STATISTICS_LENS_SHADING_MAP_MODE, {ANDROID_STATISTICS_LENS_SHADING_MAP_MODE_OFF});
        m.u8(ANDROID_STATISTICS_FACE_DETECT_MODE, {ANDROID_STATISTICS_FACE_DETECT_MODE_OFF});
        if (!m.ok()) ALOGE("result %u: metadata is incomplete", r.frame);

        const Image src = {const_cast<uint8_t*>(f.y), const_cast<uint8_t*>(f.vu), f.w, f.h, f.stride};
        std::vector<camera3_stream_buffer_t> done;
        std::unique_ptr<Picture> picture;
        const int64_t begin = now();
        for (auto b : r.buffers) {
            const bool ready = waitFence(&b);
            if (b.stream->format == HAL_PIXEL_FORMAT_BLOB) {
                if (!ready) {
                    b.status = CAMERA3_BUFFER_STATUS_ERROR;
                    bufferError(r.frame, b.stream);
                    done.push_back(b);
                    continue;
                }
                if (!picture) picture = takePicture(src, b.stream->width, b.stream->height);
                picture->buffers.push_back(b);
                continue;
            }
            b.status = ready && fill(b, src) ? CAMERA3_BUFFER_STATUS_OK : CAMERA3_BUFFER_STATUS_ERROR;
            if (b.status) bufferError(r.frame, b.stream);
            done.push_back(b);
        }
        mFillTime += now() - begin;
        if (++mFilled == 100) {
            ALOGI("camera %d: %.1f ms to fill the buffers of a request, %.1f pictures per second", mCamera, mFillTime / 1e8,
                  mFillFrom ? 1e11 / (now() - mFillFrom) : 0.0);
            mFilled = mFillTime = 0;
            mFillFrom = now();
        }
        camera_metadata_t* meta = m.release();
        camera3_capture_result_t result = {};
        result.frame_number = r.frame;
        result.result = meta;
        result.num_output_buffers = done.size();
        result.output_buffers = done.data();
        result.partial_result = 1;
        mCallback->process_capture_result(mCallback, &result);
        free_camera_metadata(meta);
        if (picture) {
            picture->frame = r.frame;
            picture->info = jpegInfo(s, exposure, iso, ledOn);
            std::lock_guard<std::mutex> l(mLock);
            mPictures.push_back(std::move(picture));
            mWake.notify_all();
        }
    }

    static bool waitFence(camera3_stream_buffer_t* b) {
        bool ok = true;
        if (b->acquire_fence >= 0) {
            pollfd p = {b->acquire_fence, POLLIN, 0};
            int n;
            do {
                n = poll(&p, 1, 1000);
            } while (n < 0 && errno == EINTR);
            ok = n == 1 && !(p.revents & (POLLERR | POLLNVAL));
            close(b->acquire_fence);
        }
        b->acquire_fence = b->release_fence = -1;
        return ok;
    }

    bool fill(const camera3_stream_buffer_t& b, const Image& whole) {
        const Parallel run = [this](int n, const auto& job) { mSource->parallel(n, job); };
        const int w = b.stream->width, h = b.stream->height;
        const Image src = centerCrop(whole, w, h);
        GraphicBufferMapper& mapper = GraphicBufferMapper::get();
        const android::Rect all(w, h);
        const uint32_t usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
        const buffer_handle_t handle = *b.buffer;
        if (b.stream->format == HAL_PIXEL_FORMAT_RGBA_8888) {
            void* out = nullptr;
            status_t ret = mapper.lock(handle, usage, all, &out);
            if (ret || !out) {
                ALOGE("cannot lock an RGBA buffer: %d", ret);
                return false;
            }
            const private_handle_t* p = exynosHandle(handle);
            const int stride = (p ? p->stride : (w + 15) & ~15) * 4;
            if (src.w == w && src.h == h) {
                run(h, [&](int from, int to) { nv21ToRgba(src, static_cast<uint8_t*>(out), stride, from, to); });
            } else {
                static thread_local std::vector<uint8_t> small;
                small.resize(w * h * 3 / 2);
                const Image s = {small.data(), small.data() + w * h, w, h, w};
                scaleNv21(src, s, run);
                run(h, [&](int from, int to) { nv21ToRgba(s, static_cast<uint8_t*>(out), stride, from, to); });
            }
            mapper.unlock(handle);
            return true;
        }
        android_ycbcr yuv = {};
        status_t ret = mapper.lockYCbCr(handle, usage, all, &yuv);
        if (ret || !yuv.y || !yuv.cb || !yuv.cr) {
            ALOGE("cannot lock a YUV buffer: %d", ret);
            return false;
        }
        auto* y = static_cast<uint8_t*>(yuv.y);
        auto* cb = static_cast<uint8_t*>(yuv.cb);
        auto* cr = static_cast<uint8_t*>(yuv.cr);
        scalePlane<1>(src.y, src.w, src.h, src.stride, y, w, h, yuv.ystride, run);
        if (yuv.chroma_step == 2 && cb == cr + 1) {
            scalePlane<2>(src.vu, src.w / 2, src.h / 2, src.stride, cr, w / 2, h / 2, yuv.cstride, run);
        } else {
            static thread_local std::vector<uint8_t> chroma;
            const uint8_t* vu = src.vu;
            int stride = src.stride;
            if (src.w != w || src.h != h) {
                chroma.resize(w * (h / 2));
                scalePlane<2>(src.vu, src.w / 2, src.h / 2, src.stride, chroma.data(), w / 2, h / 2, w, run);
                vu = chroma.data();
                stride = w;
            }
            for (int j = 0; j < h / 2; j++) {
                const uint8_t* s = vu + j * stride;
                uint8_t *u = cb + j * yuv.cstride, *v = cr + j * yuv.cstride;
                if (yuv.chroma_step == 1) {
                    splitVu(s, v, u, w / 2);
                } else {
                    for (int x = 0; x < w / 2; x++) {
                        v[x * yuv.chroma_step] = s[2 * x];
                        u[x * yuv.chroma_step] = s[2 * x + 1];
                    }
                }
            }
        }
        mapper.unlock(handle);
        return true;
    }

    static std::unique_ptr<Picture> takePicture(const Image& whole, int w, int h) {
        auto p = std::make_unique<Picture>();
        p->w = w;
        p->h = h;
        p->data.resize(w * h * 3 / 2);
        scaleNv21(centerCrop(whole, w, h), {p->data.data(), p->data.data() + w * h, w, h, w});
        return p;
    }

    JpegInfo jpegInfo(const Settings& s, int64_t exposure, int iso, bool flash) const {
        JpegInfo i = {};
        i.quality = s.u8(ANDROID_JPEG_QUALITY, 95);
        i.orientation = s.i32(ANDROID_JPEG_ORIENTATION, 0);
        i.thumbW = s.i32(ANDROID_JPEG_THUMBNAIL_SIZE, 0, 0);
        i.thumbH = s.i32(ANDROID_JPEG_THUMBNAIL_SIZE, 0, 1);
        i.thumbQuality = s.u8(ANDROID_JPEG_THUMBNAIL_QUALITY, 90);
        i.exposureNs = exposure;
        i.iso = iso;
        i.aperture = aperture(mCamera);
        i.focalLength = focalLength(mCamera);
        i.flash = flash;
        camera_metadata_ro_entry_t e;
        i.gps = s.find(ANDROID_JPEG_GPS_COORDINATES, &e) && e.count == 3;
        i.latitude = s.f64(ANDROID_JPEG_GPS_COORDINATES, 0, 0);
        i.longitude = s.f64(ANDROID_JPEG_GPS_COORDINATES, 1, 0);
        i.altitude = s.f64(ANDROID_JPEG_GPS_COORDINATES, 2, 0);
        i.gpsTime = s.i64(ANDROID_JPEG_GPS_TIMESTAMP, 0);
        if (s.find(ANDROID_JPEG_GPS_PROCESSING_METHOD, &e))
            memcpy(i.gpsMethod, e.data.u8, std::min(e.count, sizeof(i.gpsMethod) - 1));
        return i;
    }

    void jpegLoop() {
        pthread_setname_np(pthread_self(), "j3cam-jpeg");
        std::unique_lock<std::mutex> l(mLock);
        while (true) {
            mWake.wait(l, [&] { return !mPictures.empty() || (mExit && mShots.empty()); });
            if (mPictures.empty()) break;
            Picture& p = *mPictures.front(); /* stays in the list until it is given back: flush() waits for it */
            l.unlock();
            for (auto& b : p.buffers) {
                b.status = writeJpeg(p, b) ? CAMERA3_BUFFER_STATUS_OK : CAMERA3_BUFFER_STATUS_ERROR;
                if (b.status) bufferError(p.frame, b.stream);
            }
            camera3_capture_result_t result = {};
            result.frame_number = p.frame;
            result.num_output_buffers = p.buffers.size();
            result.output_buffers = p.buffers.data();
            mCallback->process_capture_result(mCallback, &result);
            l.lock();
            mPictures.pop_front();
            mIdle.notify_all();
        }
    }

    bool writeJpeg(const Picture& p, const camera3_stream_buffer_t& b) {
        /* the buffer is one row; its size comes from the handle, else from the framework's own formula */
        const private_handle_t* h = exynosHandle(*b.buffer);
        const bool full = fullSize(mCamera);
        const Size top = outputSizes(mCamera, full)[0];
        const int64_t most = jpegMaxSize(mCamera, full), least = 256 * 1024 + sizeof(camera3_jpeg_blob_t);
        size_t size = std::min<int64_t>(most, least + (most - least) * p.w * p.h / (top.w * top.h));
        if (h && h->width > 0) size = h->width;
        void* out = nullptr;
        GraphicBufferMapper& mapper = GraphicBufferMapper::get();
        status_t ret = mapper.lock(*b.buffer, GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN,
                                   android::Rect((int)size, 1), &out);
        if (ret || !out || size <= sizeof(camera3_jpeg_blob_t)) {
            ALOGE("cannot lock a JPEG buffer: %d", ret);
            return false;
        }
        auto* bytes = static_cast<uint8_t*>(out);
        const size_t room = size - sizeof(camera3_jpeg_blob_t);
        const int64_t start = now();
        const size_t n = encodeJpeg(p.data.data(), p.data.data() + p.w * p.h, p.w, p.h, p.w, p.info, bytes, room);
        const camera3_jpeg_blob_t blob = {CAMERA3_JPEG_BLOB_ID, (uint32_t)n};
        memcpy(bytes + room, &blob, sizeof(blob));
        mapper.unlock(*b.buffer);
        ALOGI("JPEG %dx%d: %zu of %zu bytes in %d ms", p.w, p.h, n, room, (int)((now() - start) / 1000000));
        return n > 0;
    }

    /* ---- errors ---- */

    void error(uint32_t frame, camera3_stream_t* stream, int code) {
        camera3_notify_msg_t msg = {};
        msg.type = CAMERA3_MSG_ERROR;
        msg.message.error = {.frame_number = frame, .error_stream = stream, .error_code = code};
        mCallback->notify(mCallback, &msg);
    }
    void bufferError(uint32_t frame, camera3_stream_t* stream) { error(frame, stream, CAMERA3_MSG_ERROR_BUFFER); }
    void deviceError() { error(0, nullptr, CAMERA3_MSG_ERROR_DEVICE); }

    void fail(Request& r) {
        error(r.frame, nullptr, CAMERA3_MSG_ERROR_REQUEST);
        for (auto& b : r.buffers) {
            b.status = CAMERA3_BUFFER_STATUS_ERROR;
            b.release_fence = b.acquire_fence; /* not used: hand the fence back */
            b.acquire_fence = -1;
        }
        camera3_capture_result_t result = {};
        result.frame_number = r.frame;
        result.num_output_buffers = r.buffers.size();
        result.output_buffers = r.buffers.data();
        mCallback->process_capture_result(mCallback, &result);
    }

    camera3_device_t mDevice;
    const int mCamera;
    const camera3_callback_ops_t* mCallback = nullptr;
    camera_metadata_t* mTemplates[CAMERA3_TEMPLATE_COUNT] = {};
    std::unique_ptr<FrameSource> mSource;
    SensorMode mMode = {};
    bool mFull = false;
    int mUnit = 1; /* pixels of the size the apps know per pixel of mMode */
    std::thread mEngine, mJpeg;
    int64_t mFillTime = 0, mFillFrom = 0; /* engine only */
    int mFilled = 0;

    std::mutex mLock;
    std::condition_variable mWake, mIdle;
    bool mExit = false, mRunning = false, mFlushing = false;
    std::shared_ptr<Metadata> mSettings;
    std::deque<Request> mPending;
    std::deque<Active> mShots;
    std::deque<std::unique_ptr<Picture>> mPictures;
    int mActive = 0;
    uint32_t mSeq = 0, mFrames = 0, mLost = 0;
    int64_t mLastFrame = 0, mLastTimestamp = 0;
    camera2_ctl mControls;
    Rect mZoom = {};
    int mAeState = 0, mLed = 0, mFlashFrames = 0, mPrecaptureFrames = 0;
    uint32_t mFlashFrom = 0, mPrecaptureFrom = 0;
    int64_t mFlashSince = 0;
    bool mTorch = false, mFlashOn = false, mFlashReady = false, mPrecapture = false, mDark = false;
};

std::mutex Device::sOpenLock;
bool Device::sOpen = false;

}  // namespace

int openCamera(const hw_module_t* module, int camera, hw_device_t** device) {
    if (!camerasUsable()) {
        ALOGW("open camera %d: no sensor driver (torch only)", camera);
        return -ENODEV;
    }
    {
        std::lock_guard<std::mutex> l(Device::sOpenLock);
        if (Device::sOpen) return -EUSERS; /* one ISP: one camera at a time */
        Device::sOpen = true;
    }
    *device = (new Device(module, camera))->hw();
    return 0;
}
