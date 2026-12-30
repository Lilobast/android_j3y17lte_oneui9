/* Galaxy J3 2017 camera HAL: small NV21 helpers (full range BT.601, as the scaler writes and JPEG wants) */
#pragma once

#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <stdint.h>
#include <string.h>

#include <algorithm>
#include <functional>
#include <vector>

struct Image {
    uint8_t* y;
    uint8_t* vu;
    int w, h, stride;
};

/* the largest centred part with the shape of w x h */
inline Image centerCrop(const Image& s, int w, int h) {
    int cw = s.w, ch = s.h;
    if ((int64_t)s.w * h > (int64_t)s.h * w) cw = (int64_t)s.h * w / h & ~1;
    else ch = (int64_t)s.w * h / w & ~1;
    const int x = (s.w - cw) / 2 & ~1, y = (s.h - ch) / 2 & ~1;
    return {s.y + y * s.stride + x, s.vu + y / 2 * s.stride + x, cw, ch, s.stride};
}

inline void splitVu(const uint8_t* vu, uint8_t* v, uint8_t* u, int n) {
    int i = 0;
#ifdef __ARM_NEON
    for (; i + 16 <= n; i += 16) {
        uint8x16x2_t p = vld2q_u8(vu + 2 * i);
        vst1q_u8(v + i, p.val[0]);
        vst1q_u8(u + i, p.val[1]);
    }
#endif
    for (; i < n; i++) {
        v[i] = vu[2 * i];
        u[i] = vu[2 * i + 1];
    }
}

/*
 * bilinear, one or two bytes per sample. Each source row is stretched once and kept, then rows are mixed; the NEON and
 * the plain code give the same bytes. rows from..to of the result, so that several CPUs can share a picture.
 */
class Scaler {
  public:
    Scaler(int c, const uint8_t* s, int sw, int sh, int sstride, uint8_t* d, int dw, int dh, int dstride)
        : mC(c), mS(s), mSw(sw), mSh(sh), mSstride(sstride), mD(d), mDw(dw), mDh(dh), mDstride(dstride), mN(dw * c) {
        if (sw == dw && sh == dh) return;
        const int64_t fx = ((int64_t)sw << 16) / dw;
        mLo.resize(mN);
        mHi.resize(mN);
        mPart.resize(mN);
        const int step = sw > 1 ? c : 0;
        for (int x = 0; x < dw; x++) {
            const int64_t p = std::clamp(x * fx + fx / 2 - 32768, (int64_t)0, (int64_t)(sw - 1) << 16);
            int at = std::min((int)(p >> 16), std::max(sw - 2, 0)), part = std::min((int)((p - ((int64_t)at << 16)) >> 8), 256);
            int lo = at * c;
            if (part == 256) lo += step, part = 0; /* so that a part fits in a byte */
            for (int k = 0; k < c; k++) {
                mLo[x * c + k] = lo + k;
                mHi[x * c + k] = part ? lo + step + k : lo + k;
                mPart[x * c + k] = part;
            }
        }
#ifdef __ARM_NEON
        /* groups of 8 samples: where to read 32 bytes and which of them; -1: too far apart */
        mBase.resize(mN / 8);
        mIndex.resize(mN / 8 * 16);
        for (int g = 0; g < mN / 8; g++) {
            const int first = *std::min_element(&mLo[g * 8], &mLo[g * 8] + 8), last = *std::max_element(&mHi[g * 8], &mHi[g * 8] + 8);
            const int base = std::min(first, sw * c - 32);
            mBase[g] = base >= 0 && last - base < 32 ? base : -1;
            for (int k = 0; k < 8; k++) {
                mIndex[g * 16 + k] = mLo[g * 8 + k] - base;
                mIndex[g * 16 + 8 + k] = mHi[g * 8 + k] - base;
            }
        }
#endif
    }

    void run(int from, int to) const {
        if (mLo.empty()) {
            for (int j = from; j < to; j++) memcpy(mD + j * mDstride, mS + j * mSstride, mN);
            return;
        }
        const int64_t fy = ((int64_t)mSh << 16) / mDh;
        std::vector<uint16_t> keep[2] = {std::vector<uint16_t>(mN), std::vector<uint16_t>(mN)};
        int have[2] = {-1, -1};
        for (int j = from; j < to; j++) {
            const int64_t p = std::clamp(j * fy + fy / 2 - 32768, (int64_t)0, (int64_t)(mSh - 1) << 16);
            const int row = std::min((int)(p >> 16), std::max(mSh - 2, 0)), b = std::min((int)((p - ((int64_t)row << 16)) >> 8), 256);
            const int next = mSh > 1 ? row + 1 : row;
            for (int r : {row, next})
                if (have[r & 1] != r) stretch(mS + (size_t)r * mSstride, keep[r & 1].data()), have[r & 1] = r;
            mix(keep[row & 1].data(), keep[next & 1].data(), b, mD + (size_t)j * mDstride);
        }
    }

  private:
    void stretch(const uint8_t* s, uint16_t* o) const {
        int i = 0;
#ifdef __ARM_NEON
        for (; i + 8 <= mN; i += 8) {
            const int base = mBase[i / 8];
            if (base < 0) {
                for (int k = i; k < i + 8; k++) o[k] = s[mLo[k]] * (256 - mPart[k]) + s[mHi[k]] * mPart[k];
                continue;
            }
            const uint8x16_t v = vqtbl2q_u8(vld1q_u8_x2(s + base), vld1q_u8(&mIndex[i * 2]));
            const uint8x8_t a = vld1_u8(&mPart[i]);
            uint16x8_t t = vshll_n_u8(vget_low_u8(v), 8);
            t = vmlal_u8(t, vget_high_u8(v), a);
            vst1q_u16(o + i, vmlsl_u8(t, vget_low_u8(v), a));
        }
#endif
        for (; i < mN; i++) o[i] = s[mLo[i]] * (256 - mPart[i]) + s[mHi[i]] * mPart[i];
    }

