/*
 * Galaxy J3 2017 camera HAL: pictures from the raw frames of the sensor, without Samsung's ISP library.
 *
 * The sensor node (/dev/video101 rear, 102 front; kernel with fimc_is.nolib=1) gives 10 bit Bayer frames in RAM. Every
 * 2x2 Bayer cell becomes one pixel here, so the picture has half the width and height of the sensor mode. Black level,
 * white balance (grey world), tone curve, exposure and gain are done on the CPU, and so is the
 * focus of the rear camera (contrast). No noise filter or lens shading correction.
 */
#define LOG_TAG "j3_camera"

#include <cutils/properties.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <log/log.h>
#include <math.h>
#include <poll.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "image.h"
#include "characteristics.h"
#include "source.h"

namespace {

/* videodev2_exynos_camera.h */
constexpr uint32_t kCidStream = 0x9A100E;
constexpr uint32_t kCidExposure = 0x9A3001; /* us */
constexpr uint32_t kCidGain = 0x9A3012;     /* analog, x 1000 */
constexpr uint32_t kCidFocus = 0x9A30C9;    /* lens position 0 (far) .. 1023 (near) */
constexpr int kSensorName[2] = {8 /* S5K3L2 */, 17 /* S5K5E3 */};
constexpr const char* kNode[2] = {"/dev/video101", "/dev/video102"};
constexpr uint32_t kType = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

constexpr int kRaw = 4, kPictures = 6;
constexpr int kBlack = 64, kWhite = 1023;
constexpr int kSettle = 3;           /* frames until a new exposure is in the picture */
constexpr double kTarget = 0.16;     /* linear mean of the picture, about 45 % grey after the tone curve */
constexpr int kMinUs = 60, kMaxUs = 32000, kHumUs = 10000 /* 50 Hz light flickers with 100 Hz */;
constexpr double kMaxGain = 15.5;
/* focus: the lens is moved in steps from far to near, and then to the sharpest place */
constexpr int kLensFar = 200, kLensNear = 800, kLensStep = 50, kLensSteps = (kLensNear - kLensFar) / kLensStep + 1;
constexpr int kLensRest = 350;                /* when nothing is known */
constexpr int64_t kLensMove = 12000000;       /* the lens has settled */
constexpr int64_t kReadout = 33000000;        /* first to last line of a frame */
constexpr int64_t kKeep = 3000000000LL;       /* a focus this old is still good after a change of the sensor mode */

int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

int xioctl(int fd, unsigned long request, void* arg) {
    int ret;
    do {
        ret = ioctl(fd, request, arg);
    } while (ret < 0 && errno == EINTR);
    return ret < 0 ? -errno : 0;
}

/* runs one job in horizontal strips on three CPUs */
class Strips {
  public:
    ~Strips() { stop(); }
    void start() {
        if (!mThreads.empty()) return;
        mExit = false;
        for (int i = 1; i < kParts; i++) mThreads.emplace_back([this, i] { loop(i); });
    }
    void stop() {
        {
            std::lock_guard<std::mutex> l(mLock);
            mExit = true;
        }
        mWake.notify_all();
        for (auto& t : mThreads) t.join();
        mThreads.clear();
    }
    /* rows 0..n (n even), each strip starts at an even row */
    void run(int n, const std::function<void(int, int)>& job) {
        {
            std::lock_guard<std::mutex> l(mLock);
            mJob = &job;
            mRows = n;
            mLeft = kParts - 1;
            mRound++;
        }
        mWake.notify_all();
        job(0, edge(1, n));
        std::unique_lock<std::mutex> l(mLock);
        mDone.wait(l, [this] { return !mLeft; });
        mJob = nullptr;
    }

  private:
    static constexpr int kParts = 3;
    static int edge(int part, int n) { return n * part / kParts & ~1; }
    void loop(int part) {
        uint32_t seen = 0;
        std::unique_lock<std::mutex> l(mLock);
        while (true) {
            mWake.wait(l, [&] { return mExit || (mJob && mRound != seen); });
            if (mExit) return;
            seen = mRound;
            const auto* job = mJob;
            const int from = edge(part, mRows), to = part == kParts - 1 ? mRows : edge(part + 1, mRows);
            l.unlock();
            (*job)(from, to);
            l.lock();
            if (!--mLeft) mDone.notify_all();
        }
    }
    std::mutex mLock;
    std::condition_variable mWake, mDone;
    std::vector<std::thread> mThreads;
    const std::function<void(int, int)>* mJob = nullptr;
    int mRows = 0, mLeft = 0;
    uint32_t mRound = 0;
    bool mExit = false;
};

/* positions of the colours in a 2x2 cell: 0 1 / 2 3 */
struct Pattern {
    int r, g1, g2, b;
};
Pattern pattern(int camera) {
    char v[PROPERTY_VALUE_MAX] = {};
    property_get(camera ? "debug.j3cam.bayer1" : "debug.j3cam.bayer0", v, "grbg");
    if (!strcmp(v, "rggb")) return {0, 1, 2, 3};
    if (!strcmp(v, "bggr")) return {3, 1, 2, 0};
    if (!strcmp(v, "gbrg")) return {2, 0, 3, 1};
    return {1, 0, 3, 2};
}

class RawSource : public FrameSource {
  public:
    ~RawSource() override { stop(); }

