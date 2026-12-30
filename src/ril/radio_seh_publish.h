// radio_seh_publish.h: what radio_adapter.cpp needs of radio_seh.cpp
#pragma once
#include <android/binder_interface_utils.h>
#include <android/hardware/radio/1.5/IRadio.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>
namespace j3seh { std::vector<std::pair<std::shared_ptr<ndk::ICInterface>, std::string>> services(const android::sp<android::hardware::radio::V1_5::IRadio>& hal); }
