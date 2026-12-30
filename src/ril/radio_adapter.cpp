// radio_adapter: One UI 9's radio interfaces (AIDL android.hardware.radio.* v5) in front of the J3's Android 9 radio HAL (HIDL radio@1.2).
// Built from AOSP's libradiocompat + the LineageOS 24 session's 1.2 adapter (radio12-adapter.h, hidl12.h); this file adds IRadioConfig, which the
// old blob does not have, and waits for the blob. Started by hand only (vendor.j3.ril), exits when the blob dies; nothing restarts it.
#include "hidl-utils.h"
#include <aidl/android/hardware/radio/config/BnRadioConfig.h>
#include <android-base/logging.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <hidl/HidlTransportSupport.h>
#include <libradiocompat/CallbackManager.h>
#include <libradiocompat/RadioData.h>
#include <libradiocompat/RadioMessaging.h>
#include <libradiocompat/RadioModem.h>
#include <libradiocompat/RadioNetwork.h>
#include <libradiocompat/RadioSim.h>
#include <libradiocompat/RadioVoice.h>
#include <libradiocompat/hidl12.h>
#include "radio12-adapter.h"
#include "radio_seh_publish.h"
#include <android-base/properties.h>
#include <unistd.h>

namespace android::hardware::radio::service {
using namespace std::string_literals;
using ndk::ScopedAStatus;
namespace ar = ::aidl::android::hardware::radio;
namespace ac = ::aidl::android::hardware::radio::config;

static int gSlots = 1; // 2 only on phones with two SIM slots (vendor.j3.simcount, set by j3ril-early.sh)
// "Slot status" is answered with "not supported": the framework then uses the card status of IRadioSim.
class Config : public ac::BnRadioConfig {
    std::mutex mM; std::shared_ptr<ac::IRadioConfigResponse> mR; std::shared_ptr<ac::IRadioConfigIndication> mI;
    std::shared_ptr<ac::IRadioConfigResponse> r() { std::lock_guard<std::mutex> l(mM); return mR; }
    static ar::RadioResponseInfo in(int s, ar::RadioError e) { return {.type = ar::RadioResponseType::SOLICITED, .serial = s, .error = e}; }
    static ar::RadioResponseInfo good(int s) { return in(s, ar::RadioError::NONE); }
    static ar::RadioResponseInfo no(int s) { return in(s, ar::RadioError::REQUEST_NOT_SUPPORTED); }
#define ANSWER(call) { LOG(DEBUG) << __func__ << ' ' << s; if (auto p = r()) p->call; return ScopedAStatus::ok(); }
  public:
    ScopedAStatus setResponseFunctions(const std::shared_ptr<ac::IRadioConfigResponse>& a, const std::shared_ptr<ac::IRadioConfigIndication>& b) override {
        std::lock_guard<std::mutex> l(mM); mR = a; mI = b; return ScopedAStatus::ok(); }
    ScopedAStatus getHalDeviceCapabilities(int32_t s) override ANSWER(getHalDeviceCapabilitiesResponse(good(s), false))
    ScopedAStatus getNumOfLiveModems(int32_t s) override ANSWER(getNumOfLiveModemsResponse(good(s), gSlots))
    ScopedAStatus getPhoneCapability(int32_t s) override ANSWER(getPhoneCapabilityResponse(good(s), {.maxActiveData = 1, .maxActiveInternetData = 1, .isInternetLingeringSupported = false, .logicalModemIds = gSlots == 2 ? std::vector<uint8_t>{0, 1} : std::vector<uint8_t>{0}, .maxActiveVoice = 1}))
    ScopedAStatus getSimSlotsStatus(int32_t s) override ANSWER(getSimSlotsStatusResponse(no(s), {}))
    ScopedAStatus setNumOfLiveModems(int32_t s, int8_t n) override ANSWER(setNumOfLiveModemsResponse(n == gSlots ? good(s) : no(s)))
    ScopedAStatus setPreferredDataModem(int32_t s, int8_t) override ANSWER(setPreferredDataModemResponse(good(s)))
    ScopedAStatus setSimSlotsMapping(int32_t s, const std::vector<ac::SlotPortMapping>&) override ANSWER(setSimSlotsMappingResponse(good(s)))
    ScopedAStatus getSimultaneousCallingSupport(int32_t s) override ANSWER(getSimultaneousCallingSupportResponse(no(s), {}))
    ScopedAStatus getSimTypeInfo(int32_t s) override ANSWER(getSimTypeInfoResponse(no(s), {}))
    ScopedAStatus setSimType(int32_t s, const std::vector<ac::SimType>&) override ANSWER(setSimTypeResponse(no(s)))
    ScopedAStatus rebootModem(int32_t s) override ANSWER(rebootModemResponse(no(s)))
};

static std::vector<std::shared_ptr<ndk::ICInterface>> gHals;
static void publish(const std::shared_ptr<ndk::ICInterface>& hal, const std::string& name) {
    const auto st = AServiceManager_addService(hal->asBinder().get(), name.c_str());
    if (st != STATUS_OK) LOG(ERROR) << "can't publish " << name << ": " << st; else LOG(INFO) << "published " << name;
    gHals.push_back(hal);
}

// Samsung's rild ends once by itself on a new installation; j3ril starts both again. No crash report for that.
struct RildGone : hardware::hidl_death_recipient {
    void serviceDied(uint64_t, const wp<hidl::base::V1_0::IBase>&) override { LOG(WARNING) << "rild has ended, ending too"; _exit(0); }
};

static bool serve(const std::string& n) {
    sp<V1_2::IRadio> hal;
    for (int i = 0; i < 120 && !hal; i++) { hal = V1_2::IRadio::tryGetService(n); if (!hal) { if (i % 10 == 0) LOG(INFO) << "waiting for radio@1.2 " << n; sleep(1); } }
    if (!hal) { LOG(ERROR) << "no radio@1.2 HAL " << n << " after 2 minutes"; return false; }
    if (n == "slot1") { static const auto gone = sp<RildGone>::make(); hal->linkToDeath(gone, 0); }
    sp<V1_5::IRadio> radio = sp<Radio12>::make(hal);
    auto ctx = std::make_shared<compat::DriverContext>(); auto cm = std::make_shared<compat::CallbackManager>(ctx, radio);
    const auto slot = "/" + n;
    publish(ndk::SharedRefBase::make<compat::RadioData>(ctx, radio, cm), compat::RadioData::descriptor + slot);
    publish(ndk::SharedRefBase::make<compat::RadioMessaging>(ctx, radio, cm), compat::RadioMessaging::descriptor + slot);
    publish(ndk::SharedRefBase::make<compat::RadioModem>(ctx, radio, cm), compat::RadioModem::descriptor + slot);
    publish(ndk::SharedRefBase::make<compat::RadioNetwork>(ctx, radio, cm), compat::RadioNetwork::descriptor + slot);
    publish(ndk::SharedRefBase::make<compat::RadioSim>(ctx, radio, cm), compat::RadioSim::descriptor + slot);
    publish(ndk::SharedRefBase::make<compat::RadioVoice>(ctx, radio, cm), compat::RadioVoice::descriptor + slot);
    for (const auto& [hal2, name] : j3seh::services(radio)) publish(hal2, name + slot);
    LOG(INFO) << n << " ready"; return true;
}

static int main() {
    base::InitLogging(nullptr, base::LogdLogger(base::RADIO)); base::SetDefaultTag("j3radio"); base::SetMinimumLogSeverity(base::DEBUG);
    ABinderProcess_setThreadPoolMaxThreadCount(2); ABinderProcess_startThreadPool(); hardware::configureRpcThreadpool(2, false);
    gSlots = base::GetProperty("vendor.j3.simcount", "1") == "2" ? 2 : 1;
    publish(ndk::SharedRefBase::make<Config>(), Config::descriptor + "/default"s);
    if (!serve("slot1")) return 1;
    if (gSlots == 2) serve("slot2");
    ABinderProcess_joinThreadPool(); return 1;
}
}  // namespace android::hardware::radio::service

int main() { return android::hardware::radio::service::main(); }