    int start(const SourceConfig& config) override {
        std::lock_guard<std::mutex> l(mLock);
        mConfig = config;
        mPattern = pattern(config.camera);
        mW = config.mode.sw * 2;
        mH = config.mode.sh * 2;
        const int ret = open();
        if (ret) {
            close();
            return ret;
        }
        mStrips.start();
        for (auto& p : mPictures) p.busy = false;
        mShots.clear();
        mUs = 10000;
        mGain = 2;
        mRed = 1.8;
        mBlue = 1.6;
        mSince = mSteady = 0;
        mFirst = true;
        control(kCidGain, lround(mGain * 1000));
        control(kCidExposure, mUs);
        startFocus();
        ALOGI("raw camera %d: %dx%d at %d fps", config.camera, mW, mH, config.mode.fps);
        return 0;
    }

    void stop() override {
        std::lock_guard<std::mutex> l(mLock);
        mStrips.stop();
        close();
        mShots.clear();
        for (auto& p : mPictures) {
            p.data = {};
            p.busy = false;
        }
    }

    int freeSlots() override {
        std::lock_guard<std::mutex> l(mLock);
        int n = 0;
        for (auto& p : mPictures) n += !p.busy;
        return n - (int)mShots.size();
    }

    int queue(const Shot& shot) override {
        std::lock_guard<std::mutex> l(mLock);
        if (mFd < 0) return -ENODEV;
        if (shot.outW > mConfig.maxW || shot.outH > mConfig.maxH || shot.outW < 2 || shot.outH < 2) return -EINVAL;
        int busy = 0;
        for (auto& p : mPictures) busy += p.busy;
        if (busy + (int)mShots.size() >= kPictures) return -EBUSY;
        mShots.push_back(shot);
        return 0;
    }

    int wait(Frame* f, int timeout_ms) override {
        int fd;
        {
            std::lock_guard<std::mutex> l(mLock);
            if (mFd < 0) return -ENODEV;
            if (mShots.empty()) return -EAGAIN;
            fd = mFd;
        }
        pollfd p = {fd, POLLIN, 0};
        const int n = poll(&p, 1, timeout_ms);
        if (n < 0) return errno == EINTR ? -EAGAIN : -errno;
        if (!n) return -EAGAIN;
        if (p.revents & (POLLERR | POLLNVAL) && !(p.revents & POLLIN)) return -EIO;

        std::lock_guard<std::mutex> l(mLock);
        if (mFd < 0) return -ENODEV;
        /* the newest frame; older ones go straight back */
        int index = -1;
        int64_t time = 0;
        for (int i = 0; i < kRaw; i++) {
            /* the driver logs an error for a try without a frame */
            pollfd more = {mFd, POLLIN, 0};
            if (i && (poll(&more, 1, 0) != 1 || !(more.revents & POLLIN))) break;
            int got;
            int64_t t;
            bool bad;
            const int ret = dequeue(&got, &t, &bad);
            if (ret == -EAGAIN) break;
            if (ret) return ret;
            if (bad) {
                mBad++;
                if (mBad % 30 == 1) ALOGW("raw camera: %d broken frames", mBad);
                enqueue(got);
                continue;
            }
            if (index >= 0) enqueue(index);
            index = got;
            time = t;
        }
        if (index < 0 || mShots.empty()) {
            if (index >= 0) enqueue(index);
            return -EAGAIN;
        }
        const Shot shot = mShots.front();
        mShots.pop_front();
        int slot = 0;
        while (slot < kPictures && mPictures[slot].busy) slot++;
        if (slot == kPictures) { /* queue() keeps this from happening */
            enqueue(index);
            return -EIO;
        }
        Picture& out = mPictures[slot];
        const auto* raw = static_cast<const uint16_t*>(mMaps[index].address[0]);
        out.dm = {};
        const int64_t begin = now();
        measure(raw, shot, &out.dm);
        if (mLens) focus(raw, shot, time - mUsNow * 1000LL - kReadout, &out.dm);
        if (mLens) {
            out.dm.lens.focusDistance = std::clamp((mPosition - kLensFar) * kNearestFocus / (kLensNear - kLensFar), 0.0f, kNearestFocus);
            out.dm.lens.state = now() - mMoved < kLensMove ? LENS_STATE_MOVING : LENS_STATE_STATIONARY;
        }
        mUsNow = mUs;
        develop(raw, shot, &out);
        if (!shot.idle) mWork += now() - begin, mWorked++;
        if (mWorked == 100) {
            ALOGI("raw camera: %.1f ms per picture, %d us, gain %.2f, red %.2f, blue %.2f, %d broken frames", mWork / 1e8,
                  mUs, mGain, mRed, mBlue, mBad);
            mWork = mWorked = 0;
        }
        const int ret = enqueue(index);
        if (ret) ALOGE("raw camera: QBUF: %s", strerror(-ret));
        out.busy = true;
        *f = {};
        f->index = slot;
        f->seq = shot.seq;
        f->ok = true;
        f->w = shot.outW;
        f->h = shot.outH;
        f->stride = stride(shot.outW);
        f->y = out.data.data();
        f->vu = f->y + f->stride * f->h;
        f->timestamp = time - (int64_t)out.dm.sensor.exposureTime;
        f->dm = &out.dm;
        return 0;
    }

    void release(int index) override {
        std::lock_guard<std::mutex> l(mLock);
        if (index >= 0 && index < kPictures) mPictures[index].busy = false;
    }

    /* the thread that calls wait() is the only user of mStrips, and stop() comes after its end */
    void parallel(int n, const std::function<void(int, int)>& job) override { mStrips.run(n, job); }

  private:
    struct Map {
        void* address[2];
        size_t length[2];
    };
    struct Picture {
        std::vector<uint8_t> data;
        bool busy = false;
        camera2_dm dm;
    };

