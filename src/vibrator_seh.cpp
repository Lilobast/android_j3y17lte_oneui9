// LineageOS's legacy vibrator service plus the binder extension One UI's vibrator service insists on
// (vendor.samsung.hardware.vibrator.ISehVibrator). The J3 has a plain on/off motor: every supportsX() answers "no",
// and the calls that would play a pattern give one short pulse.
#include "Vibrator.h"
#include <android-base/logging.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_manager.h>
#include <android/binder_parcel_utils.h>
#include <android/binder_process.h>
#include <android/binder_stability.h>
#include <hardware/hardware.h>
#include <hardware/vibrator.h>
using ::aidl::android::hardware::vibrator::Vibrator;
// LineageOS's class uses a null pointer when no motor is found, and that crash takes Android's main process with it.
struct SafeVibrator : Vibrator {
    bool motor = false;
    SafeVibrator() {
        const hw_module_t* m = nullptr;
        vibrator_device_t* d = nullptr;
        if (hw_get_module(VIBRATOR_HARDWARE_MODULE_ID, &m) == 0 && vibrator_open(m, &d) == 0) motor = true;
        LOG(INFO) << "motor " << (motor ? "found" : "missing, calls do nothing");
    }
    ndk::ScopedAStatus on(int32_t ms, const std::shared_ptr<::aidl::android::hardware::vibrator::IVibratorCallback>& cb) override {
        return motor ? Vibrator::on(ms, cb) : ndk::ScopedAStatus::ok();
    }
    ndk::ScopedAStatus off() override { return motor ? Vibrator::off() : ndk::ScopedAStatus::ok(); }
};
static std::shared_ptr<Vibrator> gVib;
static void* noCreate(void* a) { return a; }
static void noDestroy(void*) {}
static binder_status_t extTransact(AIBinder*, transaction_code_t code, const AParcel*, AParcel* out) {
    constexpr int kPulseMs = 40;
    ndk::ScopedAStatus ok = ndk::ScopedAStatus::ok();
    int32_t ret = 0;  // false / 0 / empty list; harmless extra bytes for calls without a result
    switch (code) {
        case 13: case 14: case 16: case 17: case 21: case 22: case 27:  // performX
            gVib->on(kPulseMs, nullptr);
            if (code == 16) ret = kPulseMs;  // perform() returns the duration
            break;
        case 1 ... 12: case 15: case 18: case 19: case 20: case 23: case 24: case 25: case 26: break;
        case 16777215: ret = 5; break;  // interface version
        default: return STATUS_UNKNOWN_TRANSACTION;
    }
    LOG(INFO) << "seh vibrator call " << code;
    if (binder_status_t r = AParcel_writeStatusHeader(out, ok.get()); r != STATUS_OK) return r;
    return AParcel_writeInt32(out, ret);
}
int main(int, char** argv) {
    android::base::InitLogging(argv);
    ABinderProcess_setThreadPoolMaxThreadCount(0);
    gVib = ndk::SharedRefBase::make<SafeVibrator>();
    AIBinder_Class* c = AIBinder_Class_define("vendor.samsung.hardware.vibrator.ISehVibrator", noCreate, noDestroy, extTransact);
    static ndk::SpAIBinder ext(AIBinder_new(c, nullptr));
    AIBinder_markVintfStability(ext.get());
    ndk::SpAIBinder self = gVib->asBinder();
    CHECK_EQ(STATUS_OK, AIBinder_setExtension(self.get(), ext.get()));
    const std::string instance = std::string() + Vibrator::descriptor + "/default";
    CHECK_EQ(STATUS_OK, AServiceManager_addService(self.get(), instance.c_str()));
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;
}
