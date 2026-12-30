// radio_seh.cpp: see radio_seh.h
#include "radio_seh.h"
#include "radio_seh_publish.h"
#include <aidl/vendor/samsung/hardware/radio/data/BnSehRadioData.h>
#include <aidl/vendor/samsung/hardware/radio/messaging/BnSehRadioMessaging.h>
#include <aidl/vendor/samsung/hardware/radio/network/BnSehRadioNetwork.h>
#include <aidl/vendor/samsung/hardware/radio/sim/BnSehRadioSim.h>
#include <android-base/logging.h>
namespace j3seh {
namespace sr = ::aidl::vendor::samsung::hardware::radio;
using ndk::ScopedAStatus; using Info = sr::SehRadioResponseInfo; using S = std::optional<std::string>; using B = std::optional<std::vector<uint8_t>>;
namespace h10 = ::android::hardware::radio::V1_0;
static android::sp<android::hardware::radio::V1_5::IRadio> gHal;
static Serials gCard, gPower, gSms, gSmsMore, gWrite, gNets;
static Info in(int32_t s, int32_t e) { Info i; i.type = 0; i.serial = s; i.error = e; return i; }
static Info good(int32_t s) { return in(s, 0); }
static Info no(int32_t s) { return in(s, 6); }     // REQUEST_NOT_SUPPORTED
static Info off(int32_t s) { return in(s, 1); }    // RADIO_NOT_AVAILABLE
static Info info(const ar::RadioResponseInfo& i) { return in(i.serial, static_cast<int32_t>(i.error)); }

template <class R, class I> struct Client {
    std::mutex m; std::shared_ptr<R> r; std::shared_ptr<I> i;
    ScopedAStatus set(const std::shared_ptr<R>& a, const std::shared_ptr<I>& b) { std::lock_guard<std::mutex> l(m); r = a; i = b; return ScopedAStatus::ok(); }
    std::shared_ptr<R> get() { std::lock_guard<std::mutex> l(m); return r; }
};
static Client<sr::sim::ISehRadioSimResponse, sr::sim::ISehRadioSimIndication> gSim;
static Client<sr::messaging::ISehRadioMessagingResponse, sr::messaging::ISehRadioMessagingIndication> gMsg;
static Client<sr::network::ISehRadioNetworkResponse, sr::network::ISehRadioNetworkIndication> gNet;
static Client<sr::data::ISehRadioDataResponse, sr::data::ISehRadioDataIndication> gData;
#define A(c, call) { LOG(DEBUG) << "seh " << __func__ << ' ' << s; if (auto p = c.get()) p->call; return ScopedAStatus::ok(); }
// passes a request on to the HIDL radio; if that is gone, answers itself
#define PASS(set, hidl, c, fail) { LOG(DEBUG) << "seh " << __func__ << ' ' << s; set.add(s); if (!gHal->hidl.isOk() && set.take(s)) if (auto p = c.get()) p->fail; return ScopedAStatus::ok(); }

struct Sim : sr::sim::BnSehRadioSim {
    ScopedAStatus setResponseFunctions(const std::shared_ptr<sr::sim::ISehRadioSimResponse>& a, const std::shared_ptr<sr::sim::ISehRadioSimIndication>& b) override { return gSim.set(a, b); }
    ScopedAStatus getIccCardStatus(int32_t s) override PASS(gCard, getIccCardStatus(s), gSim, getIccCardStatusResponse(off(s), {}))
    ScopedAStatus setSimOnOff(int32_t s, int32_t mode) override { if (mode != 0 && mode != 1) A(gSim, setSimOnOffResponse(no(s))) PASS(gPower, setSimCardPower_1_1(s, android::hardware::radio::V1_1::CardPowerState(mode)), gSim, setSimOnOffResponse(off(s))) }
    ScopedAStatus setSimInitEvent(int32_t s) override A(gSim, setSimInitEventResponse(good(s)))
    ScopedAStatus supplyNetworkDepersonalization(int32_t s, const S&, int32_t) override A(gSim, supplyNetworkDepersonalizationResponse(no(s), -1))
    ScopedAStatus getPhonebookStorageInfo(int32_t s, int32_t) override A(gSim, getPhonebookStorageInfoResponse(no(s), {}))
    ScopedAStatus getUsimPhonebookCapability(int32_t s) override A(gSim, getUsimPhonebookCapabilityResponse(no(s), {}))
    ScopedAStatus getSimLockInfo(int32_t s, int32_t, int32_t) override A(gSim, getSimLockInfoResponse(no(s), {}))
    ScopedAStatus supplyIccPersonalization(int32_t s, const S&) override A(gSim, supplyIccPersonalizationResponse(no(s)))
    ScopedAStatus changeIccPersonalization(int32_t s, const S&, const S&) override A(gSim, changeIccPersonalizationResponse(no(s)))
    ScopedAStatus getPhonebookEntry(int32_t s, int32_t, int32_t) override A(gSim, getPhonebookEntryResponse(no(s), {}))
    ScopedAStatus accessPhonebookEntry(int32_t s, int32_t, int32_t, int32_t, const sr::sim::SehAdnRecord&, const S&) override A(gSim, accessPhonebookEntryResponse(no(s), -1))
    ScopedAStatus getAtr(int32_t s) override A(gSim, getAtrResponse(no(s), ""))
};
bool onGetIccCardStatus(const ar::RadioResponseInfo& i, const ar::sim::CardStatus& c) {
    if (!gCard.take(i.serial)) return false;
    sr::sim::SehCardStatus o; o.cardState = c.cardState; o.universalPinState = static_cast<int32_t>(c.universalPinState); o.gsmUmtsSubscriptionAppIndex = c.gsmUmtsSubscriptionAppIndex;
    o.cdmaSubscriptionAppIndex = c.cdmaSubscriptionAppIndex; o.imsSubscriptionAppIndex = c.imsSubscriptionAppIndex; o.atr = c.atr; o.iccid = c.iccid; o.eid = c.eid;
    o.slotMap.physicalSlotId = c.slotMap.physicalSlotId; o.slotMap.portId = c.slotMap.portId; o.supportedMepMode = 0;
    for (const auto& a : c.applications) { sr::sim::SehAppStatus n; n.appType = a.appType; n.appState = a.appState; n.persoSubstate = static_cast<int32_t>(a.persoSubstate); n.aidPtr = a.aidPtr; n.appLabelPtr = a.appLabelPtr;
        n.pin1Replaced = a.pin1Replaced; n.pin1 = static_cast<int32_t>(a.pin1); n.pin2 = static_cast<int32_t>(a.pin2); n.pin1NumRetries = n.puk1NumRetries = n.pin2NumRetries = n.puk2NumRetries = n.persoUnblockRetries = -1; o.applications.push_back(n); }
    LOG(DEBUG) << "seh card state " << o.cardState << ", " << o.applications.size() << " applications"; if (auto p = gSim.get()) p->getIccCardStatusResponse(info(i), o); return true; }
bool onSetSimCardPower(const ar::RadioResponseInfo& i) { if (!gPower.take(i.serial)) return false; if (auto p = gSim.get()) p->setSimOnOffResponse(info(i)); return true; }

struct Msg : sr::messaging::BnSehRadioMessaging {
    using Sms = sr::messaging::SehGsmSmsMessage; using Cdma = sr::messaging::SehCdmaSmsMessage;
    static h10::GsmSmsMessage conv(const Sms& m) { return {m.smscPdu.value_or(""), m.pdu.value_or("")}; }
    ScopedAStatus setResponseFunctions(const std::shared_ptr<sr::messaging::ISehRadioMessagingResponse>& a, const std::shared_ptr<sr::messaging::ISehRadioMessagingIndication>& b) override { return gMsg.set(a, b); }
    ScopedAStatus sendSms(int32_t s, const Sms& m) override PASS(gSms, sendSms(s, conv(m)), gMsg, sendSmsResponse(off(s), {}))
    ScopedAStatus sendSMSExpectMore(int32_t s, const Sms& m) override PASS(gSmsMore, sendSMSExpectMore(s, conv(m)), gMsg, sendSMSExpectMoreResponse(off(s), {}))
    ScopedAStatus writeSmsToSim(int32_t s, const sr::messaging::SehSimMsgArgs& m) override PASS(gWrite, writeSmsToSim(s, {h10::SmsWriteArgsStatus(m.status), m.pdu.value_or(""), m.smsc.value_or("")}), gMsg, writeSmsToSimResponse(off(s), -1))
    ScopedAStatus getCellBroadcastConfig(int32_t s) override A(gMsg, getCellBroadcastConfigResponse(no(s), {}))
    ScopedAStatus getImsRegistrationState(int32_t s) override A(gMsg, getImsRegistrationStateResponse(no(s), {}))
    ScopedAStatus getStoredMsgCountFromSim(int32_t s) override A(gMsg, getStoredMsgCountFromSimResponse(no(s), {}))
    ScopedAStatus readSmsFromSim(int32_t s, int32_t) override A(gMsg, readSmsFromSimResponse(no(s), {}))
    ScopedAStatus sendCdmaSms(int32_t s, const Cdma&) override A(gMsg, sendCdmaSmsResponse(no(s), {}))
    ScopedAStatus sendCdmaSmsExpectMore(int32_t s, const Cdma&) override A(gMsg, sendCdmaSmsExpectMoreResponse(no(s), {}))
};
static sr::messaging::SehSendSmsResult sent(const ar::messaging::SendSmsResult& r) { sr::messaging::SehSendSmsResult o; o.messageRef = r.messageRef; o.ackPDU = r.ackPDU; o.errorCode = r.errorCode; o.errorClass = 0; o.rpCause = 0; o.tpCause = 0; return o; }
bool onSendSms(const ar::RadioResponseInfo& i, const ar::messaging::SendSmsResult& r) { if (!gSms.take(i.serial)) return false; if (auto p = gMsg.get()) p->sendSmsResponse(info(i), sent(r)); return true; }
bool onSendSmsExpectMore(const ar::RadioResponseInfo& i, const ar::messaging::SendSmsResult& r) { if (!gSmsMore.take(i.serial)) return false; if (auto p = gMsg.get()) p->sendSMSExpectMoreResponse(info(i), sent(r)); return true; }
bool onWriteSmsToSim(const ar::RadioResponseInfo& i, int32_t n) { if (!gWrite.take(i.serial)) return false; if (auto p = gMsg.get()) p->writeSmsToSimResponse(info(i), n); return true; }

struct Net : sr::network::BnSehRadioNetwork {
    using V = int32_t;
    ScopedAStatus setResponseFunctions(const std::shared_ptr<sr::network::ISehRadioNetworkResponse>& a, const std::shared_ptr<sr::network::ISehRadioNetworkIndication>& b) override { return gNet.set(a, b); }
    ScopedAStatus getAvailableNetworks(V s) override PASS(gNets, getAvailableNetworks(s), gNet, getAvailableNetworksResponse(off(s), {}))
    ScopedAStatus emergencyControl(V s, V) override A(gNet, emergencyControlResponse(no(s)))
    ScopedAStatus emergencySearch(V s) override A(gNet, emergencySearchResponse(no(s), 0))
    ScopedAStatus getCnap(V s) override A(gNet, getCnapResponse(no(s), 0))
    ScopedAStatus getCsgList(V s) override A(gNet, getCsgListResponse(no(s), {}))
    ScopedAStatus getDisable2g(V s) override A(gNet, getDisable2gResponse(no(s), 0))
    ScopedAStatus getNrIconType(V s) override A(gNet, getNrIconTypeResponse(no(s), 0))
    ScopedAStatus getNrMode(V s) override A(gNet, getNrModeResponse(no(s), 0))
    ScopedAStatus getPreferredNetworkList(V s) override A(gNet, getPreferredNetworkListResponse(no(s), {}))
    ScopedAStatus getRoamingNetworkInfoViaBLE(V s, int8_t, const S&) override A(gNet, getRoamingNetworkInfoViaBLEResponse(no(s), {}))
    ScopedAStatus getVendorSpecificConfiguration(V s) override A(gNet, getVendorSpecificConfigurationResponse(no(s), {}))
    ScopedAStatus selectCsgManual(V s, const sr::network::SehCsgInfo&) override A(gNet, selectCsgManualResponse(no(s)))
    ScopedAStatus sendEncodedUssd(V s, const sr::network::SehEncodedUssd&) override A(gNet, sendEncodedUssdResponse(no(s)))
    ScopedAStatus sendRequestRaw(V s, const B&) override A(gNet, sendRequestRawResponse(no(s), B(std::vector<uint8_t>())))
    ScopedAStatus sendRequestStrings(V s, const std::vector<std::string>&) override A(gNet, sendRequestStringsResponse(no(s), {}))
    ScopedAStatus setCurrentNetworkInfoViaBLE(V s, const std::vector<sr::network::SehCurrentNetworkInfo>&) override A(gNet, setCurrentNetworkInfoViaBLEResponse(no(s)))
    ScopedAStatus setDisable2g(V s, V) override A(gNet, setDisable2gResponse(no(s)))
    ScopedAStatus setImsCallList(V s, const std::vector<sr::network::SehImsCall>&) override A(gNet, setImsCallListResponse(no(s)))
    ScopedAStatus setNrMode(V s, V, bool) override A(gNet, setNrModeResponse(no(s)))
    ScopedAStatus setPreferredNetworkList(V s, const sr::network::SehPreferredNetworkInfo&) override A(gNet, setPreferredNetworkListResponse(no(s)))
    ScopedAStatus setRoamingNetworkInfoViaBLE(V s, const std::vector<sr::network::SehRoamingNetworkInfo>&) override A(gNet, setRoamingNetworkInfoViaBLEResponse(no(s)))
    ScopedAStatus setScanResultViaBLE(V s, int8_t, int8_t) override A(gNet, setScanResultViaBLEResponse(no(s)))
    ScopedAStatus setVendorSpecificConfiguration(V s, const std::vector<sr::network::SehVendorConfiguration>&) override A(gNet, setVendorSpecificConfigurationResponse(no(s)))
    ScopedAStatus getCpaiModelVersion(V s) override A(gNet, getCpaiModelVersionResponse(no(s), 0, 0, B(std::vector<uint8_t>())))
    ScopedAStatus execCpaiModelUpdate(V s, V) override A(gNet, execCpaiModelUpdateResponse(no(s)))
    ScopedAStatus getCpaiFeatureInfo(V s, V) override A(gNet, getCpaiFeatureInfoResponse(no(s), 0, 0, B(std::vector<uint8_t>())))
    ScopedAStatus cfrmCpaiFeatureInfo(V s, V, V, const B&) override A(gNet, cfrmCpaiFeatureInfoResponse(no(s)))
    ScopedAStatus setCpaiDataGathering(V s, V, V, V, V) override A(gNet, setCpaiDataGatheringResponse(no(s)))
    ScopedAStatus evtCpaiDataGathering(V s, V, const B&) override A(gNet, evtCpaiDataGatheringResponse(no(s)))
    ScopedAStatus setCpaiDevAppMessage(V s, V, V, const B&) override A(gNet, setCpaiDevAppMessageResponse(no(s)))
};
bool onGetAvailableNetworks(const ar::RadioResponseInfo& i, const std::vector<ar::network::OperatorInfo>& v) {
    if (!gNets.take(i.serial)) return false;
    std::vector<sr::network::SehOperatorInfo> o; for (const auto& n : v) { sr::network::SehOperatorInfo x; x.alphaLong = n.alphaLong; x.alphaShort = n.alphaShort; x.operatorNumeric = n.operatorNumeric; x.status = n.status; x.rat = ""; x.lac = ""; o.push_back(x); }
    if (auto p = gNet.get()) p->getAvailableNetworksResponse(info(i), o); return true; }

// The mobile data switch itself works through the standard services; these calls only tell a newer modem about it.
struct Data : sr::data::BnSehRadioData {
    ScopedAStatus setResponseFunctions(const std::shared_ptr<sr::data::ISehRadioDataResponse>& a, const std::shared_ptr<sr::data::ISehRadioDataIndication>& b) override { return gData.set(a, b); }
    ScopedAStatus setDataAllowed(int32_t s, bool, const sr::data::SehAllowDataParam&) override A(gData, setDataAllowedResponse(good(s)))
    ScopedAStatus setMobileDataSetting(int32_t s, bool, bool) override A(gData, setMobileDataSettingResponse(good(s)))
    ScopedAStatus setThroughputPeriodicTime(int32_t s, int32_t, int32_t) override A(gData, setThroughputPeriodicTimeResponse(no(s)))
    ScopedAStatus getThroughputState(int32_t s) override A(gData, getThroughputStateResponse(no(s), {}))
};
std::vector<std::pair<std::shared_ptr<ndk::ICInterface>, std::string>> services(const android::sp<android::hardware::radio::V1_5::IRadio>& hal) {
    gHal = hal; return {{ndk::SharedRefBase::make<Sim>(), Sim::descriptor}, {ndk::SharedRefBase::make<Msg>(), Msg::descriptor}, {ndk::SharedRefBase::make<Net>(), Net::descriptor}, {ndk::SharedRefBase::make<Data>(), Data::descriptor}}; }
}  // namespace j3seh