    static int stride(int w) { return (w + 15) & ~15; }

    /* ---- driver ---- */

    int control(uint32_t id, int value) {
        v4l2_control c = {id, value};
        const int ret = xioctl(mFd, VIDIOC_S_CTRL, &c);
        if (ret) ALOGE("raw camera: control %x = %d: %s", id, value, strerror(-ret));
        return ret;
    }

    int step(unsigned long request, void* arg, const char* name) {
        const int64_t t = now();
        const int ret = xioctl(mFd, request, arg);
        if (ret) ALOGE("raw camera: %s: %s", name, strerror(-ret));
        else ALOGI("raw camera: %s (%d ms)", name, (int)((now() - t) / 1000000));
        return ret;
    }

    int open() {
        const int camera = mConfig.camera;
        mFd = ::open(kNode[camera], O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (mFd < 0) {
            const int err = errno;
            ALOGE("open %s: %s", kNode[camera], strerror(err));
            return -err;
        }
        int ret, input = kSensorName[camera], type = kType;
        if ((ret = step(VIDIOC_S_INPUT, &input, "sensor on"))) return ret;
        v4l2_streamparm parm = {};
        parm.type = kType;
        parm.parm.capture.timeperframe = {1, (uint32_t)mConfig.mode.fps};
        if ((ret = step(VIDIOC_S_PARM, &parm, "frame rate"))) return ret;
        v4l2_format format = {};
        format.type = kType;
        format.fmt.pix_mp.width = mW;
        format.fmt.pix_mp.height = mH;
        format.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_SBGGR16;
        format.fmt.pix_mp.num_planes = 1;
        format.fmt.pix_mp.field = V4L2_FIELD_NONE;
        if ((ret = step(VIDIOC_S_FMT, &format, "sensor mode"))) return ret;
        v4l2_requestbuffers request = {};
        request.count = kRaw;
        request.type = kType;
        request.memory = V4L2_MEMORY_MMAP;
        if ((ret = step(VIDIOC_REQBUFS, &request, "buffers"))) return ret;
        mRequested = true;
        if (request.count != kRaw) return -ENOMEM;
        for (int i = 0; i < kRaw; i++) {
            v4l2_plane planes[3] = {};
            v4l2_buffer b = buffer(i, planes);
            if ((ret = xioctl(mFd, VIDIOC_QUERYBUF, &b))) return ret;
            if (b.length != 2 || planes[0].length < (size_t)mW * mH * 2) return -EINVAL; /* frame, driver's own data */
            void* a = mmap(nullptr, planes[0].length, PROT_READ, MAP_SHARED, mFd, planes[0].m.mem_offset);
            if (a == MAP_FAILED) return -errno;
            mMaps[i] = {{a, nullptr}, {planes[0].length, planes[1].length}};
            if ((ret = enqueue(i))) return ret;
        }
        if ((ret = step(VIDIOC_STREAMON, &type, "receiver on"))) return ret;
        mReceiver = true;
        if ((ret = control(kCidStream, 1))) return ret;
        mStream = true;
        return 0;
    }

    void close() {
        if (mFd < 0) return;
        int type = kType;
        if (mLens) stopFocus();
        if (mStream) control(kCidStream, 0);
        if (mReceiver) step(VIDIOC_STREAMOFF, &type, "receiver off");
        for (auto& m : mMaps)
            if (m.address[0]) munmap(m.address[0], m.length[0]);
        if (mRequested) {
            v4l2_requestbuffers request = {};
            request.type = kType;
            request.memory = V4L2_MEMORY_MMAP;
            step(VIDIOC_REQBUFS, &request, "buffers freed");
        }
        ::close(mFd);
        mFd = -1;
        mStream = mReceiver = mRequested = false;
        for (auto& m : mMaps) m = {};
    }

    static v4l2_buffer buffer(int index, v4l2_plane* planes) {
        v4l2_buffer b = {};
        b.index = index;
        b.type = kType;
        b.memory = V4L2_MEMORY_MMAP;
        b.length = 3;
        b.m.planes = planes;
        return b;
    }

    int enqueue(int index) {
        v4l2_plane planes[3] = {};
        v4l2_buffer b = buffer(index, planes);
        b.length = 2;
        for (int i = 0; i < 2; i++) planes[i].length = planes[i].bytesused = mMaps[index].length[i];
        return xioctl(mFd, VIDIOC_QBUF, &b);
    }

    int dequeue(int* index, int64_t* time, bool* bad) {
        v4l2_plane planes[3] = {};
        v4l2_buffer b = buffer(0, planes);
        const int ret = xioctl(mFd, VIDIOC_DQBUF, &b);
        if (ret) return ret;
        if (b.index >= kRaw) return -EIO;
        *index = b.index;
        *bad = b.flags & V4L2_BUF_FLAG_ERROR;
        const int64_t t = b.timestamp.tv_sec * 1000000000LL + b.timestamp.tv_usec * 1000LL, n = now();
        *time = t > n - 500000000 && t <= n ? t : n;
        return 0;
    }

    /* ---- exposure and white balance ---- */

    void measure(const uint16_t* raw, const Shot& shot, camera2_dm* dm) {
        const Rect& c = mConfig.mode.crop;
        const auto& aa = shot.ctl.aa;
        /* touch to meter: the region is in the coordinates of the picture */
        Rect spot = {0, 0, 0, 0};
        if (aa.aeMode == AA_AEMODE_SPOT_TOUCH && aa.aeRegions[2] > aa.aeRegions[0] && aa.aeRegions[3] > aa.aeRegions[1])
            spot = {(int)aa.aeRegions[0], (int)aa.aeRegions[1], (int)(aa.aeRegions[2] - aa.aeRegions[0]),
                    (int)(aa.aeRegions[3] - aa.aeRegions[1])};
        uint64_t light = 0, weight = 0, r = 0, g = 0, b = 0, n = 0, clipped = 0, all = 0;
        for (int y = 4; y < c.h; y += 8) {
            const uint16_t* top = raw + (size_t)(c.y + y) * 2 * mW + c.x * 2;
            for (int x = 4; x < c.w; x += 8) {
                const uint16_t *a = top + 2 * x, *d = a + mW;
                const int v[4] = {a[0], a[1], d[0], d[1]};
                const int R = v[mPattern.r] - kBlack, B = v[mPattern.b] - kBlack,
                          G = (v[mPattern.g1] + v[mPattern.g2]) / 2 - kBlack;
                int w = 1;
                if (spot.w) {
                    if (x >= spot.x && x < spot.x + spot.w && y >= spot.y && y < spot.y + spot.h) w = 30;
                } else if (abs(2 * x - c.w) < c.w / 2 && abs(2 * y - c.h) < c.h / 2) {
                    w = 3;
                }
                light += (uint64_t)std::max(G, 0) * w;
                weight += w;
                all++;
                if (std::max({R, G, B}) > 900) clipped++;
                else if (G > 12) r += std::max(R, 0), g += G, b += std::max(B, 0), n++;
            }
        }
        const double mean = std::max((double)light / std::max<uint64_t>(weight, 1), 0.3) / (kWhite - kBlack);

        dm->sensor.exposureTime = mUs * 1000ull;
        dm->sensor.sensitivity = (uint32_t)lround(mGain * 50);
        dm->sensor.frameDuration = 1000000000ull / mConfig.mode.fps;

        if (aa.awbLock != AA_AWB_LOCK_ON && n > all / 20) {
            const double red = std::clamp((double)g / std::max<uint64_t>(r, 1), 1.0, 3.5),
                         blue = std::clamp((double)g / std::max<uint64_t>(b, 1), 1.0, 3.5);
            const double part = mFirst ? 1 : 0.08;
            mRed += (red - mRed) * part;
            mBlue += (blue - mBlue) * part;
            mFirst = false;
        }
        const bool locked = aa.aeLock == AA_AE_LOCK_ON || mScan >= 0; /* no change of brightness while the lens is moved */
        mMean = mean / (mUs * mGain);
        double target = kTarget * exp2(aa.aeExpCompensation / 2.0);
        if (clipped > all / 5) target *= 0.7;
        const double error = target / mean, total = mUs * mGain;
        const bool most = total >= kMaxUs * kMaxGain * 0.97, least = mUs <= kMinUs;
        const bool good = (error > 0.85 && error < 1.18) || (error > 1 && most) || (error < 1 && least);
        mSteady = good ? mSteady + 1 : 0;
        /* longest exposure, highest gain and still less than half as bright as wanted: only noise to measure */
        mDark = most && error > 2;
        if (!locked && !good && ++mSince > kSettle) {
            mSince = 0;
            /* a clipped picture says little about how bright it is: go down fast */
            setExposure(total * std::clamp(clipped > all / 2 ? error * 0.5 : pow(error, 0.9), 0.1, 6.0));
        }
        dm->aa.mode = AA_CONTROL_AUTO;
        dm->aa.aeMode = aa.aeMode;
        dm->aa.awbMode = aa.awbMode;
        dm->aa.afMode = aa.afMode;
        dm->aa.aeState = aa.aeLock == AA_AE_LOCK_ON ? AE_STATE_LOCKED : mSteady ? AE_STATE_CONVERGED : AE_STATE_SEARCHING;
        dm->aa.awbState = aa.awbLock == AA_AWB_LOCK_ON ? AWB_STATE_LOCKED : AWB_STATE_CONVERGED;
        dm->aa.afState = AA_AFSTATE_INACTIVE;
    }

    /* total: us x gain. Short times first, then whole periods of the light, then gain. */
    void setExposure(double total) {
        total = std::clamp(total, (double)kMinUs, kMaxUs * kMaxGain);
        double us = std::min(total, (double)kMaxUs);
        if (us >= kHumUs) us = floor(us / kHumUs) * kHumUs;
        /* the last bit of light only when the gain is used up */
        if (total / us > kMaxGain) us = kMaxUs;
        const int newUs = lround(us);
        const double newGain = std::clamp(total / us, 1.0, kMaxGain);
        if (lround(newGain * 1000) != lround(mGain * 1000)) control(kCidGain, lround(newGain * 1000));
        if (newUs != mUs) control(kCidExposure, newUs);
        mUs = newUs;
        mGain = newGain;
    }

    /* ---- focus ---- */

    void moveLens(int position) {
        if (control(kCidFocus, position)) {
            mLens = false;
            mScan = -1;
            return;
        }
        mPosition = position;
        mMoved = now();
    }

    void startFocus() {
        mLens = !mConfig.camera;
        mScan = -1;
        mWanted = false;
        mReference = 0;
        mOff = 0;
        mMode = 0;
        const bool known = mFocused && now() - mFocused < kKeep;
        if (!known) {
            mFocus = AA_AFSTATE_INACTIVE;
            mPosition = kLensRest;
            mHold = mKeep = false;
        }
        mScanned = now();
        if (mLens) moveLens(mPosition);
        if (known) mMode = mLastMode;
    }

    void stopFocus() {
        mFocused = mScan < 0 && mFocus != AA_AFSTATE_INACTIVE ? now() : 0;
        mLastMode = mMode;
        const int position = mPosition;
        /* without power the lens falls back: do it in two steps, it clicks otherwise */
        control(kCidFocus, position / 2);
        usleep(8000);
        control(kCidFocus, 40);
        usleep(8000);
        mPosition = position;
        mLens = false;
    }

    /* contrast in the middle, or where the user touched; brightness does not matter */
    double sharpness(const uint16_t* raw, const uint32_t* region) const {
        const Rect& c = mConfig.mode.crop;
        Rect a = {c.w / 3, c.h / 3, c.w / 3, c.h / 3};
        const int w = (int)region[2] - (int)region[0], h = (int)region[3] - (int)region[1];
        if (w > 0 && h > 0 && (w < c.w * 9 / 10 || h < c.h * 9 / 10)) {
            a.w = std::clamp(w, c.w / 8, c.w);
            a.h = std::clamp(h, c.h / 8, c.h);
            a.x = std::clamp((int)region[0] + (w - a.w) / 2, 0, c.w - a.w);
            a.y = std::clamp((int)region[1] + (h - a.h) / 2, 0, c.h - a.h);
        }
        uint64_t edges = 0, light = 0, n = 0;
        for (int y = 0; y < a.h; y += 4) {
            const uint16_t* line = raw + ((size_t)(c.y + a.y + y) * 2 + (mPattern.g1 >> 1)) * mW + (c.x + a.x) * 2 + (mPattern.g1 & 1);
            for (int x = 2; x < a.w - 2; x++) {
                const int d = line[2 * x + 4] - line[2 * x - 4];
                edges += d * d;
                light += std::max(line[2 * x] - kBlack, 0);
                n++;
            }
        }
        const double mean = std::max((double)light / std::max<uint64_t>(n, 1), 1.0);
        return edges / (std::max<uint64_t>(n, 1) * mean * mean);
    }

    void scan() {
        mScan = 0;
        mWanted = mKeep = false;
        mScanLight = mMean;
        mJump = 0;
        moveLens(kLensFar);
    }

    /* from: when the first line of this frame began to collect light */
    void focus(const uint16_t* raw, const Shot& shot, int64_t from, camera2_dm* dm) {
        const auto& aa = shot.ctl.aa;
        const bool continuous = aa.afMode == AA_AFMODE_CONTINUOUS_PICTURE || aa.afMode == AA_AFMODE_CONTINUOUS_VIDEO;
        const bool automatic = aa.afMode == AA_AFMODE_AUTO || aa.afMode == AA_AFMODE_MACRO;
        if (aa.afMode != mMode) {
            const bool same = automatic && (mMode == AA_AFMODE_AUTO || mMode == AA_AFMODE_MACRO);
            mMode = aa.afMode;
            if (!same) {
                if (mScan >= 0 && aa.afMode != AA_AFMODE_OFF) moveLens(kLensRest);
                mScan = -1;
                mWanted = mHold = false;
                mFocus = AA_AFSTATE_INACTIVE;
            }
        }
        if (aa.afMode == AA_AFMODE_OFF) {
            /* by hand: 0 (far) to kNearestFocus (near), evenly over the way of the lens (not calibrated) */
            const double part = std::clamp(shot.ctl.lens.focusDistance / kNearestFocus, 0.0f, 1.0f);
            const int position = lround(kLensFar + part * (kLensNear - kLensFar));
            if (position != mPosition) moveLens(position);
            dm->aa.afState = mFocus;
            return;
        }
        const bool still = from > mMoved + kLensMove; /* the lens did not move during this frame */
        if (aa.afTrigger == AA_AF_TRIGGER_START && (continuous || automatic)) {
            mHold = true;
            if (automatic || (mFocus != AA_AFSTATE_PASSIVE_FOCUSED && mFocus != AA_AFSTATE_FOCUSED_LOCKED && mScan < 0)) {
                mScan = -1;
                mWanted = true;
                mAsked = now();
                mFocus = AA_AFSTATE_ACTIVE_SCAN;
            } else if (mScan < 0) {
                mFocus = AA_AFSTATE_FOCUSED_LOCKED;
            } else {
                mFocus = AA_AFSTATE_ACTIVE_SCAN;
            }
        } else if (aa.afTrigger == AA_AF_TRIGGER_CANCEL) {
            if (mScan >= 0) moveLens(kLensRest);
            mScan = -1;
            mWanted = mHold = false;
            mKeep = continuous && mFocus == AA_AFSTATE_FOCUSED_LOCKED; /* after a picture: still sharp, no new scan */
            mFocus = AA_AFSTATE_INACTIVE;
            dm->aa.afState = mFocus;
            return;
        }
        /* the light changed a lot during the search: the exposure is held, so stop, let it settle and search again */
        const double light = mScan >= 0 ? mMean / mScanLight : 1;
        mJump = light > 2 || light < 0.5 ? mJump + 1 : 0;
        if (mJump >= 2 && mRestarts < 2) {
            mRestarts++;
            mJump = mSteady = 0;
            mScan = -1;
            mWanted = true;
            mAsked = now();
        } else if (mScan >= 0) {
            if (still) step(sharpness(raw, aa.afRegions));
        } else if (mWanted) {
            /* the brightness first, but not for ever */
            if (mSteady >= 2 || now() - mAsked > 1000000000) scan();
        } else if (continuous && !mHold && still) {
            const double sharp = sharpness(raw, aa.afRegions);
            if (mFocus == AA_AFSTATE_INACTIVE && mKeep) {
                mFocus = AA_AFSTATE_PASSIVE_FOCUSED;
                mKeep = false;
            } else if (mFocus == AA_AFSTATE_INACTIVE) {
                if (mSteady >= 3 && mDark) {
                    /* the lens stays; tried again when there is light */
                    if (mPosition != kLensRest) moveLens(kLensRest);
                    mFocus = AA_AFSTATE_PASSIVE_UNFOCUSED;
                    mReference = 0;
                    mScanned = now();
                } else if (mSteady >= 3) {
                    mFocus = AA_AFSTATE_PASSIVE_SCAN;
                    scan();
                }
            } else if (!mReference) {
                mReference = sharp;
                mBright = mMean;
            } else {
                /* another scene? */
                const double s = sharp / mReference, b = mMean / mBright;
                mOff = s < 0.55 || s > 1.8 || b < 0.5 || b > 2 ? mOff + 1 : 0;
                if (mOff >= 10 && mSteady >= 3 && !mDark && now() - mScanned > 2000000000) {
                    mFocus = AA_AFSTATE_PASSIVE_SCAN;
                    scan();
                }
            }
        }
        dm->aa.afState = mFocus;
    }

    /* one place of the lens is measured */
    void step(double sharp) {
        mScore[mScan++] = sharp;
        int best = 0;
        double low = mScore[0];
        for (int i = 1; i < mScan; i++) {
            if (mScore[i] > mScore[best]) best = i;
            low = std::min(low, mScore[i]);
        }
        /* well past the top: the rest can only be worse */
        const bool past = best > 0 && mScan - best > 2 && sharp < mScore[best] * 0.6;
        if (mScan < kLensSteps && !past) {
            moveLens(kLensFar + mScan * kLensStep);
            return;
        }
        const bool good = mScore[best] > low * 1.25;
        double position = good ? kLensFar + best * kLensStep : kLensRest;
        if (good && best > 0 && best < mScan - 1) {
            const double a = mScore[best - 1], b = mScore[best], c = mScore[best + 1], d = a - 2 * b + c;
            if (d < 0) position += std::clamp((a - c) / (2 * d), -0.5, 0.5) * kLensStep;
        }
        mScan = -1;
        mRestarts = 0;
        mReference = 0;
        mOff = 0;
        mScanned = now();
        moveLens(lround(position));
        if (mHold) mFocus = good ? AA_AFSTATE_FOCUSED_LOCKED : AA_AFSTATE_NOT_FOCUSED_LOCKED;
        else mFocus = good ? AA_AFSTATE_PASSIVE_FOCUSED : AA_AFSTATE_PASSIVE_UNFOCUSED;
        ALOGI("raw camera: focus %s at %d, contrast %.1f", good ? "found" : "not found", mPosition, mScore[best] / std::max(low, 1e-9));
    }

    /* ---- picture ---- */

    /* black level, white balance and tone curve of one colour */
    static void curve(uint8_t* table, double gain) {
        static const std::vector<uint8_t> tone = [] {
            std::vector<uint8_t> t(4097);
            for (int i = 0; i <= 4096; i++) {
                const double v = i / 4096.0;
                /* sRGB, with somewhat darker shadows */
                const double s = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1 / 2.4) - 0.055;
                t[i] = (uint8_t)lround(255 * std::clamp(s * 0.75 + s * s * (3 - 2 * s) * 0.25, 0.0, 1.0));
            }
            return t;
        }();
        for (int i = 0; i < 1024; i++)
            table[i] = tone[(int)std::clamp((i - kBlack) * gain * 4096 / (kWhite - kBlack), 0.0, 4096.0)];
    }

