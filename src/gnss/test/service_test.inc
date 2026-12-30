// j3gnss_test: plays Android's location service inside the process, prints the callbacks. No argument: 25 s with invented time and place (emulator).
// j3gnss_test <seconds>: on the phone, gives the real time only when the clock is plausible, never a place; prints the satellites every 5 s
#include <aidl/android/hardware/gnss/BnGnssCallback.h>
using namespace aidl::android::hardware::gnss;
static int secs = 0;
struct TestCb : BnGnssCallback {
    std::atomic<int> fixes{0}, svs{0}, nmeas{0}, stat{0};
    ScopedAStatus gnssSetCapabilitiesCb(int c) override { printf("GT caps 0x%x\n", c); return ok(); }
    ScopedAStatus gnssStatusCb(S s) override { stat++; printf("GT status %d\n", (int)s); return ok(); }
    ScopedAStatus gnssSvStatusCb(const std::vector<IGnssCallback::GnssSvInfo>& v) override { int k = svs++; if (k < 3 || (secs && k % 5 == 0)) { printf("GT satellites %zu", v.size()); for (auto& x : v) printf(" [%d:%d %.1f %.0f/%.0f f%d]", (int)x.constellation, x.svid, x.cN0Dbhz, x.elevationDegrees, x.azimuthDegrees, x.svFlag); puts(""); } return ok(); }
    ScopedAStatus gnssLocationCb(const GnssLocation& l) override { if (fixes++ < 3 || secs) printf("GT fix flags 0x%x %.6f %.6f alt %.1f speed %.1f bearing %.1f acc %.1f t %lld\n", l.gnssLocationFlags, l.latitudeDegrees, l.longitudeDegrees, l.altitudeMeters, l.speedMetersPerSec, l.bearingDegrees, l.horizontalAccuracyMeters, (long long)l.timestampMillis); return ok(); }
    ScopedAStatus gnssNmeaCb(int64_t t, const std::string& s) override { if (nmeas++ < (secs ? 30 : 3)) printf("GT nmea %lld %s\n", (long long)t, s.substr(0, 60).c_str()); return ok(); }
    ScopedAStatus gnssAcquireWakelockCb() override { puts("GT wakelock on"); return ok(); }
    ScopedAStatus gnssReleaseWakelockCb() override { puts("GT wakelock off"); return ok(); }
    ScopedAStatus gnssSetSystemInfoCb(const IGnssCallback::GnssSystemInfo& i) override { printf("GT info %d %s\n", i.yearOfHw, i.name.c_str()); return ok(); }
    ScopedAStatus gnssRequestTimeCb() override { puts("GT wants time"); return ok(); }
    ScopedAStatus gnssRequestLocationCb(bool, bool) override { puts("GT wants a rough position"); return ok(); }
    ScopedAStatus gnssSetSignalTypeCapabilitiesCb(const std::vector<GnssSignalType>&) override { return ok(); }
};
static int j3gnss_test(const std::shared_ptr<Gnss>& g) {
    setvbuf(stdout, nullptr, _IONBF, 0); auto cb = ndk::SharedRefBase::make<TestCb>(); int v = 0; g->getInterfaceVersion(&v); printf("GT interface version %d\n", v);
    if (!g->setCallback(cb).isOk()) return 1;
    IGnss::PositionModeOptions o; o.minIntervalMs = 1000; g->setPositionMode(o); if (!secs) { g->injectTime(1798070400000LL, now() / 1000000, 100); GnssLocation l; l.latitudeDegrees = 48.8; l.longitudeDegrees = 2.3; l.horizontalAccuracyMeters = 2000; g->injectLocation(l); }
    else { timespec t; clock_gettime(CLOCK_REALTIME, &t); if (t.tv_sec > 1797000000) g->injectTime(t.tv_sec * 1000LL + t.tv_nsec / 1000000, now() / 1000000, 2000); else puts("GT clock not set, no time given"); }
    g->startSvStatus(); g->startNmea(); g->start(); puts("GT start called"); for (int i = 0; i < (secs ? secs : 25); i++) sleep(1);
    puts("GT stop called"); g->stop(); sleep(2); int f = cb->fixes; sleep(3);
    printf("GT total fixes %d (after stop +%d) satellites %d nmea %d status %d\n", f, (int)cb->fixes - f, (int)cb->svs, (int)cb->nmeas, (int)cb->stat); fflush(stdout); _exit(0);
}
