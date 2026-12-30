// j3gnss: Android 17's location HAL (AIDL android.hardware.gnss, version 7) for the J3. 64-bit, no hardware access of its own: Samsung's 32-bit library runs in
// gpsfwd and talks to this service over the socket "j3gnss". The 32-bit side is only started when Android asks for a position AND persist.vendor.j3.gps=1.
#include <aidl/android/hardware/gnss/BnGnss.h>
#include <aidl/android/hardware/gnss/BnGnssConfiguration.h>
#include <aidl/android/hardware/gnss/BnGnssPowerIndication.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <cutils/properties.h>
#include <log/log.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <mutex>
#include <optional>
#include <thread>
#include "j3gps_proto.h"
#undef LOG_TAG
#define LOG_TAG "j3gnss"
namespace aidl::android::hardware::gnss {
using ndk::ScopedAStatus; using std::shared_ptr;
using S = IGnssCallback::GnssStatusValue;
static ScopedAStatus ok() { return ScopedAStatus::ok(); }
static ScopedAStatus none() { return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION); } // Android then treats the part as missing
static ScopedAStatus bad() { return ScopedAStatus::fromServiceSpecificError(IGnss::ERROR_INVALID_ARGUMENT); }
static int64_t now() { timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }

struct Config : BnGnssConfiguration { // Samsung's gps.cfg decides; there is nothing to pass on
    ScopedAStatus setSuplVersion(int) override { return ok(); }
    ScopedAStatus setSuplMode(int) override { return ok(); }
    ScopedAStatus setLppProfile(int) override { return ok(); }
    ScopedAStatus setGlonassPositioningProtocol(int) override { return ok(); }
    ScopedAStatus setEmergencySuplPdn(bool) override { return ok(); }
    ScopedAStatus setEsExtensionSec(int) override { return ok(); }
    ScopedAStatus setBlocklist(const std::vector<BlocklistedSource>& l) override { return l.empty() ? ok() : none(); }
};

class Gnss : public BnGnss {
    std::recursive_mutex mu; // guards everything below; callbacks into Android are all oneway-like short calls made without it
    shared_ptr<IGnssCallback> cb; shared_ptr<Config> conf = ndk::SharedRefBase::make<Config>();
    ndk::ScopedAIBinder_DeathRecipient death;
    int fd = -1; bool ready = false, active = false, sv = false, nmea = false; int starts = 0; int64_t lastStart = 0; int deletePending = 0;
    j3_mode mode{0, 0, 1000, 0, 0, 0}; std::optional<j3_time> tm; std::optional<j3_pos> pos;

    bool tx(uint32_t type, int arg = 0, const void* p = nullptr, size_t n = 0) { // needs mu
        if (fd < 0 || !ready) return false;
        j3_msg m{}; m.type = type; m.arg = arg; if (n) memcpy(&m.time, p, n);
        if (send(fd, &m, 8 + n, MSG_NOSIGNAL | MSG_DONTWAIT) < 0) { ALOGE("send %u: %s", type, strerror(errno)); return false; }
        return true;
    }
    void begin() { // needs mu
        if (deletePending) { tx(M_DELETE, deletePending); deletePending = 0; }
        tx(M_MODE, 0, &mode, sizeof mode); tx(M_START);
    }
    void ensure() { // needs mu; starts the 32-bit side if it is allowed and not there
        if (fd >= 0) return;
        if (!property_get_bool("persist.vendor.j3.gps", false)) { ALOGI("position wanted, but persist.vendor.j3.gps is not 1: GPS stays off"); return; }
        if (starts >= 5) { ALOGE("GPS programs ended 5 times, not started again until the next boot"); return; }
        if (lastStart && now() - lastStart < 15000000000LL) return;
        starts++; lastStart = now(); ALOGI("starting the GPS programs (%d)", starts); property_set("vendor.j3.gps", "run");
    }
    shared_ptr<IGnssCallback> callback() { std::lock_guard l(mu); return cb; }

