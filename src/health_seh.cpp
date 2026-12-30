// LineageOS's Samsung health service plus the binder extension One UI's BatteryService insists on
// (vendor.samsung.hardware.health.ISehHealth; 1 registerCallback, 2 unregisterCallback, 3 update, 4 sehWriteEnableToParam).
// Call 4 would write the PARAM partition: it is acknowledged and ignored on purpose.
#include <aidl/android/hardware/health/HealthInfo.h>
#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_parcel_utils.h>
#include <android/binder_stability.h>
#include <health-impl/Health.h>
#include <health/utils.h>
#include <unistd.h>
#include <vector>

using aidl::android::hardware::health::HalHealthLoop;
using aidl::android::hardware::health::Health;
using aidl::android::hardware::health::HealthInfo;

class SehHealth;
static SehHealth* gHealth;
static void* noCreate(void* a) { return a; }
static void noDestroy(void*) {}
static binder_status_t cbTransact(AIBinder*, transaction_code_t, const AParcel*, AParcel*) { return STATUS_UNKNOWN_TRANSACTION; }
static binder_status_t extTransact(AIBinder*, transaction_code_t, const AParcel*, AParcel*);
static AIBinder_Class* cbClass() {
    static AIBinder_Class* c = AIBinder_Class_define("vendor.samsung.hardware.health.ISehHealthInfoCallback", noCreate, noDestroy, cbTransact);
    return c;
}
static AIBinder_Class* extClass() {
    static AIBinder_Class* c = AIBinder_Class_define("vendor.samsung.hardware.health.ISehHealth", noCreate, noDestroy, extTransact);
    return c;
}
static int32_t readInt(const char* p) {
    std::string s; int32_t v = 0;
    if (android::base::ReadFileToString(p, &s)) android::base::ParseInt(android::base::Trim(s), &v);
    return v;
}

class SehHealth : public Health {
  public:
    using Health::Health;
    void OnHealthInfoChanged(const HealthInfo& i) override {
        Health::OnHealthInfoChanged(i);
        std::vector<ndk::SpAIBinder> cbs;
        { std::lock_guard<std::mutex> l(lock_); cbs = cbs_; }
        for (auto& b : cbs) if (send(b.get(), i) == STATUS_DEAD_OBJECT) remove(b);
    }
    void add(const ndk::SpAIBinder& b) { remove(b); std::lock_guard<std::mutex> l(lock_); cbs_.push_back(b); }
    void remove(const ndk::SpAIBinder& b) { std::lock_guard<std::mutex> l(lock_); std::erase_if(cbs_, [&](auto& x) { return x == b; }); }

  private:
    static binder_status_t send(AIBinder* b, const HealthInfo& i) {
        AParcel* in = nullptr; AParcel* out = nullptr;
        binder_status_t r = AIBinder_prepareTransaction(b, &in);
        if (r != STATUS_OK) return r;
        int32_t start = AParcel_getDataPosition(in);
        (void)start;
        AParcel_writeInt32(in, 1);  // non-null parcelable
        int32_t p = AParcel_getDataPosition(in);
        AParcel_writeInt32(in, 0);  // size, filled in below
        ndk::AParcel_writeParcelable(in, i);                                   // aospHealthInfo
        AParcel_writeInt32(in, i.batteryCurrentMicroamps / 1000);              // batteryCurrentNow
        AParcel_writeInt32(in, readInt("/sys/class/power_supply/battery/online"));  // batteryOnline
        AParcel_writeInt32(in, 0);                                             // batteryChargeType
        AParcel_writeBool(in, false);                                          // batteryPowerSharingOnline
        AParcel_writeBool(in, false);                                          // chargerPogoOnline
        AParcel_writeInt32(in, 0);                                             // batteryHighVoltageCharger
        AParcel_writeInt32(in, 0);                                             // batteryEvent
        AParcel_writeInt32(in, 0);                                             // batteryCurrentEvent
        AParcel_writeBool(in, false);                                          // chargerOtgOnline
        AParcel_writeInt32(in, 0);                                             // wirelessPowerSharingTxEvent
        int32_t e = AParcel_getDataPosition(in);
        AParcel_setDataPosition(in, p); AParcel_writeInt32(in, e - p); AParcel_setDataPosition(in, e);
        r = AIBinder_transact(b, FIRST_CALL_TRANSACTION, &in, &out, FLAG_ONEWAY);
        AParcel_delete(out);
        if (r != STATUS_OK) LOG(WARNING) << "seh callback: " << r;
        return r;
    }
    std::mutex lock_;
    std::vector<ndk::SpAIBinder> cbs_;
};

static binder_status_t extTransact(AIBinder*, transaction_code_t code, const AParcel* in, AParcel* out) {
    switch (code) {
        case 1: case 2: {
            ndk::SpAIBinder b;
            if (binder_status_t r = AParcel_readStrongBinder(in, b.getR()); r != STATUS_OK) return r;
            if (!b.get() || !AIBinder_associateClass(b.get(), cbClass())) return STATUS_BAD_TYPE;
            if (code == 1) gHealth->add(b); else gHealth->remove(b);
            break;
        }
        case 3: gHealth->update(); break;
        case 4: LOG(INFO) << "sehWriteEnableToParam ignored"; break;
        default: return STATUS_UNKNOWN_TRANSACTION;
    }
    ndk::ScopedAStatus ok = ndk::ScopedAStatus::ok();
    return AParcel_writeStatusHeader(out, ok.get());
}

int main(int argc, char** argv) {
    // power-off charging: unchanged LineageOS program
    if (argc >= 2) { execv("/vendor/bin/hw/android.hardware.health-service.samsung.orig", argv); return 1; }
    android::base::InitLogging(argv);
    auto config = std::make_unique<healthd_config>();
    ::android::hardware::health::InitHealthdConfig(config.get());
    auto binder = ndk::SharedRefBase::make<SehHealth>("default", std::move(config));
    gHealth = binder.get();
    static ndk::SpAIBinder ext(AIBinder_new(extClass(), nullptr));
    AIBinder_markVintfStability(ext.get());
    ndk::SpAIBinder self = binder->asBinder();
    CHECK_EQ(STATUS_OK, AIBinder_setExtension(self.get(), ext.get()));
    LOG(INFO) << "Starting health HAL with the One UI extension.";
    auto loop = std::make_shared<HalHealthLoop>(binder, binder);
    return loop->StartLoop();
}
