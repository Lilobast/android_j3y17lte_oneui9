/*
 * a made-up raw sensor node for rawsource.cpp (linker option --wrap): checks the order of the calls and gives a scene
 * (colour patches under warm light) that answers to exposure and gain like a sensor, two frames late
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <math.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <vector>

#define REQUIRE(x) do { if (!(x)) { printf("DRIVER: %s (line %d)\n", #x, __LINE__); fflush(stdout); abort(); } } while (0)
extern "C" {
int __real_open(const char*, int, ...);
int __real_ioctl(int, unsigned long, ...);
int __real_poll(pollfd*, nfds_t, int);
void* __real_mmap(void*, size_t, int, int, int, off_t);
int __real_munmap(void*, size_t);
int __real_close(int);
int __real_access(const char*, int);
}
double gLight = 1; /* brightness of the scene */
static std::recursive_mutex L;
static int gFd = -1, gCam, gStep, gW, gH, gMaps, gFrame;
static bool gStream;
double gSharpAt = 470, gDetail = 0; /* the lens position of a sharp picture; how much detail the scene has */
int gLens = 0, gLensMoves = 0;
static std::deque<std::pair<double, int>> gLensPath; /* when, where */
static double clock_ms() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static double gUs = 10000;
static double gWant = 10000 * 2, gLate[3] = {1, 1, 1};
struct B { std::vector<uint8_t> d; double at = 0; bool queued = false, err = false; };
static std::vector<B> gB;
static std::deque<int> gQ, gDone;
#define G std::lock_guard<std::recursive_mutex> l(L)

static void frame() {
    if (!gStream || gQ.empty()) return;
    const int i = gQ.front();
    gQ.pop_front();
    gFrame++;
    gB[i].err = getenv("LOSSY") && gFrame % 11 == 0;
    /* grey, red, green, blue, white, dark, skin, grey; the light is warm: more red, less blue */
    static const double c[8][3] = {{.18, .18, .18}, {.4, .05, .05}, {.08, .3, .08}, {.05, .07, .35}, {.8, .8, .8}, {.03, .03, .03}, {.45, .28, .2}, {.18, .18, .18}};
    const double k = gLate[0] / 20000 * gLight * 959;
    gLate[0] = gLate[1];
    gLate[1] = gLate[2];
    gLate[2] = gWant;
    uint16_t v[8][4];
    for (int p = 0; p < 8; p++) {
        const double r = c[p][0] * 0.75, g = c[p][1], b = c[p][2] * 0.45;
        const double q[4] = {g, r, b, g}; /* GRBG */
        for (int n = 0; n < 4; n++) v[p][n] = std::min(1023.0, 64 + q[n] * k);
    }
    /* the light of a frame is collected from 33 ms + exposure before it is there; the lens needs 11 ms */
    gB[i].at = clock_ms();
    const double begin = gB[i].at - 33 - gUs / 1000 - 11;
    int lens = gLensPath.empty() ? 0 : gLensPath.front().second;
    for (auto& m : gLensPath) if (m.first < begin) lens = m.second;
    while (gLensPath.size() > 40) gLensPath.pop_front();
    const double off = (lens - gSharpAt) / 90, detail = gDetail / (1 + off * off);
    auto* o = (uint16_t*)gB[i].d.data();
    for (int y = 0; y < gH; y++)
        for (int x = 0; x < gW; x++) {
            int p = v[(y * 2 / gH) * 4 + x * 4 / gW][(y & 1) * 2 + (x & 1)];
            if (detail > 0) p = std::min(1023, 64 + (int)((p - 64) * (1 + detail * ((x / 12) & 1 ? 1 : -1))) + rand() % 5);
            o[y * gW + x] = p;
        }
    gB[i].queued = false;
    gDone.push_back(i);
}
extern "C" int __wrap_access(const char* p, int m) { return !strncmp(p, "/dev/video1", 11) ? 0 : __real_access(p, m); }
extern "C" int __wrap_open(const char* p, int f, ...) {
    va_list a; va_start(a, f); const int m = va_arg(a, int); va_end(a);
    if (strncmp(p, "/dev/video", 10)) return __real_open(p, f, m);
    G; REQUIRE(gFd < 0); REQUIRE(!strcmp(p, "/dev/video101") || !strcmp(p, "/dev/video102")); REQUIRE(f & O_NONBLOCK);
    gCam = p[12] - '1'; gStep = 1; return gFd = __real_open("/dev/null", O_RDWR); }