    void mix(const uint16_t* r0, const uint16_t* r1, int b, uint8_t* o) const {
        int i = 0;
#ifdef __ARM_NEON
        for (; i + 16 <= mN; i += 16) {
            uint8x8_t half[2];
            for (int k = 0; k < 2; k++) {
                const uint16x8_t p = vld1q_u16(r0 + i + 8 * k), q = vld1q_u16(r1 + i + 8 * k);
                const uint32x4_t l = vmlal_n_u16(vmull_n_u16(vget_low_u16(p), 256 - b), vget_low_u16(q), b),
                                 h = vmlal_n_u16(vmull_n_u16(vget_high_u16(p), 256 - b), vget_high_u16(q), b);
                half[k] = vmovn_u16(vcombine_u16(vrshrn_n_u32(l, 16), vrshrn_n_u32(h, 16)));
            }
            vst1q_u8(o + i, vcombine_u8(half[0], half[1]));
        }
#endif
        for (; i < mN; i++) o[i] = ((uint32_t)r0[i] * (256 - b) + (uint32_t)r1[i] * b + 32768) >> 16;
    }

    const int mC;
    const uint8_t* mS;
    const int mSw, mSh, mSstride;
    uint8_t* mD;
    const int mDw, mDh, mDstride, mN;
    std::vector<int> mLo, mHi;
    std::vector<uint8_t> mPart;
#ifdef __ARM_NEON
    std::vector<int> mBase;
    std::vector<uint8_t> mIndex;
#endif
};

/* runs job(from, to) for rows 0..n, on one or more CPUs; every part starts at an even row */
using Parallel = std::function<void(int, const std::function<void(int, int)>&)>;

inline void oneCpu(int n, const std::function<void(int, int)>& job) {
    job(0, n);
}

template <int C>
inline void scalePlane(const uint8_t* s, int sw, int sh, int sstride, uint8_t* d, int dw, int dh, int dstride,
                       const Parallel& run = oneCpu) {
    const Scaler p(C, s, sw, sh, sstride, d, dw, dh, dstride);
    run(dh, [&](int from, int to) { p.run(from, to); });
}

inline void scaleNv21(const Image& s, const Image& d, const Parallel& run = oneCpu) {
    scalePlane<1>(s.y, s.w, s.h, s.stride, d.y, d.w, d.h, d.stride, run);
    scalePlane<2>(s.vu, s.w / 2, s.h / 2, s.stride, d.vu, d.w / 2, d.h / 2, d.stride, run);
}

inline void nv21ToRgba(const Image& s, uint8_t* out, int stride /* bytes */, int from = 0, int to = 1 << 30) {
    for (int j = from; j < std::min(to, s.h); j++) {
        const uint8_t* y = s.y + j * s.stride;
        const uint8_t* vu = s.vu + j / 2 * s.stride;
        uint8_t* o = out + j * stride;
        int x = 0;
#ifdef __ARM_NEON
        for (; x + 16 <= s.w; x += 16) {
            const uint8x16_t yy = vld1q_u8(y + x);
            const uint8x8x2_t c = vld2_u8(vu + x);
            const int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(c.val[0], vdup_n_u8(128)));
            const int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(c.val[1], vdup_n_u8(128)));
            /* 1.402, 0.344, 0.714, 1.772 in 1/64 */
            const int16x8_t r = vrshrq_n_s16(vmulq_n_s16(v, 90), 6);
            const int16x8_t g = vrshrq_n_s16(vmlaq_n_s16(vmulq_n_s16(u, 22), v, 46), 6);
            const int16x8_t b = vrshrq_n_s16(vmulq_n_s16(u, 113), 6);
            const int16x8x2_t rr = vzipq_s16(r, r), gg = vzipq_s16(g, g), bb = vzipq_s16(b, b);
            const int16x8_t lo = vreinterpretq_s16_u16(vmovl_u8(vget_low_u8(yy)));
            const int16x8_t hi = vreinterpretq_s16_u16(vmovl_u8(vget_high_u8(yy)));
            uint8x16x4_t p;
            p.val[0] = vcombine_u8(vqmovun_s16(vaddq_s16(lo, rr.val[0])), vqmovun_s16(vaddq_s16(hi, rr.val[1])));
            p.val[1] = vcombine_u8(vqmovun_s16(vsubq_s16(lo, gg.val[0])), vqmovun_s16(vsubq_s16(hi, gg.val[1])));
            p.val[2] = vcombine_u8(vqmovun_s16(vaddq_s16(lo, bb.val[0])), vqmovun_s16(vaddq_s16(hi, bb.val[1])));
            p.val[3] = vdupq_n_u8(255);
            vst4q_u8(o + 4 * x, p);
        }
#endif
        for (; x < s.w; x++) {
            const int v = vu[x & ~1] - 128, u = vu[(x & ~1) + 1] - 128, l = y[x];
            o[4 * x] = std::clamp(l + (90 * v + 32) / 64, 0, 255);
            o[4 * x + 1] = std::clamp(l - (22 * u + 46 * v + 32) / 64, 0, 255);
            o[4 * x + 2] = std::clamp(l + (113 * u + 32) / 64, 0, 255);
            o[4 * x + 3] = 255;
        }
    }
}