    void develop(const uint16_t* raw, const Shot& shot, Picture* out) {
        const Rect& c = mConfig.mode.crop;
        Rect z = shot.zoom;
        z.w = std::clamp(z.w, 16, c.w) & ~1;
        z.h = std::clamp(z.h, 16, c.h) & ~1;
        z.x = std::clamp(z.x, 0, c.w - z.w) & ~1;
        z.y = std::clamp(z.y, 0, c.h - z.h) & ~1;
        const int outStride = stride(shot.outW);
        out->data.resize(outStride * shot.outH * 3 / 2);
        if (shot.idle) return; /* nobody looks at this one */
        curve(mTable[0], mRed);
        curve(mTable[1], 1);
        curve(mTable[2], mBlue);
        /* previews of the large sensor mode: a pixel from two cells of a 2x2 group, half the rows are never read */
        int w = z.w / 2 & ~1, h = z.h / 2 & ~1;
        const bool half = w >= 640 && (shot.fine ? shot.outW <= w && shot.outH <= h
                                                 : shot.outW * 3 <= w * 4 && shot.outH * 3 <= h * 4);
        if (!half) w = z.w, h = z.h;
        const bool direct = w == shot.outW && h == shot.outH;
        const int s = stride(w), step = half ? 2 : 1;
        if (!direct) mWhole.resize(s * h * 3 / 2);
        uint8_t* y = direct ? out->data.data() : mWhole.data();
        const Image whole = {y, y + s * h, w, h, s};
        const uint16_t* from = raw + (size_t)(c.y + z.y) * 2 * mW + (c.x + z.x) * 2;
        mStrips.run(h, [&](int first, int last) {
            for (int j = first; j < last; j += 2) {
                const uint16_t* line = from + (size_t)j * 2 * step * mW;
                if (half) halfRows(line, whole.y + j * s, whole.vu + j / 2 * s, w, s);
                else rows(line, whole.y + j * s, whole.vu + j / 2 * s, w, s);
            }
        });
        if (!direct) {
            uint8_t* o = out->data.data();
            scaleNv21(whole, {o, o + outStride * shot.outH, shot.outW, shot.outH, outStride},
                      [this](int n, const auto& job) { mStrips.run(n, job); });
        }
    }

#ifdef __ARM_NEON
    /* eight values through a table; packed, as the A53 loads only one value per cycle */
    static uint8x8_t look(const uint8_t* t, uint16x8_t at) {
        const uint64_t a = vgetq_lane_u64(vreinterpretq_u64_u16(at), 0), b = vgetq_lane_u64(vreinterpretq_u64_u16(at), 1);
        const auto four = [t](uint64_t v) {
            return (uint64_t)t[v & 0xffff] | (uint64_t)t[v >> 16 & 0xffff] << 8 | (uint64_t)t[v >> 32 & 0xffff] << 16 |
                   (uint64_t)t[v >> 48] << 24;
        };
        return vcreate_u8(four(a) | four(b) << 32);
    }

