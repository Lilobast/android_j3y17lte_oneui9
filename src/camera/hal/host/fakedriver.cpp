/* a made-up fimc-is driver for pipeline.cpp (linker option --wrap): checks the order of the calls, loses some frames */
#include <assert.h>
#include <atomic>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <deque>
#include <map>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <vector>
#include "fimc-is-metadata.h"

extern "C" { int __real_open(const char*, int, ...); int __real_ioctl(int, unsigned long, ...); int __real_poll(pollfd*, nfds_t, int); void* __real_mmap(void*, size_t, int, int, int, off_t); int __real_munmap(void*, size_t); int __real_close(int); int __real_access(const char*, int); }
struct B { std::vector<uint8_t> p[3]; int state = 0; /* 0 user 1 queued 2 done */ bool err = false; };
struct N { int id; bool fmt = false, input = false, on = false; int planes = 0; uint32_t size[3] = {}; int w = 0, h = 0, mem = 0; std::vector<B> b; std::deque<int> q, done; };
static std::recursive_mutex L; static std::map<int, N*> F; static std::map<int, N*> V; static bool eos, streamOn; static std::thread T; static std::atomic<bool> quit; static int module_ = -1, frame = 0;
static std::atomic<int> maps;
#define G std::lock_guard<std::recursive_mutex> l(L)
#define REQUIRE(x) do { if (!(x)) { printf("DRIVER: %s (line %d)\n", #x, __LINE__); fflush(stdout); abort(); } } while (0)

static void run() {
    while (!quit) {
        usleep(4000); G; if (!streamOn) continue; N *s = V[10], *p = V[70]; if (!s || !p || !s->on || !p->on) continue;
        if (s->q.empty()) continue; frame++;
        int i = s->q.front(); s->q.pop_front(); auto* e = (camera2_shot_ext*)s->b[i].p[1].data(); REQUIRE(e->shot.magicNumber == SHOT_MAGIC_NUMBER);
        auto &in = e->node_group.leader.input.cropRegion, &z = e->node_group.capture[1].input.cropRegion, &o = e->node_group.capture[1].output.cropRegion;
        N* ss = V[1] ? V[1] : V[2]; REQUIRE((int)(in[0] + in[2]) <= ss->w && (int)(in[1] + in[3]) <= ss->h && !(in[2] & 15)); REQUIRE(z[0] + z[2] <= in[2] && z[1] + z[3] <= in[3] && z[2] && z[3]); REQUIRE((int)o[2] <= p->w && (int)o[3] <= p->h && !(o[2] & 1) && !(o[3] & 1));
        REQUIRE(e->node_group.capture[0].output.cropRegion[2] == in[2]); REQUIRE(e->shot.ctl.aa.aeMode >= 100 && e->shot.ctl.aa.mode == AA_CONTROL_AUTO);
        timespec t; clock_gettime(CLOCK_MONOTONIC, &t); auto& d = e->shot.dm; d.sensor.timeStamp = t.tv_sec * 1000000000ull + t.tv_nsec; d.sensor.exposureTime = 10000000; d.sensor.sensitivity = 200; d.aa.aeState = AE_STATE_CONVERGED; d.aa.awbState = AWB_STATE_CONVERGED; d.aa.afState = AA_AFSTATE_PASSIVE_FOCUSED;
        static const bool lossy = getenv("LOSSY"); const bool bad = lossy && frame % 23 == 0, noPicture = lossy && frame % 46 == 0, invalid = lossy && frame % 17 == 0; s->b[i].err = bad;
        if (!noPicture) { REQUIRE(!p->q.empty()); int j = p->q.front(); p->q.pop_front(); auto* c = (camera2_stream*)p->b[j].p[2].data(); c->findex = i; c->fcount = frame; c->fvalid = !invalid && !bad; const int st = (o[2] + 15) & ~15;
            for (uint32_t y = 0; y < o[3]; y += 8) memset(&p->b[j].p[0][y * st], 80 + z[0] % 100, o[2]); memset(p->b[j].p[1].data(), 128, st * o[3] / 2); p->b[j].state = 2; p->done.push_back(j); }
        /* the leader comes back before or after its picture */
        if (frame % 3 == 0) { L.unlock(); usleep(1000); L.lock(); if (!V[10] || !V[10]->on || V[10]->b.empty()) continue; }
        s->b[i].state = 2; s->done.push_back(i);
    }
}
extern "C" int __wrap_access(const char* p, int m) { return !strncmp(p, "/dev/video1", 11) ? 0 : __real_access(p, m); }
extern "C" int __wrap_open(const char* p, int fl, ...) { if (strncmp(p, "/dev/video", 10)) { va_list a; va_start(a, fl); int m = va_arg(a, int); va_end(a); return __real_open(p, fl, m); }
    G; int id = atoi(p + 10) - 100, fd = __real_open("/dev/null", O_RDWR); REQUIRE(!V[id]); REQUIRE(!eos); auto* n = new N; n->id = id; F[fd] = n; V[id] = n; if (!T.joinable()) { quit = false; T = std::thread(run); } return fd; }
