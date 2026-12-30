// emulator test only: a gps.default.so that invents positions, to test gpsfwd and j3gnss. Never in a phone image
#include <hardware/gps.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
static const GpsCallbacks *c; static volatile int on; static GpsUtcTime t0;
static void loop(void *a) {
    for (int k = 0;; k++) { sleep(1); if (!on) continue;
        GnssSvStatus s; memset(&s, 0, sizeof s); s.size = sizeof s; s.num_svs = 3; for (int i = 0; i < 3; i++) s.gnss_sv_list[i] = (GnssSvInfo){sizeof(GnssSvInfo), 5 + i, i == 2 ? 3 : 1, 30.5f + i, 40 + i, 120 + i, 7};
        c->gnss_sv_status_cb(&s); const char *n = "$GPGGA,120000.00,4852.0000,N,00217.0000,E,1,05,1.0,35.0,M,,M,,*00\r\n"; c->nmea_cb(t0 + k * 1000, n, strlen(n));
        GpsLocation l = {sizeof l, 0x1f, 48.8666, 2.2833, 35, 1.5f, 90, 6, t0 + k * 1000}; c->location_cb(&l); }
}
static int init(GpsCallbacks *x) { c = x; if (x->size != 48) return -1; x->set_capabilities_cb(230); GnssSystemInfo i = {sizeof i, 2016}; x->set_system_info_cb(&i); x->create_thread_cb("fake", loop, 0); return 0; }
static int start(void) { GpsStatus s = {sizeof s, 1}; on = 1; c->acquire_wakelock_cb(); c->status_cb(&s); return 0; }
static int stop(void) { GpsStatus s = {sizeof s, 2}; on = 0; c->status_cb(&s); c->release_wakelock_cb(); return 0; }
static void cleanup(void) {}
static int itime(GpsUtcTime t, int64_t r, int u) { fprintf(stderr, "fake: time %lld ref %lld unc %d\n", (long long)t, (long long)r, u); t0 = t; return 0; }
static int iloc(double a, double b, float e) { fprintf(stderr, "fake: rough position %.3f %.3f %.0f m\n", a, b, e); return 0; }
static void del(GpsAidingData f) { fprintf(stderr, "fake: delete 0x%x\n", f); }
static int mode(GpsPositionMode m, GpsPositionRecurrence r, uint32_t i, uint32_t a, uint32_t t) { fprintf(stderr, "fake: mode %u %u %u %u %u\n", m, r, i, a, t); return 0; }
static const void *ext(const char *n) { return 0; }
static const GpsInterface I = {sizeof I, init, start, stop, cleanup, itime, iloc, del, mode, ext};
static const GpsInterface *get(struct gps_device_t *d) { return &I; }
static struct gps_device_t D = {.get_gps_interface = get};
static int op(const struct hw_module_t *m, const char *id, struct hw_device_t **d) { *d = &D.common; return 0; }
static struct hw_module_methods_t M = {op};
struct hw_module_t HMI = {.tag = HARDWARE_MODULE_TAG, .id = "gps", .name = "fake", .author = "J3 test", .methods = &M};