extern "C" int __wrap_close(int fd) { { G; if (fd == gFd) { REQUIRE(!gStream && !gMaps && gB.empty()); gFd = -1; } } return __real_close(fd); }
extern "C" void* __wrap_mmap(void* a, size_t n, int p, int f, int fd, off_t o) { G; if (fd != gFd || fd < 0) return __real_mmap(a, n, p, f, fd, o); REQUIRE(p == PROT_READ && f == MAP_SHARED); auto& b = gB.at(o >> 28); REQUIRE(b.d.size() == n); gMaps++; return b.d.data(); }
extern "C" int __wrap_munmap(void* a, size_t n) { G; for (auto& b : gB) if (b.d.data() == a) { REQUIRE(b.d.size() == n); gMaps--; return 0; } return __real_munmap(a, n); }
extern "C" int __wrap_poll(pollfd* p, nfds_t n, int ms) { { G; if (p->fd != gFd) goto other; } if (ms) usleep(3000); { G; if (ms && gDone.empty()) frame(); p->revents = gDone.empty() ? 0 : POLLIN; return !!p->revents; } other: return __real_poll(p, n, ms); }
extern "C" int __wrap_ioctl(int fd, unsigned long c, ...) {
    va_list a; va_start(a, c); void* arg = va_arg(a, void*); va_end(a);
    G; if (fd != gFd || fd < 0) return __real_ioctl(fd, c, arg);
    c = (uint32_t)c; const uint32_t T = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    static double us = 10000, gain = 1;
    if (c == (uint32_t)VIDIOC_S_INPUT) { REQUIRE(gStep == 1 && *(int*)arg == (gCam ? 17 : 8)); gStep = 2; return 0; }
    if (c == (uint32_t)VIDIOC_S_PARM) { REQUIRE(gStep == 2); gStep = 3; return 0; }
    if (c == (uint32_t)VIDIOC_S_FMT) { auto& m = ((v4l2_format*)arg)->fmt.pix_mp; REQUIRE(gStep == 3); gW = m.width; gH = m.height;
        static const int ok[4][3] = {{0, 2072, 1552}, {0, 4144, 3106}, {1, 1280, 960}, {1, 2576, 1932}}; bool found = false; for (auto& k : ok) found |= k[0] == gCam && k[1] == gW && k[2] == gH; REQUIRE(found); gStep = 4; return 0; }
    if (c == (uint32_t)VIDIOC_REQBUFS) { auto* r = (v4l2_requestbuffers*)arg; REQUIRE(r->type == T && r->memory == V4L2_MEMORY_MMAP && gStep >= 4 && !gMaps && !gStream); gB.clear(); gB.resize(r->count); for (auto& b : gB) b.d.resize((size_t)gW * gH * 2 + 4096); gQ.clear(); gDone.clear(); return 0; }
    if (c == (uint32_t)VIDIOC_QUERYBUF) { auto* b = (v4l2_buffer*)arg; b->length = 2; b->m.planes[0].length = gB.at(b->index).d.size(); b->m.planes[0].m.mem_offset = b->index << 28; b->m.planes[1].length = 32768; return 0; }
    if (c == (uint32_t)VIDIOC_QBUF) { auto* b = (v4l2_buffer*)arg; auto& x = gB.at(b->index); REQUIRE(!x.queued && b->length == 2 && b->m.planes[0].bytesused == x.d.size()); x.queued = true; gQ.push_back(b->index); return 0; }
    if (c == (uint32_t)VIDIOC_DQBUF) { auto* b = (v4l2_buffer*)arg; if (gDone.empty()) { errno = EAGAIN; return -1; } b->index = gDone.front(); gDone.pop_front(); { const double at = gB[b->index].at; b->timestamp.tv_sec = at / 1000; b->timestamp.tv_usec = (at - b->timestamp.tv_sec * 1000.0) * 1000; } b->flags = gB[b->index].err ? V4L2_BUF_FLAG_ERROR : 0; return 0; }
    if (c == (uint32_t)VIDIOC_STREAMON) { REQUIRE(gStep == 4 && gQ.size() >= 3); gStep = 5; return 0; }
    if (c == (uint32_t)VIDIOC_STREAMOFF) { REQUIRE(gStep == 5 && !gStream); gStep = 6; for (auto& b : gB) b.queued = false; gQ.clear(); gDone.clear(); return 0; }
    if (c == (uint32_t)VIDIOC_S_CTRL) { auto* x = (v4l2_control*)arg;
        if (x->id == 0x9A100E) { REQUIRE(gStep == 5); gStream = x->value; return 0; }
        REQUIRE(gStream); if (x->id == 0x9A3001) { REQUIRE(x->value >= 60 && x->value <= 32000); us = gUs = x->value; } else if (x->id == 0x9A3012) { REQUIRE(x->value >= 1000 && x->value <= 15500); gain = x->value / 1000.0; } else if (x->id == 0x9A30C9) { REQUIRE(!gCam && x->value > 0 && x->value < 1024); gLens = x->value; gLensMoves++; gLensPath.push_back({clock_ms(), gLens}); } else REQUIRE(!"control");
        gWant = us * gain; return 0; }
    printf("ioctl %lx\n", c); abort();
}