    void handle(const j3_msg& m, ssize_t n) {
        auto c = callback();
        if (m.type == M_HELLO) {
            ALOGI("GPS programs connected, protocol %d", m.arg); bool want;
            { std::lock_guard l(mu); ready = m.arg == J3GPS_VERSION; if (!ready) return;
              if (tm) tx(M_TIME, 0, &*tm, sizeof *tm);
              if (pos) tx(M_LOCATION, 0, &*pos, sizeof *pos);
              if ((want = active)) begin(); }
            if (c && want) { c->gnssRequestTimeCb(); c->gnssRequestLocationCb(true, false); }
            return;
        }
        if (!c) return;
        switch (m.type) {
        case M_CAPS: ALOGI("library capabilities 0x%x (not passed on: only plain positions are supported here)", m.arg); break;
        case M_SYSINFO: ALOGI("library year %d", m.arg); break;
        case M_STATUS: if (m.arg >= 0 && m.arg <= 4) c->gnssStatusCb(static_cast<S>(m.arg)); break;
        case M_FIX: {
            if (n != 8 + (ssize_t)sizeof m.fix) break;
            { std::lock_guard l(mu); if (!active) break; }
            GnssLocation g; g.gnssLocationFlags = m.fix.flags & 0x1f; g.latitudeDegrees = m.fix.lat; g.longitudeDegrees = m.fix.lon; g.altitudeMeters = m.fix.alt;
            g.speedMetersPerSec = m.fix.speed; g.bearingDegrees = m.fix.bearing; g.horizontalAccuracyMeters = m.fix.acc; g.timestampMillis = m.fix.time;
            g.elapsedRealtime.flags = ElapsedRealtime::HAS_TIMESTAMP_NS; g.elapsedRealtime.timestampNs = now(); c->gnssLocationCb(g); break; }
        case M_SV: {
            { std::lock_guard l(mu); if (!sv) break; }
            int k = m.svs.n; if (n < 16 || k < 0 || k > 64 || n < (ssize_t)(16 + k * sizeof(j3_sv))) break;
            std::vector<IGnssCallback::GnssSvInfo> v;
            for (int i = 0; i < k; i++) { auto& s = m.svs.sv[i]; if (s.constellation < 1 || s.constellation > 6) continue;
                IGnssCallback::GnssSvInfo x; x.svid = s.svid; x.constellation = static_cast<GnssConstellationType>(s.constellation); x.cN0Dbhz = s.cn0; x.elevationDegrees = s.elev; x.azimuthDegrees = s.azim; x.svFlag = s.flags & 7; v.push_back(x); }
            c->gnssSvStatusCb(v); break; }
        case M_NMEA: {
            { std::lock_guard l(mu); if (!nmea) break; }
            if (n < 24 || m.nmea.len < 0 || m.nmea.len > 1024 || n < 24 + m.nmea.len) break;
            std::string s(m.nmea.s, strnlen(m.nmea.s, m.nmea.len)); for (auto& ch : s) if ((unsigned char)ch > 126) ch = '?';
            c->gnssNmeaCb(m.nmea.time, s); break; }
        case M_TIMEREQ: c->gnssRequestTimeCb(); break;
        case M_WAKE: if (m.arg) c->gnssAcquireWakelockCb(); else c->gnssReleaseWakelockCb(); break;
        }
    }
    void loop() {
        sockaddr_un u{}; u.sun_family = AF_UNIX; memcpy(u.sun_path + 1, J3GPS_SOCK, strlen(J3GPS_SOCK)); int ls = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (bind(ls, (sockaddr*)&u, offsetof(sockaddr_un, sun_path) + 1 + strlen(J3GPS_SOCK)) || listen(ls, 1)) { ALOGE("socket: %s", strerror(errno)); return; }
        for (;;) {
            int c = accept4(ls, nullptr, nullptr, SOCK_CLOEXEC); if (c < 0) { sleep(1); continue; }
            ucred cr{}; socklen_t l = sizeof cr;
            if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &l) || cr.uid != AID_GPS_) { ALOGE("refused a connection of uid %d", cr.uid); ::close(c); continue; }
            { std::lock_guard g(mu); fd = c; ready = false; }
            for (;;) { j3_msg m; ssize_t n = recv(c, &m, sizeof m, 0); if (n < 0 && errno == EINTR) continue; if (n <= 0) break; if (n >= 8) handle(m, n); }
            bool again; { std::lock_guard g(mu); fd = -1; ready = false; ::close(c); again = active; }
            ALOGW("GPS programs gone%s", again ? " while a position is wanted" : "");
            if (auto k = callback()) { k->gnssReleaseWakelockCb(); k->gnssStatusCb(S::ENGINE_OFF); }
        }
    }
    void watch() { for (;;) { sleep(20); std::lock_guard l(mu); if (active && fd < 0) ensure(); } } // brings the programs back, at most 5 starts per boot
    void halt() { std::lock_guard l(mu); if (active) { active = false; tx(M_STOP); } }
  public:
    void run() {
        death = ndk::ScopedAIBinder_DeathRecipient(AIBinder_DeathRecipient_new([](void* p) { ALOGW("Android's location service died"); auto g = static_cast<Gnss*>(p); g->halt(); std::lock_guard l(g->mu); g->cb = nullptr; }));
        std::thread([this] { loop(); }).detach(); std::thread([this] { watch(); }).detach();
    }
    ScopedAStatus setCallback(const shared_ptr<IGnssCallback>& c) override {
        if (!c) return bad();
        { std::lock_guard l(mu); cb = c; }
        AIBinder_linkToDeath(c->asBinder().get(), death.get(), this);
        c->gnssSetCapabilitiesCb(0); // plain positions; Android does the pauses between fixes itself
        IGnssCallback::GnssSystemInfo i; i.yearOfHw = 2015; i.name = "Exynos 7570 GNSS (J3)"; c->gnssSetSystemInfoCb(i); return ok();
    }
    ScopedAStatus close() override { halt(); std::lock_guard l(mu); cb = nullptr; sv = nmea = false; return ok(); }
    ScopedAStatus start() override { std::lock_guard l(mu); ALOGI("start"); active = true; if (ready) begin(); else ensure(); return ok(); }
    ScopedAStatus stop() override { ALOGI("stop"); halt(); return ok(); }
    ScopedAStatus injectTime(int64_t t, int64_t ref, int unc) override { std::lock_guard l(mu); tm = j3_time{t, ref, unc, 0}; tx(M_TIME, 0, &*tm, sizeof *tm); return ok(); }
    ScopedAStatus injectLocation(const GnssLocation& g) override { std::lock_guard l(mu); pos = j3_pos{g.latitudeDegrees, g.longitudeDegrees, (float)g.horizontalAccuracyMeters, 0}; tx(M_LOCATION, 0, &*pos, sizeof *pos); return ok(); }
    ScopedAStatus injectBestLocation(const GnssLocation& g) override { return injectLocation(g); }
    ScopedAStatus deleteAidingData(GnssAidingData f) override { std::lock_guard l(mu); tm.reset(); pos.reset(); if (!tx(M_DELETE, (int)f)) deletePending |= (int)f; return ok(); }
    ScopedAStatus setPositionMode(const PositionModeOptions& o) override {
        std::lock_guard l(mu); mode = j3_mode{0 /* standalone */, (uint32_t)o.recurrence, (uint32_t)std::max(o.minIntervalMs, 1000), (uint32_t)std::max(o.preferredAccuracyMeters, 0), (uint32_t)std::max(o.preferredTimeMs, 0), 0};
        tx(M_MODE, 0, &mode, sizeof mode); return ok();
    }
    ScopedAStatus startSvStatus() override { std::lock_guard l(mu); sv = true; return ok(); }
    ScopedAStatus stopSvStatus() override { std::lock_guard l(mu); sv = false; return ok(); }
    ScopedAStatus startNmea() override { std::lock_guard l(mu); nmea = true; return ok(); }
    ScopedAStatus stopNmea() override { std::lock_guard l(mu); nmea = false; return ok(); }
    ScopedAStatus getExtensionGnssConfiguration(shared_ptr<IGnssConfiguration>* o) override { *o = conf; return ok(); }
    ScopedAStatus getExtensionPsds(shared_ptr<IGnssPsds>*) override { return none(); }
    ScopedAStatus getExtensionGnssMeasurement(shared_ptr<IGnssMeasurementInterface>*) override { return none(); }
    ScopedAStatus getExtensionGnssPowerIndication(shared_ptr<IGnssPowerIndication>*) override { return none(); }
    ScopedAStatus getExtensionGnssBatching(shared_ptr<IGnssBatching>*) override { return none(); }
    ScopedAStatus getExtensionGnssGeofence(shared_ptr<IGnssGeofence>*) override { return none(); }
    ScopedAStatus getExtensionGnssNavigationMessage(shared_ptr<IGnssNavigationMessageInterface>*) override { return none(); }
    ScopedAStatus getExtensionAGnss(shared_ptr<IAGnss>*) override { return none(); }
    ScopedAStatus getExtensionAGnssRil(shared_ptr<IAGnssRil>*) override { return none(); }
    ScopedAStatus getExtensionGnssDebug(shared_ptr<IGnssDebug>*) override { return none(); }
    ScopedAStatus getExtensionGnssVisibilityControl(shared_ptr<visibility_control::IGnssVisibilityControl>*) override { return none(); }
    ScopedAStatus getExtensionGnssAntennaInfo(shared_ptr<IGnssAntennaInfo>*) override { return none(); }
    ScopedAStatus getExtensionMeasurementCorrections(shared_ptr<measurement_corrections::IMeasurementCorrectionsInterface>*) override { return none(); }
    ScopedAStatus getExtensionGnssAssistanceInterface(shared_ptr<gnss_assistance::IGnssAssistanceInterface>*) override { return none(); }
};
}  // namespace aidl::android::hardware::gnss
#ifdef J3TEST
#include "test/service_test.inc"
#endif
int main(int ac, char** av) {
    using namespace aidl::android::hardware::gnss;
    ABinderProcess_setThreadPoolMaxThreadCount(2); ABinderProcess_startThreadPool(); auto g = ndk::SharedRefBase::make<Gnss>(); g->run();
#ifdef J3TEST
    secs = ac > 1 ? atoi(av[1]) : 0; return j3gnss_test(g);
#endif
    auto name = std::string(IGnss::descriptor) + "/default"; auto s = AServiceManager_addService(g->asBinder().get(), name.c_str());
    if (s != STATUS_OK) { ALOGE("could not register %s: %d", name.c_str(), s); return 1; }
    ALOGI("%s registered", name.c_str()); ABinderProcess_joinThreadPool(); return 1;
}
