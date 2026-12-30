#pragma once
#include <system/camera_metadata.h>

#include <vector>

#include "source.h"

struct Size {
    int w, h;
};
constexpr int kLedLevels = 5; /* as in CameraDevice.cpp */
constexpr int kPipelineDepth = 6;

bool fullSize(int camera); /* the whole rear sensor instead of 2x2 binning (debug.j3cam.full); raw: also the front */
bool hasFocus(int camera); /* the focus motor needs the ISP library */
SensorMode sensorMode(int camera, bool full);
std::vector<Size> outputSizes(int camera, bool full);
/* Samsung's own entries (samsung.android.scaler.*): their camera app takes its preview and photo sizes from them only */
enum : uint32_t { SEM_PREVIEW_STREAMS = 0x80000000u, SEM_PICTURE_STREAMS, SEM_METERING_MODE, SEM_TAGS_END };
void semTagOps(vendor_tag_ops_t* ops);
int32_t jpegMaxSize(int camera, bool full);
camera_metadata_t* buildTemplate(int camera, int type);
constexpr float kNearestFocus = 10.0f; /* 1/m, about 10 cm */
inline float focalLength(int camera) { return camera ? 2.36f : 3.6f; }
inline float aperture(int camera) { return camera ? 2.2f : 1.9f; }