    /* two rows of eight pixels from their table positions: the same bytes as the plain code */
    void eight(const uint16x8_t (&at)[2][3], uint8_t* y, uint8_t* vu, int s) const {
        uint16x4_t sum[3];
        uint8x8_t c[2][3];
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < 3; i++) c[k][i] = look(mTable[i], at[k][i]);
            uint16x8_t l = vmull_u8(c[k][0], vdup_n_u8(77));
            l = vmlal_u8(l, c[k][1], vdup_n_u8(150));
            l = vmlal_u8(l, c[k][2], vdup_n_u8(29));
            vst1_u8(y + k * s, vrshrn_n_u16(l, 8));
        }
        for (int i = 0; i < 3; i++) sum[i] = vpadal_u8(vpaddl_u8(c[0][i]), c[1][i]);
        const int16x4_t r = vreinterpret_s16_u16(sum[0]), g = vreinterpret_s16_u16(sum[1]), b = vreinterpret_s16_u16(sum[2]);
        const int32x4_t gg = vmull_n_s16(g, 150);
        const int32x4_t v = vsubq_s32(vmlsl_n_s16(vmull_n_s16(r, 179), b, 29), gg);
        const int32x4_t u = vsubq_s32(vmlsl_n_s16(vmull_n_s16(b, 227), r, 77), gg);
        const int16x4_t vv = vadd_s16(vmovn_s32(vshrq_n_s32(vmulq_n_s32(v, 246), 18)), vdup_n_s16(128));
        const int16x4_t uu = vadd_s16(vmovn_s32(vshrq_n_s32(vmulq_n_s32(u, 195), 18)), vdup_n_s16(128));
        const int16x4x2_t both = vzip_s16(vv, uu);
        vst1_u8(vu, vqmovun_s16(vcombine_s16(both.val[0], both.val[1])));
    }
