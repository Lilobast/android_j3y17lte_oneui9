/*
 * Galaxy J3 2017 camera HAL: where the frames come from: raw frames of the sensor (rawsource.cpp), the fimc-is driver
 * with Samsung's library (pipeline.cpp) or a test pattern (testpattern.cpp).
 */
#pragma once

#include <stdint.h>

#include <functional>

#include "fimc-is-metadata.h"

struct Rect {
    int x, y, w, h;
};

struct SensorMode {
    int sw, sh;    /* sensor output */
    Rect crop;     /* part of it given to the ISP */
    int fps;
};

struct SourceConfig {
    int camera;       /* 0 rear, 1 front */
    SensorMode mode;
    int maxW, maxH;   /* largest picture that a shot will ask for */
};

/* one shot: the 3A and ISP controls, the zoom window (inside mode.crop, 0..crop.w/h) and the size of the picture */
struct Shot {
    uint32_t seq;
    camera2_ctl ctl;
    Rect zoom;
    int outW, outH;
    bool fine;               /* a photo: from every pixel cell; false: a preview or video, made at half size when that is enough */
    bool idle;               /* only keeps the 3A going: the picture is not looked at */
};

struct Frame {
    int index;               /* give it back with release() */
    uint32_t seq;
    bool ok;
    const uint8_t* y;
    const uint8_t* vu;       /* NV21, full range */
    int w, h, stride;
    int64_t timestamp;       /* CLOCK_MONOTONIC, start of the exposure of the frame */
    const camera2_dm* dm;    /* nullptr: no data */
};

class FrameSource {
  public:
    virtual ~FrameSource() = default;
    virtual int start(const SourceConfig& config) = 0;
    virtual void stop() = 0;
    /* number of pictures that can be queued now */
    virtual int freeSlots() = 0;
    virtual int queue(const Shot& shot) = 0;
    /* 0: a frame, -EAGAIN: none within timeout_ms, other: error */
    virtual int wait(Frame* frame, int timeout_ms) = 0;
    virtual void release(int index) = 0;
    /* job(from, to) for rows 0..n on several CPUs, if the source has threads; only from the thread that calls wait() */
    virtual void parallel(int n, const std::function<void(int, int)>& job) { job(0, n); }
};

FrameSource* createTestPattern();
FrameSource* createPipeline();
bool pipelineAvailable();
/* raw frames + software (rawsource.cpp); the default, "debug.j3cam.source lib" takes the pipeline above instead */
FrameSource* createRawSource();
bool useRaw();
bool rawAvailable();
SensorMode rawMode(int camera, bool full);
void initControls(camera2_ctl* ctl, int camera, const SensorMode& mode);
