// fake_radio: a pretend radio@1.2 HAL (HIDL, "slot1") for the emulator: SIM of the test network 001/01, registered on LTE, calls and SMS that work on paper.
// Never part of an image for the phone. SIGUSR1 = incoming call, SIGUSR2 = incoming SMS.
#include <android-base/logging.h>
#include <android/hardware/radio/1.2/IRadio.h>
#include <android/hardware/radio/1.2/IRadioIndication.h>
#include <android/hardware/radio/1.2/IRadioResponse.h>
#include <hidl/HidlTransportSupport.h>
#include <signal.h>
#include <unistd.h>
#include <map>
#include <mutex>
#include <thread>
using namespace android; using namespace android::hardware; using namespace android::hardware::radio;
using android::hardware::radio::V1_0::RadioResponseInfo; using E = V1_0::RadioError; using I = V1_0::RadioIndicationType;

struct Fake : V1_2::IRadio {
    std::mutex m; sp<V1_2::IRadioResponse> mR; sp<V1_2::IRadioIndication> mI; bool on = false; std::vector<V1_2::Call> calls; int msg = 0;
    sp<V1_2::IRadioResponse> r() { std::lock_guard<std::mutex> l(m); return mR; }
    sp<V1_2::IRadioIndication> i() { std::lock_guard<std::mutex> l(m); return mI; }
    static RadioResponseInfo info(int32_t s, E e = E::NONE) { return {V1_0::RadioResponseType::SOLICITED, s, e}; }
    V1_2::CellIdentityLte cell() { V1_2::CellIdentityLte c; c.base = {"001", "01", 1234, 7, 42, 1300}; c.operatorNames = {"Fake network", "Fake"}; c.bandwidth = 10000; return c; }
    V1_2::CellIdentity cellId() { V1_2::CellIdentity c; c.cellInfoType = V1_0::CellInfoType::LTE; c.cellIdentityLte = {cell()}; return c; }
    V1_2::SignalStrength signalNow() {
        V1_2::SignalStrength s{}; const uint32_t X = INT_MAX; s.gsm = {99, 99, 0}; s.cdma = {X, X}; s.evdo = {X, X, X}; s.lte = {25, 95, 9, 100, 10, X}; s.tdScdma.rscp = X; s.wcdma.base = {99, 99}; s.wcdma.rscp = 255; s.wcdma.ecno = 255; return s; }
    void callsChanged() { if (auto p = i()) p->callStateChanged(I::UNSOLICITED); }
    void incoming() { { std::lock_guard<std::mutex> l(m); V1_2::Call c{}; c.base.state = V1_0::CallState::INCOMING; c.base.index = 1; c.base.toa = 145; c.base.isMT = true; c.base.isVoice = true; c.base.number = "+15555550100"; calls = {c}; }
        callsChanged(); if (auto p = i()) p->callRing(I::UNSOLICITED, true, {}); }
    void sms() { static const char* pdu = "00040B915155555510F0000062213280000000" "05E8329BFD06"; hidl_vec<uint8_t> v(strlen(pdu) / 2); for (size_t k = 0; k < v.size(); k++) { unsigned b; sscanf(pdu + 2 * k, "%2x", &b); v[k] = b; } if (auto p = i()) p->newSms(I::UNSOLICITED_ACK_EXP, v); }
//@@OWN
    Return<void> setResponseFunctions(const sp<V1_0::IRadioResponse>& a, const sp<V1_0::IRadioIndication>& b) override {
        { std::lock_guard<std::mutex> l(m); mR = V1_2::IRadioResponse::castFrom(a).withDefault(nullptr); mI = V1_2::IRadioIndication::castFrom(b).withDefault(nullptr); }
        LOG(INFO) << "client connected, 1.2: " << (r() != nullptr) << (i() != nullptr);
        if (auto p = i()) { p->rilConnected(I::UNSOLICITED); p->radioStateChanged(I::UNSOLICITED, on ? V1_0::RadioState::ON : V1_0::RadioState::OFF); } return Void(); }
    Return<void> setRadioPower(int32_t s, bool x) override { LOG(INFO) << "radio power " << x; on = x; if (auto p = r()) p->setRadioPowerResponse(info(s));
        if (auto p = i()) { p->radioStateChanged(I::UNSOLICITED, x ? V1_0::RadioState::ON : V1_0::RadioState::OFF); p->simStatusChanged(I::UNSOLICITED); p->networkStateChanged(I::UNSOLICITED); if (x) p->currentSignalStrength_1_2(I::UNSOLICITED, signalNow()); } return Void(); }
    Return<void> getIccCardStatus(int32_t s) override { LOG(INFO) << "getIccCardStatus"; V1_2::CardStatus c{}; c.base.cardState = V1_0::CardState::PRESENT; c.base.universalPinState = V1_0::PinState::DISABLED; c.base.gsmUmtsSubscriptionAppIndex = 0; c.base.cdmaSubscriptionAppIndex = -1; c.base.imsSubscriptionAppIndex = -1;
        V1_0::AppStatus a{}; a.appType = V1_0::AppType::USIM; a.appState = V1_0::AppState::READY; a.persoSubstate = V1_0::PersoSubstate::READY; a.aidPtr = "A0000000871002FF33FFFF8901010000"; a.appLabelPtr = "USIM"; a.pin1 = V1_0::PinState::DISABLED; a.pin2 = V1_0::PinState::DISABLED;
        c.base.applications = {a}; c.physicalSlotId = 0; c.atr = "3B9F96801FC78031A073BE21136743200718000001A5"; c.iccid = "89001010000000000019"; if (auto p = r()) p->getIccCardStatusResponse_1_2(info(s), c); return Void(); }
    Return<void> iccIOForApp(int32_t s, const V1_0::IccIo& q) override {
        static const std::map<int, std::pair<int, std::string>> files = {{0x2FE2, {0, "98000101000000000091"}}, {0x6FAD, {0, "00000002"}}, {0x6F46, {0, "0146616B652053494DFFFFFFFFFFFFFFFF"}}, {0x6F40, {24, "FFFFFFFFFFFFFFFFFFFF07915155555510F1FFFFFFFFFFFF"}}, {0x6F38, {0, "FFFFFFFFFFFFFFFFFF"}}};
        V1_0::IccIoResult o{0x6A, 0x82, ""}; auto f = files.find(q.fileId);
        if (f != files.end()) { int rec = f->second.first, n = f->second.second.size() / 2; char h[40]; o.sw1 = 0x90; o.sw2 = 0;
            if (q.command == 0xC0) { snprintf(h, sizeof h, "0000%04X%04X040000000001%02X%02X", n, q.fileId, rec ? 1 : 0, rec); o.simResponse = std::string(h); } else o.simResponse = f->second.second; }
        LOG(INFO) << "iccIO " << std::hex << q.command << " file " << q.fileId << " -> " << o.sw1; if (auto p = r()) p->iccIOForAppResponse(info(s), o); return Void(); }
    Return<void> getImsiForApp(int32_t s, const hidl_string&) override { if (auto p = r()) p->getIMSIForAppResponse(info(s), "001010000000001"); return Void(); }
    Return<void> getOperator(int32_t s) override { if (auto p = r()) p->getOperatorResponse(info(s), "Fake network", "Fake", "00101"); return Void(); }
    Return<void> getVoiceRegistrationState(int32_t s) override { V1_2::VoiceRegStateResult v{}; v.regState = on ? V1_0::RegState::REG_HOME : V1_0::RegState::NOT_REG_MT_NOT_SEARCHING_OP; v.rat = 14; v.cellIdentity = cellId(); if (auto p = r()) p->getVoiceRegistrationStateResponse_1_2(info(s), v); return Void(); }
    Return<void> getDataRegistrationState(int32_t s) override { V1_2::DataRegStateResult v{}; v.regState = on ? V1_0::RegState::REG_HOME : V1_0::RegState::NOT_REG_MT_NOT_SEARCHING_OP; v.rat = 14; v.maxDataCalls = 4; v.cellIdentity = cellId(); if (auto p = r()) p->getDataRegistrationStateResponse_1_2(info(s), v); return Void(); }
    Return<void> getSignalStrength(int32_t s) override { if (auto p = r()) p->getSignalStrengthResponse_1_2(info(s), signalNow()); return Void(); }
    Return<void> getNetworkSelectionMode(int32_t s) override { if (auto p = r()) p->getNetworkSelectionModeResponse(info(s), false); return Void(); }
    Return<void> getPreferredNetworkType(int32_t s) override { if (auto p = r()) p->getPreferredNetworkTypeResponse(info(s), V1_0::PreferredNetworkType::LTE_GSM_WCDMA); return Void(); }
    Return<void> getVoiceRadioTechnology(int32_t s) override { if (auto p = r()) p->getVoiceRadioTechnologyResponse(info(s), V1_0::RadioTechnology::LTE); return Void(); }
    Return<void> getDeviceIdentity(int32_t s) override { if (auto p = r()) p->getDeviceIdentityResponse(info(s), "004999010640000", "01", "", ""); return Void(); }
    Return<void> getBasebandVersion(int32_t s) override { if (auto p = r()) p->getBasebandVersionResponse(info(s), "FAKE-J3-RADIO"); return Void(); }
    Return<void> getRadioCapability(int32_t s) override { V1_0::RadioCapability c{}; c.phase = V1_0::RadioCapabilityPhase::CONFIGURED; c.raf = 0x4 | 0x2 | 0x8 | 0x200 | 0x400 | 0x800 | 0x4000 | 0x8000 | 0x10000; c.logicalModemUuid = "modem0"; if (auto p = r()) p->getRadioCapabilityResponse(info(s), c); return Void(); }
    Return<void> getHardwareConfig(int32_t s) override { if (auto p = r()) p->getHardwareConfigResponse(info(s), {}); return Void(); }
    Return<void> getCellInfoList(int32_t s) override { V1_2::CellInfo c{}; c.cellInfoType = V1_0::CellInfoType::LTE; c.registered = true; c.connectionStatus = V1_2::CellConnectionStatus::PRIMARY_SERVING; V1_2::CellInfoLte l{}; l.cellIdentityLte = cell(); l.signalStrengthLte = signalNow().lte; c.lte = {l}; if (auto p = r()) p->getCellInfoListResponse_1_2(info(s), {c}); return Void(); }
    Return<void> getSmscAddress(int32_t s) override { if (auto p = r()) p->getSmscAddressResponse(info(s), "\"+15555550199\",145"); return Void(); }
    Return<void> getDataCallList(int32_t s) override { if (auto p = r()) p->getDataCallListResponse(info(s), {}); return Void(); }
    Return<void> setupDataCall_1_2(int32_t s, V1_2::AccessNetwork, const V1_0::DataProfileInfo& d, bool, bool, bool, V1_2::DataRequestReason, const hidl_vec<hidl_string>&, const hidl_vec<hidl_string>&) override {
        LOG(INFO) << "setupDataCall " << d.apn; V1_0::SetupDataCallResult o{}; o.status = V1_0::DataCallFailCause::NONE; o.suggestedRetryTime = -1; o.cid = 1; o.active = 2; o.type = "IP"; o.ifname = "rmnet0"; o.addresses = "10.9.0.2/24"; o.dnses = "10.9.0.1"; o.gateways = "10.9.0.1"; o.mtu = 1400; if (auto p = r()) p->setupDataCallResponse(info(s), o); return Void(); }
    Return<void> sendSms(int32_t s, const V1_0::GsmSmsMessage&) override { LOG(INFO) << "sendSms"; if (auto p = r()) p->sendSmsResponse(info(s), {++msg, "", 0}); return Void(); }
    Return<void> sendSMSExpectMore(int32_t s, const V1_0::GsmSmsMessage&) override { if (auto p = r()) p->sendSMSExpectMoreResponse(info(s), {++msg, "", 0}); return Void(); }
    Return<void> getCurrentCalls(int32_t s) override { std::vector<V1_2::Call> c; bool more = false; { std::lock_guard<std::mutex> l(m); c = calls; for (auto& x : calls) { if (x.base.state == V1_0::CallState::DIALING) x.base.state = V1_0::CallState::ALERTING, more = true; else if (x.base.state == V1_0::CallState::ALERTING) x.base.state = V1_0::CallState::ACTIVE, more = true; } }
        if (auto p = r()) p->getCurrentCallsResponse_1_2(info(s), c); if (more) std::thread([this] { sleep(2); callsChanged(); }).detach(); return Void(); }
    Return<void> dial(int32_t s, const V1_0::Dial& d) override { LOG(INFO) << "dial"; { std::lock_guard<std::mutex> l(m); V1_2::Call c{}; c.base.state = V1_0::CallState::DIALING; c.base.index = 1; c.base.toa = 129; c.base.isVoice = true; c.base.number = d.address; calls = {c}; } if (auto p = r()) p->dialResponse(info(s)); callsChanged(); return Void(); }
    Return<void> acceptCall(int32_t s) override { { std::lock_guard<std::mutex> l(m); for (auto& x : calls) x.base.state = V1_0::CallState::ACTIVE; } if (auto p = r()) p->acceptCallResponse(info(s)); callsChanged(); return Void(); }
    Return<void> hangup(int32_t s, int32_t) override { { std::lock_guard<std::mutex> l(m); calls.clear(); } if (auto p = r()) p->hangupConnectionResponse(info(s)); callsChanged(); return Void(); }
    Return<void> hangupForegroundResumeBackground(int32_t s) override { { std::lock_guard<std::mutex> l(m); calls.clear(); } if (auto p = r()) p->hangupForegroundResumeBackgroundResponse(info(s)); callsChanged(); return Void(); }
    Return<void> hangupWaitingOrBackground(int32_t s) override { { std::lock_guard<std::mutex> l(m); calls.clear(); } if (auto p = r()) p->hangupWaitingOrBackgroundResponse(info(s)); callsChanged(); return Void(); }
    Return<void> rejectCall(int32_t s) override { { std::lock_guard<std::mutex> l(m); calls.clear(); } if (auto p = r()) p->rejectCallResponse(info(s)); callsChanged(); return Void(); }
    Return<void> getLastCallFailCause(int32_t s) override { if (auto p = r()) p->getLastCallFailCauseResponse(info(s), {V1_0::LastCallFailCause::NORMAL, ""}); return Void(); }
    Return<void> getMute(int32_t s) override { if (auto p = r()) p->getMuteResponse(info(s), false); return Void(); }
    Return<void> getClir(int32_t s) override { if (auto p = r()) p->getClirResponse(info(s), 0, 1); return Void(); }
//@@OWN
#include "fake_gen.inc"
};

int main() {
    base::InitLogging(nullptr, base::LogdLogger(base::RADIO)); base::SetDefaultTag("fakeradio"); base::SetMinimumLogSeverity(base::DEBUG);
    sigset_t s; sigemptyset(&s); sigaddset(&s, SIGUSR1); sigaddset(&s, SIGUSR2); sigprocmask(SIG_BLOCK, &s, nullptr);
    hardware::configureRpcThreadpool(2, false); sp<Fake> f = new Fake; const auto st = f->registerAsService("slot1"); LOG(INFO) << "registered: " << st; if (st != OK) return 1;
    for (int n; !sigwait(&s, &n);) { if (n == SIGUSR1) f->incoming(); else f->sms(); } return 0;
}
