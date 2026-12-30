// radio_seh.h: Samsung's four extra radio services (vendor.samsung.hardware.radio.{sim,messaging,network,data} v1), as far as One UI 9 needs them.
// One UI asks for the SIM status, sends SMS and searches networks ONLY here, never through the standard services. Requests go to the same HIDL radio; its
// answers come back through libradiocompat, where seh-hooks.py calls the on...() functions: a serial noted here is answered here (serials are unique in the
// phone process). What the J3's old radio can't do is answered with "not supported", never with invented values (PIN tries left: -1 = unknown).
#pragma once
#include <aidl/android/hardware/radio/RadioResponseInfo.h>
#include <aidl/android/hardware/radio/messaging/SendSmsResult.h>
#include <aidl/android/hardware/radio/network/OperatorInfo.h>
#include <aidl/android/hardware/radio/sim/CardStatus.h>
#include <mutex>
#include <set>
#include <vector>
namespace j3seh {
namespace ar = ::aidl::android::hardware::radio;
struct Serials { std::mutex m; std::set<int32_t> s; void add(int32_t x) { std::lock_guard<std::mutex> l(m); s.insert(x); } bool take(int32_t x) { std::lock_guard<std::mutex> l(m); return s.erase(x) > 0; } };
// true: it was Samsung's request and has been answered
bool onGetIccCardStatus(const ar::RadioResponseInfo&, const ar::sim::CardStatus&);
bool onSetSimCardPower(const ar::RadioResponseInfo&);
bool onSendSms(const ar::RadioResponseInfo&, const ar::messaging::SendSmsResult&);
bool onSendSmsExpectMore(const ar::RadioResponseInfo&, const ar::messaging::SendSmsResult&);
bool onWriteSmsToSim(const ar::RadioResponseInfo&, int32_t);
bool onGetAvailableNetworks(const ar::RadioResponseInfo&, const std::vector<ar::network::OperatorInfo>&);
}  // namespace j3seh
