// 64-bit replacement for libvndsecril-client in the audio HAL: tells the modem about call volume, audio path, clock and mute.
// Drop-in for src/secril_stub.cpp. While Samsung's rild is not running it behaves like that stub: everything succeeds and nothing happens.
// Protocol as in the 18.1 client: abstract socket VND_Multiclient; big-endian length, then {int32 59 (OEM_HOOK_RAW), int32 token, int32 len, bytes, padding}.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <secril-client.h>
#ifdef __ANDROID__
#include <log/log.h>
#define say(...) ALOGI("secril: " __VA_ARGS__)
#include <processgroup/sched_policy.h>
int set_sched_policy(pid_t t, SchedPolicy p) { (void)t; (void)p; return 0; } // as in secril_stub.cpp
#else
#define say(...) (fprintf(stderr, "secril: " __VA_ARGS__), fputc('\n', stderr))
#endif
#define NAME "/vendor/bin/hw/android.hardware.audio@" // the client name libsec-ril accepts; ours is "android.hardware.audio.service"
#define MAXMSG 8192
struct prv { int sock, token; pthread_mutex_t lock; struct { uint32_t id; RilOnUnsolicited fn; } h[8]; };
struct reader { HRilClient c; int fd; };

// rild reads /proc/<pid>/cmdline of whoever connects: write the accepted name over argv[0], as the 18.1 client does
static void set_name(void) {
    static int done; char b[1024]; unsigned long long a = 0, e = 0; if (done) return; done = 1;
    int f = open("/proc/self/stat", O_RDONLY | O_CLOEXEC); if (f < 0) return; ssize_t n = read(f, b, sizeof b - 1); close(f); if (n <= 0) return; b[n] = 0;
    char *p = strrchr(b, ')'), *s; if (!p) return; int i = 3;
    for (p = strtok_r(p + 1, " ", &s); p; p = strtok_r(0, " ", &s), i++) { if (i == 48) a = strtoull(p, 0, 10); if (i == 49) { e = strtoull(p, 0, 10); break; } }
    if (!a || e < a + sizeof NAME) { say("argv too short for the client name"); return; }
    memcpy((void *)(uintptr_t)a, NAME, sizeof NAME);
}
static int full(int fd, void *b, size_t n) { for (size_t d = 0; d < n;) { ssize_t r = recv(fd, (char *)b + d, n - d, 0); if (r < 0 && errno == EINTR) continue; if (r <= 0) return 0; d += r; } return 1; }
// one reader per connection; it alone closes its socket, so a number is never reused under it
static void *reader(void *v) {
    struct reader r = *(struct reader *)v; free(v); struct prv *p = r.c->prv; uint32_t n; int32_t m[MAXMSG / 4];
    while (full(r.fd, &n, 4)) {
        n = ntohl(n); if (n < 4 || n > sizeof m || !full(r.fd, m, n)) break;
        if (m[0] == 1 && n >= 12) { // unsolicited: id, length, data
            int32_t len = m[2]; if (len < 0 || (uint32_t)len > n - 12) continue;
            RilOnUnsolicited fn = 0; pthread_mutex_lock(&p->lock); for (int i = 0; i < 8; i++) if (p->h[i].fn && p->h[i].id == (uint32_t)m[1]) fn = p->h[i].fn; pthread_mutex_unlock(&p->lock);
            if (fn) { int32_t copy[2] = {0, 0}; if (len <= 4) { memcpy(copy, m + 3, len); fn(r.c, copy, len); } else fn(r.c, m + 3, len); } // the HAL reads an int from 1 byte
        } else if (m[0] == 0 && n >= 12 && m[2]) say("request %d: rild answered error %d", m[1], m[2]);
    }
    pthread_mutex_lock(&p->lock); if (p->sock == r.fd) p->sock = -1; close(r.fd); pthread_mutex_unlock(&p->lock); say("connection to rild closed"); return 0;
}
HRilClient OpenClient_RILD(void) { HRilClient c = calloc(1, sizeof *c); struct prv *p = calloc(1, sizeof *p); if (!c || !p) { free(c); free(p); return 0; } p->sock = -1; pthread_mutex_init(&p->lock, 0); c->prv = p; return c; }
int Connect_RILD(HRilClient c) {
    if (!c) return RIL_CLIENT_ERR_INVAL;
    struct prv *p = c->prv; pthread_mutex_lock(&p->lock); if (p->sock >= 0) goto ok;
    struct sockaddr_un a = {.sun_family = AF_UNIX}; static const char s[] = "VND_Multiclient"; memcpy(a.sun_path + 1, s, sizeof s - 1);
    int f = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (f < 0) goto ok; set_name();
    struct timeval t = {.tv_sec = 1}; setsockopt(f, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); // audio must never hang on the modem
    if (connect(f, (void *)&a, offsetof(struct sockaddr_un, sun_path) + sizeof s)) { close(f); goto ok; } // no rild: like the stub
    struct reader *r = malloc(sizeof *r); pthread_t th; if (!r) { close(f); goto ok; } r->c = c; r->fd = f;
    if (pthread_create(&th, 0, reader, r)) { free(r); close(f); goto ok; } pthread_detach(th); p->sock = f; say("connected to rild");
ok: pthread_mutex_unlock(&p->lock); return RIL_CLIENT_ERR_SUCCESS;
}
int isConnected_RILD(HRilClient c) { if (!c) return 0; struct prv *p = c->prv; pthread_mutex_lock(&p->lock); int r = p->sock >= 0; pthread_mutex_unlock(&p->lock); return r; }
int Disconnect_RILD(HRilClient c) { if (!c) return RIL_CLIENT_ERR_INVAL; struct prv *p = c->prv; pthread_mutex_lock(&p->lock); if (p->sock >= 0) shutdown(p->sock, SHUT_RDWR); p->sock = -1; pthread_mutex_unlock(&p->lock); return RIL_CLIENT_ERR_SUCCESS; }
int CloseClient_RILD(HRilClient c) { return Disconnect_RILD(c); } // the few bytes stay: a reader may still be finishing
int RegisterUnsolicitedHandler(HRilClient c, uint32_t id, RilOnUnsolicited fn) {
    if (!c) return RIL_CLIENT_ERR_INVAL;
    struct prv *p = c->prv; int e = -1; pthread_mutex_lock(&p->lock);
    for (int i = 0; i < 8; i++) { if (p->h[i].fn && p->h[i].id == id) { e = i; break; } if (e < 0 && !p->h[i].fn) e = i; }
    if (e >= 0) { p->h[e].id = id; p->h[e].fn = fn; } pthread_mutex_unlock(&p->lock); return e >= 0 ? RIL_CLIENT_ERR_SUCCESS : RIL_CLIENT_ERR_RESOURCE;
}
static int put(HRilClient c, const char *what, int cmd, int n, int v1, int v2) { // sound command: 0x08, cmd, length (2 bytes), 1 or 2 values
    if (!c) return RIL_CLIENT_ERR_INVAL;
    struct prv *p = c->prv; struct { uint32_t size; int32_t req, token, len; uint8_t d[8]; } m = {0}; int len = 4 + n;
    m.size = htonl(12 + ((len + 3) & ~3)); m.req = 59; m.len = len; m.d[0] = 8; m.d[1] = cmd; m.d[3] = len; m.d[4] = v1; if (n > 1) m.d[5] = v2;
    pthread_mutex_lock(&p->lock); int f = p->sock; if (f < 0) { pthread_mutex_unlock(&p->lock); return RIL_CLIENT_ERR_SUCCESS; }
    m.token = p->token = p->token % 0x7ffffff + 1; size_t t = 4 + 12 + ((len + 3) & ~3); ssize_t r = send(f, &m, t, MSG_NOSIGNAL); int bad = r != (ssize_t)t, er = errno;
    if (bad) { shutdown(f, SHUT_RDWR); p->sock = -1; } pthread_mutex_unlock(&p->lock); // half a message would confuse rild: drop the connection
    say("%s %d %d: %s", what, v1, v2, bad ? strerror(er) : "sent"); return bad ? RIL_CLIENT_ERR_UNKNOWN : RIL_CLIENT_ERR_SUCCESS;
}
int SetCallVolume(HRilClient c, SoundType t, int v) { static const uint8_t k[] = {0x01, 0x11, 0x31, 0x41}; return (unsigned)t > 3 ? RIL_CLIENT_ERR_INVAL : put(c, "volume", 3, 2, k[t], v); }
int SetCallAudioPath(HRilClient c, AudioPath a) { // values for this modem (not the "next gen" table)
    static const uint8_t k[] = {1, 2, 6, 4, 5, 7, 8, 9, 0xa, 0xb, 0xc, 0xd, 0x17, 0x18, 0xe}; return (unsigned)a >= sizeof k ? RIL_CLIENT_ERR_INVAL : put(c, "path", 5, 2, k[a], 0);
}
int SetCallClockSync(HRilClient c, SoundClockCondition s) { return (unsigned)s > 1 ? RIL_CLIENT_ERR_INVAL : put(c, "clock", 0xa, 1, s, 0); }
int SetMute(HRilClient c, MuteCondition m) { return (unsigned)m > 5 ? RIL_CLIENT_ERR_INVAL : put(c, "mute", 0xb, 1, m, 0); }
int SetTwoMicControl(HRilClient c, TwoMicSolDevice d, TwoMicSolReport r) { return (unsigned)d > 1 || (unsigned)r > 1 ? RIL_CLIENT_ERR_INVAL : put(c, "two mic", 0xd, 2, d, r); }
