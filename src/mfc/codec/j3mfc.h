// Video chip (MFC) of the Galaxy J3 2017 behind the function call of Android's software H.264 codec.
//
// C2SoftAvcEnc/C2SoftAvcDec talk to libavc through one function. The two functions here take its place: they pass every call
// on to libavc and hand the pictures to the chip (driver s5p-mfc, V4L2) when it is there. Without the chip (switched off, busy,
// size not supported) nothing changes and libavc does the work.
#pragma once

#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <vector>

#include <arm_neon.h>
#include <cutils/properties.h>
#include <log/log.h>

namespace j3mfc {

constexpr int OUT = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, CAP = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

inline int xioctl(int fd, unsigned long r, void* a) {
    int e;
    do e = ioctl(fd, r, a);
    while (e < 0 && errno == EINTR);
    return e;
}

inline int64_t nowUs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}

struct Buf {
    uint8_t* p[2] = {};
    size_t len[2] = {};
};

struct Queue {
    int type = 0, planes = 1;
    std::vector<Buf> b;
    std::vector<uint32_t> free_;
};

class Device {
  public:
    ~Device() { close(); }

    bool open(const char* node, const char* card) {
        fd = ::open(node, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            ALOGI("j3mfc: %s: %s, software codec", node, strerror(errno));
            return false;
        }
        v4l2_capability cap = {};
        if (xioctl(fd, VIDIOC_QUERYCAP, &cap) || strcmp(reinterpret_cast<char*>(cap.card), card)) {
            ALOGE("j3mfc: %s is not %s", node, card);
            close();
            return false;
        }
        return true;
    }

    void close() {
        for (Queue* q : {&out, &cap}) {
            for (auto& b : q->b)
                for (int i = 0; i < 2; i++)
                    if (b.p[i]) munmap(b.p[i], b.len[i]);
            q->b.clear();
            q->free_.clear();
        }
        if (fd >= 0) ::close(fd);
        fd = -1;
    }

    bool ctl(uint32_t id, int v) {
        v4l2_control c = {};
        c.id = id;
        c.value = v;
        if (!xioctl(fd, VIDIOC_S_CTRL, &c)) return true;
        ALOGW("j3mfc: control %x=%d: %s", id, v, strerror(errno));
        return false;
    }

    bool request(Queue& q, int type, int planes, uint32_t count) {
        q.type = type;
        q.planes = planes;
        v4l2_requestbuffers r = {};
        r.count = count;
        r.type = type;
        r.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd, VIDIOC_REQBUFS, &r)) return fail("REQBUFS");
        q.b.resize(r.count);
        for (uint32_t i = 0; i < r.count; i++) {
            v4l2_plane pl[2] = {};
            v4l2_buffer b = {};
            b.type = type;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            b.m.planes = pl;
            b.length = planes;
            if (xioctl(fd, VIDIOC_QUERYBUF, &b)) return fail("QUERYBUF");
            for (int p = 0; p < planes; p++) {
                void* a = mmap(nullptr, pl[p].length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl[p].m.mem_offset);
                if (a == MAP_FAILED) return fail("mmap");
                q.b[i].p[p] = static_cast<uint8_t*>(a);
                q.b[i].len[p] = pl[p].length;
            }
            q.free_.push_back(i);
        }
        return true;
    }

    // used0/used1: bytes in the planes; id comes back with the picture
    bool queue(Queue& q, uint32_t index, size_t used0, size_t used1, uint32_t id) {
        v4l2_plane pl[2] = {};
        pl[0].bytesused = used0;
        pl[1].bytesused = used1;
        v4l2_buffer b = {};
        b.type = q.type;
        b.memory = V4L2_MEMORY_MMAP;
        b.index = index;
        b.timestamp.tv_sec = id;
        b.m.planes = pl;
        b.length = q.planes;
        return xioctl(fd, VIDIOC_QBUF, &b) ? fail("QBUF") : true;
    }

    // 1: got one, 0: nothing ready, -1: error
    int dequeue(Queue& q, v4l2_buffer* b, v4l2_plane* pl) {
        memset(b, 0, sizeof(*b));
        memset(pl, 0, sizeof(*pl) * 2);
        b->type = q.type;
        b->memory = V4L2_MEMORY_MMAP;
        b->m.planes = pl;
        b->length = q.planes;
        if (!xioctl(fd, VIDIOC_DQBUF, b)) return 1;
        // EPIPE: the last picture is out
        if (errno == EAGAIN || errno == EPIPE) return 0;
        fail("DQBUF");
        return -1;
    }

    bool stream(int type, bool on) {
        return xioctl(fd, on ? VIDIOC_STREAMON : VIDIOC_STREAMOFF, &type) ? fail(on ? "STREAMON" : "STREAMOFF") : true;
    }

    void wait(int ms) {
        pollfd p = {fd, POLLIN | POLLOUT, 0};
        // the driver reports POLLERR at once while a queue is empty: don't spin
        if (poll(&p, 1, ms) > 0 && !(p.revents & POLLIN)) usleep(500);
    }

    bool fail(const char* what) {
        ALOGE("j3mfc: %s: %s", what, strerror(errno));
        return false;
    }

    int fd = -1;
    Queue out, cap;
};

// Reading the chip's (uncached) memory: 64 bytes per access, non-temporal pairs.
inline void copyFromChip(uint8_t* d, const uint8_t* s, size_t n) {
    for (; n >= 64; n -= 64, d += 64, s += 64)
        asm volatile("ldnp q0, q1, [%1]\n ldnp q2, q3, [%1, #32]\n stp q0, q1, [%0]\n stp q2, q3, [%0, #32]\n" ::"r"(d), "r"(s)
                     : "v0", "v1", "v2", "v3", "memory");
    if (n) memcpy(d, s, n);
}

inline void splitFromChip(uint8_t* u, uint8_t* v, const uint8_t* s, size_t n) {  // n chroma samples, s = CbCrCbCr
    for (; n >= 32; n -= 32, u += 32, v += 32, s += 64)
        asm volatile(
                "ldnp q0, q1, [%2]\n ldnp q2, q3, [%2, #32]\n uzp1 v4.16b, v0.16b, v1.16b\n uzp1 v5.16b, v2.16b, v3.16b\n"
                "uzp2 v6.16b, v0.16b, v1.16b\n uzp2 v7.16b, v2.16b, v3.16b\n stp q4, q5, [%0]\n stp q6, q7, [%1]\n" ::"r"(u),
                "r"(v), "r"(s)
                : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "memory");
    for (; n; n--, s += 2) *u++ = s[0], *v++ = s[1];
}

inline void joinToChip(uint8_t* d, const uint8_t* u, const uint8_t* v, size_t n) {
    for (; n >= 16; n -= 16, u += 16, v += 16, d += 32) {
        uint8x16x2_t p = {{vld1q_u8(u), vld1q_u8(v)}};
        vst2q_u8(d, p);
    }
    for (; n; n--, d += 2) d[0] = *u++, d[1] = *v++;
}

inline bool enabled(const char* what) {
    char name[64];
    snprintf(name, sizeof name, "debug.j3.mfc.%s", what);
    return property_get_bool(name, true);
}

}  // namespace j3mfc