extern "C" int __wrap_close(int fd) { std::thread t; { G; if (F.count(fd)) { N* n = F[fd]; REQUIRE(!n->on && n->b.empty()); V[n->id] = nullptr; F.erase(fd); delete n; if (F.empty()) { eos = streamOn = false; module_ = -1; REQUIRE(!maps); quit = true; t = std::move(T); } } } if (t.joinable()) t.join(); return __real_close(fd); }
extern "C" void* __wrap_mmap(void* a, size_t n, int p, int f, int fd, off_t o) { G; if (!F.count(fd)) return __real_mmap(a, n, p, f, fd, o); maps++; auto& b = F[fd]->b.at(o >> 20 >> 4).p[(o >> 20) & 15]; REQUIRE(b.size() == n); return b.data(); }
extern "C" int __wrap_munmap(void* a, size_t n) { G; for (auto& [fd, x] : F) for (auto& b : x->b) for (auto& p : b.p) if (p.data() == a) { REQUIRE(p.size() == n); maps--; return 0; } return __real_munmap(a, n); }
extern "C" int __wrap_poll(pollfd* p, nfds_t n, int ms) { bool ours = false; { G; for (nfds_t i = 0; i < n; i++) ours |= F.count(p[i].fd); } if (!ours) return __real_poll(p, n, ms);
    for (int t = 0;; t++) { { G; int r = 0; for (nfds_t i = 0; i < n; i++) { p[i].revents = 0; if (!F.count(p[i].fd)) continue; N* x = F[p[i].fd]; if (!x->on) p[i].revents = POLLERR; else if (!x->done.empty()) p[i].revents = p[i].events; r += !!p[i].revents; } if (r || t >= ms) return r; } usleep(1000); } }
extern "C" int __wrap_ioctl(int fd, unsigned long c, ...) { va_list a; va_start(a, c); void* arg = va_arg(a, void*); va_end(a); G; if (!F.count(fd)) return __real_ioctl(fd, c, arg); N* n = F[fd]; c = (uint32_t)c;
    const bool out = n->id != 70 && n->id != 12 && n->id != 32; const uint32_t type = out ? V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE : V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE; const int ss = V[1] ? 1 : 2;
    if (c == (uint32_t)VIDIOC_S_CTRL) { auto* x = (v4l2_control*)arg; uint32_t k = x->id - (V4L2_CTRL_CLASS_CAMERA | 0x1000);
        if (k == 58) { for (int i : {ss, 10, 12, 30, 32, 60, 70}) REQUIRE(V[i]); eos = true; }
        else if (k == 902) { REQUIRE(!eos && n->id == 10 && x->value == 1); }
        else if (k == 14) { REQUIRE(n->id == ss); if (x->value) { for (int i : {ss, 10, 30, 60, 70}) REQUIRE(V[i]->on); REQUIRE(V[10]->q.size() >= 3 && V[70]->q.size() >= 3); } streamOn = x->value; }
        else if (k == 50) REQUIRE(!streamOn && n->id == 10); else REQUIRE(!"control"); return 0; }
    if (c == (uint32_t)VIDIOC_S_INPUT) { REQUIRE(eos); int v = *(int*)arg; n->input = true; if (n->id == ss) { module_ = v; REQUIRE(v == (ss == 1 ? 8 : 17)); } else { REQUIRE(module_ >= 0 && (v >> 16 & 0xff) == module_ && (v >> 4 & 15) == 1); REQUIRE((v & 15) == (n->id == 10)); REQUIRE((v >> 8 & 255) == (n->id == 10 ? ss : n->id == 30 ? 12 : 32)); } return 0; }
    if (c == (uint32_t)VIDIOC_S_FMT) { auto* f = (v4l2_format*)arg; REQUIRE(f->type == type && (n->id == 70 || n->input)); auto& m = f->fmt.pix_mp; n->fmt = true; n->w = m.width; n->h = m.height; n->planes = m.num_planes; const int st = (m.width + 15) & ~15;
        if (n->id == 70) { REQUIRE(m.num_planes == 3); n->size[0] = st * m.height; n->size[1] = st * m.height / 2; n->size[2] = 32768; } else { REQUIRE(m.num_planes == 2); n->size[0] = 4096; n->size[1] = 32768; } return 0; }
    if (c == (uint32_t)VIDIOC_REQBUFS) { auto* r = (v4l2_requestbuffers*)arg; REQUIRE(r->type == type && n->fmt && !n->on && !maps + r->count); n->mem = r->memory; n->b.clear(); n->q.clear(); n->done.clear(); if (n->id == 10 || n->id == 70) { REQUIRE(r->memory == V4L2_MEMORY_MMAP); n->b.resize(r->count); for (auto& b : n->b) for (int i = 0; i < n->planes; i++) b.p[i].resize(n->size[i]); } else REQUIRE(r->memory == V4L2_MEMORY_DMABUF); return 0; }
    if (c == (uint32_t)VIDIOC_QUERYBUF) { auto* b = (v4l2_buffer*)arg; for (int i = 0; i < n->planes; i++) { b->m.planes[i].length = n->size[i]; b->m.planes[i].m.mem_offset = (b->index << 4 | i) << 20; } return 0; }
    if (c == (uint32_t)VIDIOC_STREAMON) { REQUIRE(*(int*)arg == (int)type && n->fmt && n->mem); if (n->id == 10) for (int i : {ss, 30, 60, 70}) REQUIRE(V[i]->on); n->on = true; return 0; }
    if (c == (uint32_t)VIDIOC_STREAMOFF) { REQUIRE(!streamOn); n->on = false; n->q.clear(); n->done.clear(); return 0; }
    if (c == (uint32_t)VIDIOC_QBUF) { auto* b = (v4l2_buffer*)arg; REQUIRE(n->on && n->b.at(b->index).state != 1 && n->b[b->index].state != 2); n->b[b->index].state = 1; n->b[b->index].err = false; n->q.push_back(b->index); return 0; }
    if (c == (uint32_t)VIDIOC_DQBUF) { auto* b = (v4l2_buffer*)arg; if (n->done.empty()) { errno = EAGAIN; return -1; } b->index = n->done.front(); n->done.pop_front(); auto& x = n->b[b->index]; x.state = 0; b->flags = x.err ? V4L2_BUF_FLAG_ERROR : 0; return 0; }
    printf("ioctl %lx\n", c); abort(); }
