/* Galaxy J3 2017 camera HAL: moving test picture instead of the sensor (setprop debug.j3cam.test 1) */
#include <errno.h>
#include <string.h>
#include <time.h>

#include <deque>
#include <mutex>
#include <vector>

#include "source.h"

namespace {

constexpr int kBuffers = 6;
constexpr int64_t kFrameNs = 33333333;

int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

class TestPattern : public FrameSource {
  public:
    int start(const SourceConfig& config) override {
        std::lock_guard<std::mutex> l(mLock);
        mConfig = config;
        mStride = (config.maxW + 15) & ~15;
        for (auto& b : mBuffers) {
            b.data.assign(mStride * config.maxH * 3 / 2, 128);
            b.busy = false;
        }
        mQueue.clear();
        mNext = now() + 3 * kFrameNs;
        mCount = 0;
        return 0;
    }

    void stop() override {
        std::lock_guard<std::mutex> l(mLock);
        mQueue.clear();
        for (auto& b : mBuffers) {
            b.data.clear();
            b.data.shrink_to_fit();
            b.busy = false;
        }
    }

    int freeSlots() override {
        std::lock_guard<std::mutex> l(mLock);
        int n = 0;
        for (auto& b : mBuffers) n += !b.busy;
        return n;
    }

    int queue(const Shot& shot) override {
        std::lock_guard<std::mutex> l(mLock);
        if (shot.outW > mConfig.maxW || shot.outH > mConfig.maxH || mBuffers[0].data.empty()) return -EINVAL;
        for (int i = 0; i < kBuffers; i++) {
            if (mBuffers[i].busy) continue;
            mBuffers[i].busy = true;
            mBuffers[i].seq = shot.seq;
            mBuffers[i].w = shot.outW;
            mBuffers[i].h = shot.outH;
            memset(&mBuffers[i].dm, 0, sizeof(mBuffers[i].dm));
            fillDm(shot.ctl, &mBuffers[i].dm);
            mQueue.push_back(i);
            return 0;
        }
        return -EBUSY;
    }

    int wait(Frame* f, int timeout_ms) override {
        std::unique_lock<std::mutex> l(mLock);
        if (mQueue.empty()) return -EAGAIN;
        int64_t t = now(), left = mNext - t;
        if (left > timeout_ms * 1000000LL) left = timeout_ms * 1000000LL;
        if (left > 0) {
            l.unlock();
            timespec ts = {left / 1000000000, left % 1000000000};
            nanosleep(&ts, nullptr);
            l.lock();
            if (mQueue.empty() || now() < mNext) return -EAGAIN;
        }
        int i = mQueue.front();
        mQueue.pop_front();
        Buffer& b = mBuffers[i];
        t = now();
        mNext = mNext + kFrameNs < t ? t : mNext + kFrameNs;
        draw(b, mCount++);
        *f = {};
        f->index = i;
        f->seq = b.seq;
        f->ok = true;
        f->w = b.w;
        f->h = b.h;
        f->stride = (b.w + 15) & ~15;
        f->y = b.data.data();
        f->vu = b.data.data() + f->stride * b.h;
        f->timestamp = t;
        f->dm = &b.dm;
        return 0;
    }

    void release(int index) override {
        std::lock_guard<std::mutex> l(mLock);
        if (index >= 0 && index < kBuffers) mBuffers[index].busy = false;
    }

  private:
    struct Buffer {
        std::vector<uint8_t> data;
        bool busy = false;
        uint32_t seq = 0;
        int w = 0, h = 0;
        camera2_dm dm;
    };

    static void fillDm(const camera2_ctl& c, camera2_dm* d) {
        d->aa.mode = c.aa.mode;
        d->aa.aeMode = c.aa.aeMode;
        d->aa.awbMode = c.aa.awbMode;
        d->aa.afMode = c.aa.afMode;
        d->aa.aeState = c.aa.aeLock == AA_AE_LOCK_ON ? AE_STATE_LOCKED : AE_STATE_CONVERGED;
        d->aa.awbState = c.aa.awbLock == AA_AWB_LOCK_ON ? AWB_STATE_LOCKED : AWB_STATE_CONVERGED;
        d->aa.afState = c.aa.afMode == AA_AFMODE_AUTO || c.aa.afMode == AA_AFMODE_MACRO ? AA_AFSTATE_FOCUSED_LOCKED
                                                                                       : AA_AFSTATE_PASSIVE_FOCUSED;
        if (c.aa.afMode == AA_AFMODE_OFF) d->aa.afState = AA_AFSTATE_INACTIVE;
        d->sensor.exposureTime = 20000000;
        d->sensor.sensitivity = 100;
        d->sensor.frameDuration = kFrameNs;
    }

    /* eight colour bars, a grey ramp in the lower quarter and a white square that moves with the frame number */
    void draw(Buffer& b, uint32_t n) {
        static const uint8_t bars[8][3] = {{255, 128, 128}, {226, 1, 149},  {179, 171, 1},  {150, 44, 21},
                                           {105, 212, 235}, {76, 85, 255},  {29, 255, 107}, {0, 128, 128}};
        const int w = b.w, h = b.h, stride = (w + 15) & ~15, ramp = h * 3 / 4 & ~1;
        uint8_t* y = b.data.data();
        uint8_t* vu = y + stride * h;
        for (int x = 0; x < w; x++) {
            y[x] = bars[x * 8 / w][0];
            y[ramp * stride + x] = x * 255 / (w - 1);
        }
        for (int x = 0; x + 1 < w; x += 2) {
            vu[x] = bars[x * 8 / w][2];
            vu[x + 1] = bars[x * 8 / w][1];
        }
        for (int j = 1; j < h; j++)
            if (j != ramp) memcpy(y + j * stride, y + (j < ramp ? 0 : ramp * stride), w);
        for (int j = 1; j < h / 2; j++) {
            if (j < ramp / 2) memcpy(vu + j * stride, vu, w);
            else memset(vu + j * stride, 128, w);
        }
        const int s = (h / 8) & ~1, px = (n * (w / 64) % (w - s)) & ~1, py = (h / 4) & ~1;
        for (int j = 0; j < s; j++) memset(y + (py + j) * stride + px, 255, s);
        for (int j = 0; j < s / 2; j++) memset(vu + (py / 2 + j) * stride + px, 128, s);
    }

    std::mutex mLock;
    SourceConfig mConfig = {};
    Buffer mBuffers[kBuffers];
    std::deque<int> mQueue;
    int mStride = 0;
    int64_t mNext = 0;
    uint32_t mCount = 0;
};

}  // namespace

FrameSource* createTestPattern() {
    return new TestPattern();
}
