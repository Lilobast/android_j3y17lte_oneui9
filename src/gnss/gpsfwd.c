// gpsfwd: 32-bit. Loads Samsung's gps.default.so (classic GpsInterface) and passes calls and callbacks over a socket to the 64-bit service j3gnss.
// Ends when the service goes away. "gpsfwd -t": only load the library, print what it offers, exit (starts nothing).
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <android/log.h>
#include <hardware/gps.h>
#include "j3gps_proto.h"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "gpsfwd", __VA_ARGS__), (fprintf(stderr, "gpsfwd: " __VA_ARGS__), fputc('\n', stderr))
_Static_assert(sizeof(GpsCallbacks) == 48 && sizeof(GpsLocation) == 56 && sizeof(GnssSvInfo) == 24 && sizeof(GpsInterface) == 40, "gps.h does not fit the blob");
static int fd = -1;
static void out(struct j3_msg *m, size_t n) { if (fd >= 0 && send(fd, m, 8 + n, MSG_NOSIGNAL) < 0 && errno == EPIPE) _exit(0); }
static void small(int type, int arg) { struct j3_msg m; m.type = type; m.arg = arg; out(&m, 0); }
static void cb_fix(GpsLocation *l) {
    struct j3_msg m; memset(&m, 0, 8 + sizeof m.fix); m.type = M_FIX;
    m.fix = (struct j3_fix){l->latitude, l->longitude, l->altitude, l->timestamp, l->speed, l->bearing, l->accuracy, l->flags}; out(&m, sizeof m.fix);
}
static void cb_status(GpsStatus *s) { small(M_STATUS, s->status); }
static void cb_sv_old(GpsSvStatus *s) { (void)s; } // the library also sends the newer form below
static void cb_sv(GnssSvStatus *s) {
    struct j3_msg m; memset(&m, 0, sizeof m); m.type = M_SV; int n = s->num_svs < 0 ? 0 : s->num_svs > 64 ? 64 : s->num_svs; m.svs.n = n;
    for (int i = 0; i < n; i++) { GnssSvInfo *v = &s->gnss_sv_list[i]; m.svs.sv[i] = (struct j3_sv){v->svid, v->constellation, v->c_n0_dbhz, v->elevation, v->azimuth, v->flags}; }
    out(&m, 8 + n * sizeof(struct j3_sv));
}
static void cb_nmea(GpsUtcTime t, const char *s, int len) {
    struct j3_msg m; if (len < 0 || !s) return; if (len > (int)sizeof m.nmea.s) len = sizeof m.nmea.s;
    m.type = M_NMEA; m.arg = 0; m.nmea.time = t; m.nmea.len = len; m.nmea.pad = 0; memcpy(m.nmea.s, s, len); out(&m, 16 + len);
}
static void cb_caps(uint32_t c) { LOG("capabilities 0x%x", c); small(M_CAPS, c); }
static void cb_lock(void) { small(M_WAKE, 1); }
static void cb_unlock(void) { small(M_WAKE, 0); }
static void cb_time(void) { small(M_TIMEREQ, 0); }
static void cb_info(const GnssSystemInfo *i) { small(M_SYSINFO, i->year_of_hw); }
struct th { void (*f)(void *); void *a; };
static void *th_main(void *p) { struct th t = *(struct th *)p; free(p); t.f(t.a); return 0; }
static pthread_t cb_thread(const char *name, void (*f)(void *), void *a) {
    pthread_t t = 0; struct th *p = malloc(sizeof *p); p->f = f; p->a = a; if (pthread_create(&t, 0, th_main, p)) { LOG("no thread %s", name); free(p); return 0; } return t;
}
static GpsCallbacks cbs = {.size = sizeof(GpsCallbacks), .location_cb = cb_fix, .status_cb = cb_status, .sv_status_cb = cb_sv_old, .nmea_cb = cb_nmea, .set_capabilities_cb = cb_caps,
    .acquire_wakelock_cb = cb_lock, .release_wakelock_cb = cb_unlock, .create_thread_cb = cb_thread, .request_utc_time_cb = cb_time, .set_system_info_cb = cb_info, .gnss_sv_status_cb = cb_sv};
int main(int ac, char **av) {
    int test = ac > 1 && !strcmp(av[1], "-t"); const char *lib = "/vendor/lib/hw/gps.default.so";
    void *h = dlopen(lib, RTLD_NOW); if (!h) { LOG("%s", dlerror()); return 2; }
    struct hw_module_t *mod = dlsym(h, HAL_MODULE_INFO_SYM_AS_STR); struct hw_device_t *dev = 0;
    if (!mod || mod->tag != HARDWARE_MODULE_TAG || mod->methods->open(mod, GPS_HARDWARE_MODULE_ID, &dev) || !dev) { LOG("no gps device in the library"); return 3; }
    const GpsInterface *g = ((struct gps_device_t *)dev)->get_gps_interface((struct gps_device_t *)dev);
    if (!g || g->size != sizeof *g) { LOG("unexpected interface size %d", g ? (int)g->size : -1); return 4; }
    LOG("%s by %s loaded", mod->name, mod->author);
    if (test) return 0;
    struct sockaddr_un u = {.sun_family = AF_UNIX}; memcpy(u.sun_path + 1, J3GPS_SOCK, strlen(J3GPS_SOCK));
    for (int i = 0; ; i++) {
        fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (!connect(fd, (void *)&u, offsetof(struct sockaddr_un, sun_path) + 1 + strlen(J3GPS_SOCK))) break;
        close(fd); fd = -1; if (i == 20) { LOG("service j3gnss is not there: %s", strerror(errno)); return 5; } usleep(500000);
    }
    // gpsd needs a moment until it listens; the library reports that as a failed init
    for (int i = 0; ; i++) { int r = g->init(&cbs); if (!r) break; if (i == 20) { LOG("init failed: %d", r); return 6; } if (!i) LOG("init: %d, waiting for gpsd", r); usleep(500000); }
    LOG("ready"); small(M_HELLO, J3GPS_VERSION);
    for (;;) {
        struct j3_msg m; memset(&m, 0, sizeof m); ssize_t n = recv(fd, &m, sizeof m, 0); int r = 0;
        if (n <= 0) { if (n < 0 && errno == EINTR) continue; break; }
        if (n < 8) continue;
        n -= 8;
        switch (m.type) {
        case M_START: r = g->start(); LOG("start: %d", r); break;
        case M_STOP: r = g->stop(); LOG("stop: %d", r); break;
        case M_TIME: if (n == sizeof m.time) r = g->inject_time(m.time.time, m.time.ref, m.time.unc); break;
        case M_LOCATION: if (n == sizeof m.pos) r = g->inject_location(m.pos.lat, m.pos.lon, m.pos.acc); break;
        case M_DELETE: g->delete_aiding_data(m.arg); LOG("aiding data 0x%x deleted", m.arg); break;
        case M_MODE: if (n == sizeof m.mode) r = g->set_position_mode(m.mode.mode, m.mode.recur, m.mode.interval, m.mode.acc, m.mode.ttff); break;
        default: LOG("unknown message %u", m.type);
        }
        if (r) LOG("message %u: %d", m.type, r);
    }
    LOG("service gone, stopping"); g->stop(); g->cleanup(); _exit(0);
}