#endif

    /* two rows of pixels from four rows of the sensor */
    void rows(const uint16_t* raw, uint8_t* y, uint8_t* vu, int w, int s) const {
        const uint8_t *tr = mTable[0], *tg = mTable[1], *tb = mTable[2];
        const uint16_t* line[4] = {raw, raw + mW, raw + 2 * mW, raw + 3 * mW};
        const Pattern p = mPattern;
        const int dr = p.r & 1, dg1 = p.g1 & 1, dg2 = p.g2 & 1, db = p.b & 1;
        int x = 0;
#ifdef __ARM_NEON
        const uint16x8_t mask = vdupq_n_u16(1023);
        for (; x + 8 <= w; x += 8) {
            uint16x8_t at[2][3];
            for (int k = 0; k < 2; k++) {
                for (int j = 0; j < 2; j++) __builtin_prefetch(line[2 * k + j] + 2 * x + 192);
                const uint16x8x2_t c[2] = {vld2q_u16(line[2 * k] + 2 * x), vld2q_u16(line[2 * k + 1] + 2 * x)};
                const auto cell = [&](int i) { return vandq_u16(c[i >> 1].val[i & 1], mask); };
                at[k][0] = cell(p.r);
                at[k][1] = vhaddq_u16(cell(p.g1), cell(p.g2));
                at[k][2] = cell(p.b);
            }
            eight(at, y + x, vu + x, s);
        }
#endif
        for (; x < w; x += 2) {
            int R = 0, G = 0, B = 0;
            for (int k = 0; k < 2; k++) {
                const uint16_t *lr = line[2 * k + (p.r >> 1)] + 2 * x, *lb = line[2 * k + (p.b >> 1)] + 2 * x,
                               *g1 = line[2 * k + (p.g1 >> 1)] + 2 * x, *g2 = line[2 * k + (p.g2 >> 1)] + 2 * x;
                for (int i = 0; i < 2; i++) {
                    const int r = tr[lr[2 * i + dr] & 1023], b = tb[lb[2 * i + db] & 1023],
                              g = tg[((g1[2 * i + dg1] & 1023) + (g2[2 * i + dg2] & 1023)) >> 1];
                    y[k * s + x + i] = (77 * r + 150 * g + 29 * b + 128) >> 8;
                    R += r;
                    G += g;
                    B += b;
                }
            }
            /* BT.601 full range from sums of four; colours x 1.35, as there is no colour matrix */
            const int l = 77 * R + 150 * G + 29 * B;               /* x 1024 */
            const int v = 128 + ((((R << 8) - l) * 246) >> 18);    /* 0.713 x 1.35 */
            const int u = 128 + ((((B << 8) - l) * 195) >> 18);    /* 0.564 x 1.35 */
            vu[x] = std::clamp(v, 0, 255);
            vu[x + 1] = std::clamp(u, 0, 255);
        }
    }

    /* two rows of pixels from eight rows of the sensor: the mean of the first and the fourth cell of each 2x2 group */
    void halfRows(const uint16_t* raw, uint8_t* y, uint8_t* vu, int w, int s) const {
        const uint8_t *tr = mTable[0], *tg = mTable[1], *tb = mTable[2];
        const Pattern p = mPattern;
        const int r0 = (p.r >> 1) * mW + (p.r & 1), b0 = (p.b >> 1) * mW + (p.b & 1), g0 = (p.g1 >> 1) * mW + (p.g1 & 1),
                  g1 = (p.g2 >> 1) * mW + (p.g2 & 1), next = 2 * mW + 2;
        const auto two = [next](const uint16_t* a) { return ((a[0] & 1023) + (a[next] & 1023)); };
        int x = 0;
#ifdef __ARM_NEON
        const uint16x8_t mask = vdupq_n_u16(1023);
        for (; x + 8 <= w; x += 8) {
            uint16x8_t at[2][3];
            for (int k = 0; k < 2; k++) {
                const uint16_t* cells = raw + 4 * k * mW + 4 * x;
                uint16x8x4_t c[4];
                for (int j = 0; j < 4; j++) {
                    c[j] = vld4q_u16(cells + j * mW);
                    __builtin_prefetch(cells + j * mW + 192);
                }
                /* a cell of the first 2x2 group and the same colour of the one below and right of it */
                const auto pair = [&](int i) {
                    return vaddq_u16(vandq_u16(c[i >> 1].val[i & 1], mask), vandq_u16(c[(i >> 1) + 2].val[(i & 1) + 2], mask));
                };
                at[k][0] = vshrq_n_u16(pair(p.r), 1);
                at[k][1] = vshrq_n_u16(vaddq_u16(pair(p.g1), pair(p.g2)), 2);
                at[k][2] = vshrq_n_u16(pair(p.b), 1);
            }
            eight(at, y + x, vu + x, s);
        }
#endif
        for (; x < w; x += 2) {
            int R = 0, G = 0, B = 0;
            for (int k = 0; k < 2; k++) {
                const uint16_t* cell = raw + 4 * k * mW + 4 * x;
                for (int i = 0; i < 2; i++, cell += 4) {
                    const int r = tr[two(cell + r0) >> 1], b = tb[two(cell + b0) >> 1],
                              g = tg[(two(cell + g0) + two(cell + g1)) >> 2];
                    y[k * s + x + i] = (77 * r + 150 * g + 29 * b + 128) >> 8;
                    R += r;
                    G += g;
                    B += b;
                }
            }
            const int l = 77 * R + 150 * G + 29 * B; /* as in rows() */
            vu[x] = std::clamp(128 + ((((R << 8) - l) * 246) >> 18), 0, 255);
            vu[x + 1] = std::clamp(128 + ((((B << 8) - l) * 195) >> 18), 0, 255);
        }
    }

    std::mutex mLock;
    SourceConfig mConfig = {};
    Pattern mPattern = {};
    int mW = 0, mH = 0;
    int mFd = -1;
    bool mRequested = false, mReceiver = false, mStream = false;
    Map mMaps[kRaw] = {};
    Picture mPictures[kPictures];
    std::vector<uint8_t> mWhole;
    std::deque<Shot> mShots;
    Strips mStrips;
    uint8_t mTable[3][1024] = {};
    int mUs = 10000, mSince = 0, mSteady = 0, mBad = 0;
    double mGain = 2, mRed = 1.8, mBlue = 1.6;
    int64_t mWork = 0;
    int mWorked = 0;
    bool mFirst = true;
    /* focus */
    double mScanLight = 1; /* brightness of the scene when the search began */
    int mJump = 0, mRestarts = 0;
    bool mDark = false;
    bool mLens = false, mWanted = false, mHold = false, mKeep = false; /* there is a lens; waiting to start; the app holds the result */
    int mPosition = kLensRest, mScan = -1, mOff = 0, mMode = 0, mLastMode = 0, mUsNow = 10000;
    int64_t mMoved = 0, mScanned = 0, mAsked = 0, mFocused = 0;
    double mScore[kLensSteps] = {}, mReference = 0, mBright = 0, mMean = 0;
    aa_afstate mFocus = AA_AFSTATE_INACTIVE;
};

}  // namespace

bool useRaw() {
    char v[PROPERTY_VALUE_MAX] = {};
    property_get("debug.j3cam.source", v, "raw");
    return strcmp(v, "lib") != 0;
}

/* in pixels of the picture: half the sensor mode */
SensorMode rawMode(int camera, bool full) {
    if (camera) return full ? SensorMode{1288, 966, {4, 2, 1280, 960}, 30} : SensorMode{640, 480, {0, 0, 640, 480}, 30};
    return full ? SensorMode{2072, 1553, {12, 8, 2048, 1536}, 30} : SensorMode{1036, 776, {6, 4, 1024, 768}, 30};
}

bool rawAvailable() {
    return access(kNode[0], F_OK) == 0 && access(kNode[1], F_OK) == 0;
}

FrameSource* createRawSource() {
    return new RawSource();
}
