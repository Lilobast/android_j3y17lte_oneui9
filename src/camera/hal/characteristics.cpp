/* Galaxy J3 2017 camera HAL: what the two cameras can do (static metadata) and the request templates */
#define LOG_TAG "j3_camera"

#include <algorithm>
#include <log/log.h>
#include <string.h>
#include <system/graphics.h>

#include "characteristics.h"
#include "device.h"
#include "metadata.h"

/*
 * Rear S5K3L2: 4144x3106 or 2x2 binned 2072x1552. Front S5K5E3: 2576x1932. The crop leaves out the border of the
 * sensor, as the stock HAL does, and keeps the width a multiple of 16.
 */
bool hasFocus(int camera) {
    return !camera; /* raw frames: rawsource.cpp looks for the most contrast itself */
}

SensorMode sensorMode(int camera, bool full) {
    if (useRaw()) return rawMode(camera, full);
    if (camera) return {2576, 1932, {8, 6, 2560, 1920}, 30};
    if (full) return {4144, 3106, {8, 4, 4128, 3096}, 30};
    return {2072, 1552, {4, 2, 2064, 1548}, 30};
}

std::vector<Size> outputSizes(int camera, bool full) {
    static const Size all[] = {{4128, 3096}, {4128, 2322}, {3264, 2448}, {2560, 1920}, {2560, 1440}, {2048, 1536},
                               {1920, 1080}, {1440, 1080}, {1280, 960},  {1280, 720},  {1024, 768},  {960, 720},
                               {1024, 576},                                {720, 480},   {640, 480},   {640, 360},   {352, 288},   {320, 240},   {176, 144}};
    const SensorMode m = sensorMode(camera, full);
    std::vector<Size> out;
    for (const Size& s : all)
        if (s.w <= m.crop.w && s.h <= m.crop.h) out.push_back(s);
    /*
     * The video profiles ask for 720p, which the small and fast modes do not have: it is scaled up from them.
     * Last, because [0] is the largest real size.
     */
    if (std::none_of(out.begin(), out.end(), [](const Size& s) { return s.w == 1280 && s.h == 720; }))
        out.push_back({1280, 720});
    return out;
}

/* Samsung Camera reads meteringMode back at every tap into the picture and crashes when it is missing. */
static const char* const kSemNames[] = {"availablePreviewStreamConfigurations", "availablePictureStreamConfigurations",
                                        "meteringMode"};

void semTagOps(vendor_tag_ops_t* ops) {
    memset(ops, 0, sizeof(*ops));
    ops->get_tag_count = [](const vendor_tag_ops_t*) { return (int)(SEM_TAGS_END - SEM_PREVIEW_STREAMS); };
    ops->get_all_tags = [](const vendor_tag_ops_t*, uint32_t* out) {
        for (uint32_t t = SEM_PREVIEW_STREAMS; t < SEM_TAGS_END; t++) *out++ = t;
    };
    ops->get_section_name = [](const vendor_tag_ops_t*, uint32_t t) -> const char* {
        return t < SEM_PREVIEW_STREAMS || t >= SEM_TAGS_END ? nullptr
               : t == SEM_METERING_MODE                      ? "samsung.android.control"
                                                             : "samsung.android.scaler";
    };
    ops->get_tag_name = [](const vendor_tag_ops_t*, uint32_t t) -> const char* {
        return t >= SEM_PREVIEW_STREAMS && t < SEM_TAGS_END ? kSemNames[t - SEM_PREVIEW_STREAMS] : nullptr;
    };
    ops->get_tag_type = [](const vendor_tag_ops_t*, uint32_t t) {
        return t >= SEM_PREVIEW_STREAMS && t < SEM_TAGS_END ? (int)TYPE_INT32 : -1;
    };
}

int32_t jpegMaxSize(int camera, bool full) {
    const Size s = outputSizes(camera, full)[0];
    return s.w * s.h * 3 / 2 + 65536 + (int32_t)sizeof(camera3_jpeg_blob_t);
}

static const std::vector<int32_t> kRequestKeys = {
        ANDROID_CONTROL_AE_ANTIBANDING_MODE, ANDROID_CONTROL_AE_EXPOSURE_COMPENSATION, ANDROID_CONTROL_AE_LOCK,
        ANDROID_CONTROL_AE_MODE, ANDROID_CONTROL_AE_REGIONS, ANDROID_CONTROL_AE_TARGET_FPS_RANGE,
        ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, ANDROID_CONTROL_AF_MODE, ANDROID_CONTROL_AF_REGIONS,
        ANDROID_CONTROL_AF_TRIGGER, ANDROID_CONTROL_AWB_LOCK, ANDROID_CONTROL_AWB_MODE,
        ANDROID_CONTROL_CAPTURE_INTENT, ANDROID_CONTROL_EFFECT_MODE, ANDROID_CONTROL_MODE,
        ANDROID_CONTROL_SCENE_MODE, ANDROID_CONTROL_VIDEO_STABILIZATION_MODE, ANDROID_FLASH_MODE,
        ANDROID_JPEG_GPS_COORDINATES, ANDROID_JPEG_GPS_PROCESSING_METHOD, ANDROID_JPEG_GPS_TIMESTAMP,
        ANDROID_JPEG_ORIENTATION, ANDROID_JPEG_QUALITY, ANDROID_JPEG_THUMBNAIL_QUALITY, ANDROID_JPEG_THUMBNAIL_SIZE,
        ANDROID_LENS_FOCAL_LENGTH, ANDROID_LENS_APERTURE, ANDROID_LENS_FOCUS_DISTANCE, ANDROID_NOISE_REDUCTION_MODE, ANDROID_EDGE_MODE,
        ANDROID_SCALER_CROP_REGION, ANDROID_STATISTICS_FACE_DETECT_MODE, (int32_t)SEM_METERING_MODE};

static const std::vector<int32_t> kResultKeys = {
        ANDROID_CONTROL_AE_STATE, ANDROID_CONTROL_AF_STATE, ANDROID_CONTROL_AWB_STATE, ANDROID_FLASH_STATE,
        ANDROID_LENS_STATE, ANDROID_LENS_FOCUS_DISTANCE, ANDROID_REQUEST_PIPELINE_DEPTH, ANDROID_SENSOR_TIMESTAMP, ANDROID_SENSOR_EXPOSURE_TIME,
        ANDROID_SENSOR_SENSITIVITY, ANDROID_SENSOR_FRAME_DURATION, ANDROID_SENSOR_ROLLING_SHUTTER_SKEW,
        ANDROID_STATISTICS_SCENE_FLICKER, ANDROID_STATISTICS_LENS_SHADING_MAP_MODE};

camera_metadata_t* buildCharacteristics(int camera) {
    const bool full = fullSize(camera), rear = !camera, focus = hasFocus(camera);
    const SensorMode mode = sensorMode(camera, full);
    Metadata m;

    m.u8(ANDROID_LENS_FACING, {(uint8_t)(rear ? ANDROID_LENS_FACING_BACK : ANDROID_LENS_FACING_FRONT)});
    m.i32(ANDROID_SENSOR_ORIENTATION, {rear ? 90 : 270});
    m.u8(ANDROID_FLASH_INFO_AVAILABLE, {ANDROID_FLASH_INFO_AVAILABLE_TRUE});
    m.i32(ANDROID_FLASH_INFO_STRENGTH_MAXIMUM_LEVEL, {kLedLevels});
    m.i32(ANDROID_FLASH_INFO_STRENGTH_DEFAULT_LEVEL, {kLedLevels});
    m.u8(ANDROID_INFO_SUPPORTED_HARDWARE_LEVEL, {ANDROID_INFO_SUPPORTED_HARDWARE_LEVEL_LIMITED});
    m.u8(ANDROID_REQUEST_AVAILABLE_CAPABILITIES, {ANDROID_REQUEST_AVAILABLE_CAPABILITIES_BACKWARD_COMPATIBLE});
    m.i32(ANDROID_SENSOR_INFO_ACTIVE_ARRAY_SIZE, {0, 0, mode.crop.w, mode.crop.h});
    m.i32(ANDROID_SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE, {0, 0, mode.crop.w, mode.crop.h});
    m.i32(ANDROID_SENSOR_INFO_PIXEL_ARRAY_SIZE, {mode.crop.w, mode.crop.h});
    /* 1.12 um pixels in both sensors */
    m.f32(ANDROID_SENSOR_INFO_PHYSICAL_SIZE, {rear ? 4.62f : 2.87f, rear ? 3.47f : 2.15f});
    m.u8(ANDROID_SENSOR_INFO_TIMESTAMP_SOURCE, {ANDROID_SENSOR_INFO_TIMESTAMP_SOURCE_UNKNOWN});
    m.u8(ANDROID_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT, {ANDROID_SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GRBG});
    m.i64(ANDROID_SENSOR_INFO_MAX_FRAME_DURATION, {125000000});

    std::vector<int32_t> streams;
    std::vector<int64_t> durations, stalls;
    for (int format : {HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED, HAL_PIXEL_FORMAT_YCbCr_420_888, HAL_PIXEL_FORMAT_BLOB})
        for (const Size& s : outputSizes(camera, full)) {
            if (format == HAL_PIXEL_FORMAT_BLOB && s.w > mode.crop.w) continue; /* no scaled up photos */
            streams.insert(streams.end(), {format, s.w, s.h, ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT});
            durations.insert(durations.end(), {format, s.w, s.h, 1000000000LL / mode.fps});
            const bool blob = format == HAL_PIXEL_FORMAT_BLOB;
            stalls.insert(stalls.end(), {format, s.w, s.h, blob ? 40000000LL + s.w * s.h * 50LL : 0LL});
        }
    m.i32(ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, streams);
    m.i64(ANDROID_SCALER_AVAILABLE_MIN_FRAME_DURATIONS, durations);
    m.i64(ANDROID_SCALER_AVAILABLE_STALL_DURATIONS, stalls);
    /* the metadata library must know the type of our own tags before they can be added */
    static const vendor_tag_ops_t* semOps = [] {
        static vendor_tag_ops_t ops;
        semTagOps(&ops);
        return &ops;
    }();
    if (get_camera_metadata_tag_type(SEM_PREVIEW_STREAMS) != TYPE_INT32) set_camera_metadata_vendor_ops(semOps);
    std::vector<int32_t> preview, picture;
    for (size_t i = 0; i < streams.size(); i += 4) {
        /* the screen is 720 wide: a larger preview only costs time */
        const bool blob = streams[i] == HAL_PIXEL_FORMAT_BLOB, small = streams[i + 1] <= 1280;
        if (!blob && small) preview.insert(preview.end(), &streams[i], &streams[i] + 4);
        if (blob || streams[i] == HAL_PIXEL_FORMAT_YCbCr_420_888) picture.insert(picture.end(), &streams[i], &streams[i] + 4);
    }
    m.i32(SEM_PREVIEW_STREAMS, preview);
    m.i32(SEM_PICTURE_STREAMS, picture);
    m.f32(ANDROID_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM, {4.0f});
    m.u8(ANDROID_SCALER_CROPPING_TYPE, {ANDROID_SCALER_CROPPING_TYPE_CENTER_ONLY});
    m.i32(ANDROID_REQUEST_PARTIAL_RESULT_COUNT, {1});
    m.u8(ANDROID_REQUEST_PIPELINE_MAX_DEPTH, {kPipelineDepth});
    m.i32(ANDROID_REQUEST_MAX_NUM_OUTPUT_STREAMS, {0, 3, 1});
    m.i32(ANDROID_REQUEST_MAX_NUM_INPUT_STREAMS, {0});
    m.i32(ANDROID_SYNC_MAX_LATENCY, {ANDROID_SYNC_MAX_LATENCY_UNKNOWN});
    m.i32(ANDROID_JPEG_MAX_SIZE, {jpegMaxSize(camera, full)});
    m.i32(ANDROID_JPEG_AVAILABLE_THUMBNAIL_SIZES, {0, 0, 160, 120, 320, 180, 320, 240});

    m.u8(ANDROID_CONTROL_AE_AVAILABLE_MODES,
         {ANDROID_CONTROL_AE_MODE_ON, ANDROID_CONTROL_AE_MODE_ON_AUTO_FLASH, ANDROID_CONTROL_AE_MODE_ON_ALWAYS_FLASH});
    m.i32(ANDROID_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, {15, 15, 15, 30, 30, 30});
    m.u8(ANDROID_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES,
         {ANDROID_CONTROL_AE_ANTIBANDING_MODE_OFF, ANDROID_CONTROL_AE_ANTIBANDING_MODE_50HZ,
          ANDROID_CONTROL_AE_ANTIBANDING_MODE_60HZ, ANDROID_CONTROL_AE_ANTIBANDING_MODE_AUTO});
    m.i32(ANDROID_CONTROL_AE_COMPENSATION_RANGE, {-4, 4});
    m.rational(ANDROID_CONTROL_AE_COMPENSATION_STEP, {{1, 2}});
    m.u8(ANDROID_CONTROL_AE_LOCK_AVAILABLE, {ANDROID_CONTROL_AE_LOCK_AVAILABLE_TRUE});
    m.u8(ANDROID_CONTROL_AWB_LOCK_AVAILABLE, {ANDROID_CONTROL_AWB_LOCK_AVAILABLE_TRUE});
    m.u8(ANDROID_CONTROL_AVAILABLE_MODES, {ANDROID_CONTROL_MODE_AUTO});
    m.u8(ANDROID_CONTROL_AVAILABLE_SCENE_MODES, {ANDROID_CONTROL_SCENE_MODE_DISABLED});
    m.u8(ANDROID_CONTROL_AVAILABLE_EFFECTS, {ANDROID_CONTROL_EFFECT_MODE_OFF});
    m.u8(ANDROID_CONTROL_AVAILABLE_VIDEO_STABILIZATION_MODES, {ANDROID_CONTROL_VIDEO_STABILIZATION_MODE_OFF});
    m.u8(ANDROID_CONTROL_AWB_AVAILABLE_MODES,
         {ANDROID_CONTROL_AWB_MODE_AUTO, ANDROID_CONTROL_AWB_MODE_INCANDESCENT, ANDROID_CONTROL_AWB_MODE_FLUORESCENT,
          ANDROID_CONTROL_AWB_MODE_DAYLIGHT, ANDROID_CONTROL_AWB_MODE_CLOUDY_DAYLIGHT});
    if (focus)
        m.u8(ANDROID_CONTROL_AF_AVAILABLE_MODES,
             {ANDROID_CONTROL_AF_MODE_OFF, ANDROID_CONTROL_AF_MODE_AUTO, ANDROID_CONTROL_AF_MODE_MACRO,
              ANDROID_CONTROL_AF_MODE_CONTINUOUS_VIDEO, ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE});
    else
        m.u8(ANDROID_CONTROL_AF_AVAILABLE_MODES, {ANDROID_CONTROL_AF_MODE_OFF});
    m.i32(ANDROID_CONTROL_MAX_REGIONS, {1, 0, focus ? 1 : 0});

    m.f32(ANDROID_LENS_INFO_MINIMUM_FOCUS_DISTANCE, {focus ? kNearestFocus : 0.0f});
    if (focus) m.f32(ANDROID_LENS_INFO_HYPERFOCAL_DISTANCE, {0.3f});
    m.u8(ANDROID_LENS_INFO_FOCUS_DISTANCE_CALIBRATION, {ANDROID_LENS_INFO_FOCUS_DISTANCE_CALIBRATION_UNCALIBRATED});
    m.f32(ANDROID_LENS_INFO_AVAILABLE_FOCAL_LENGTHS, {focalLength(camera)});
    m.f32(ANDROID_LENS_INFO_AVAILABLE_APERTURES, {aperture(camera)});
    m.f32(ANDROID_LENS_INFO_AVAILABLE_FILTER_DENSITIES, {0.0f});
    m.u8(ANDROID_LENS_INFO_AVAILABLE_OPTICAL_STABILIZATION, {ANDROID_LENS_OPTICAL_STABILIZATION_MODE_OFF});
    m.u8(ANDROID_STATISTICS_INFO_AVAILABLE_FACE_DETECT_MODES, {ANDROID_STATISTICS_FACE_DETECT_MODE_OFF});
    m.i32(ANDROID_STATISTICS_INFO_MAX_FACE_COUNT, {0});
    m.u8(ANDROID_STATISTICS_INFO_AVAILABLE_HOT_PIXEL_MAP_MODES, {ANDROID_STATISTICS_HOT_PIXEL_MAP_MODE_OFF});
    m.u8(ANDROID_NOISE_REDUCTION_AVAILABLE_NOISE_REDUCTION_MODES,
         {ANDROID_NOISE_REDUCTION_MODE_OFF, ANDROID_NOISE_REDUCTION_MODE_FAST});
    m.u8(ANDROID_EDGE_AVAILABLE_EDGE_MODES, {ANDROID_EDGE_MODE_OFF, ANDROID_EDGE_MODE_FAST});
    m.i32(ANDROID_SENSOR_AVAILABLE_TEST_PATTERN_MODES, {ANDROID_SENSOR_TEST_PATTERN_MODE_OFF});

    std::vector<int32_t> results = kRequestKeys;
    results.insert(results.end(), kResultKeys.begin(), kResultKeys.end());
    m.i32(ANDROID_REQUEST_AVAILABLE_REQUEST_KEYS, kRequestKeys);
    m.i32(ANDROID_REQUEST_AVAILABLE_RESULT_KEYS, results);
    std::vector<int32_t> keys;
    for (size_t i = 0; i < get_camera_metadata_entry_count(m.get()); i++) {
        camera_metadata_ro_entry_t e;
        get_camera_metadata_ro_entry(m.get(), i, &e);
        keys.push_back(e.tag);
    }
    m.i32(ANDROID_REQUEST_AVAILABLE_CHARACTERISTICS_KEYS, keys);
    if (!m.ok()) {
        ALOGE("camera %d: metadata is incomplete", camera);
        return nullptr;
    }
    return m.release();
}

camera_metadata_t* buildTemplate(int camera, int type) {
    if (type < CAMERA3_TEMPLATE_PREVIEW || type > CAMERA3_TEMPLATE_VIDEO_SNAPSHOT) return nullptr;
    const bool focus = hasFocus(camera), video = type == CAMERA3_TEMPLATE_VIDEO_RECORD || type == CAMERA3_TEMPLATE_VIDEO_SNAPSHOT;
    const SensorMode mode = sensorMode(camera, fullSize(camera));
    Metadata m;
    /* the templates and capture intents have the same numbers */
    m.u8(ANDROID_CONTROL_CAPTURE_INTENT, {(uint8_t)type});
    m.u8(ANDROID_CONTROL_MODE, {ANDROID_CONTROL_MODE_AUTO});
    m.u8(ANDROID_CONTROL_SCENE_MODE, {ANDROID_CONTROL_SCENE_MODE_DISABLED});
    m.u8(ANDROID_CONTROL_EFFECT_MODE, {ANDROID_CONTROL_EFFECT_MODE_OFF});
    m.u8(ANDROID_CONTROL_VIDEO_STABILIZATION_MODE, {ANDROID_CONTROL_VIDEO_STABILIZATION_MODE_OFF});
    m.u8(ANDROID_CONTROL_AE_MODE, {ANDROID_CONTROL_AE_MODE_ON});
    m.u8(ANDROID_CONTROL_AE_LOCK, {ANDROID_CONTROL_AE_LOCK_OFF});
    m.u8(ANDROID_CONTROL_AE_ANTIBANDING_MODE, {ANDROID_CONTROL_AE_ANTIBANDING_MODE_AUTO});
    m.i32(ANDROID_CONTROL_AE_EXPOSURE_COMPENSATION, {0});
    m.i32(ANDROID_CONTROL_AE_TARGET_FPS_RANGE, {video ? 30 : 15, 30});
    m.u8(ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, {ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_IDLE});
    m.i32(ANDROID_CONTROL_AE_REGIONS, {0, 0, 0, 0, 0});
    m.i32(SEM_METERING_MODE, {2}); /* whole picture, the app's own default */
    m.u8(ANDROID_CONTROL_AWB_MODE, {ANDROID_CONTROL_AWB_MODE_AUTO});
    m.u8(ANDROID_CONTROL_AWB_LOCK, {ANDROID_CONTROL_AWB_LOCK_OFF});
    m.u8(ANDROID_CONTROL_AF_MODE, {(uint8_t)(!focus  ? ANDROID_CONTROL_AF_MODE_OFF
                                             : video ? ANDROID_CONTROL_AF_MODE_CONTINUOUS_VIDEO
                                                     : ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE)});
    m.u8(ANDROID_CONTROL_AF_TRIGGER, {ANDROID_CONTROL_AF_TRIGGER_IDLE});
    if (focus) m.i32(ANDROID_CONTROL_AF_REGIONS, {0, 0, 0, 0, 0});
    m.f32(ANDROID_LENS_FOCUS_DISTANCE, {0.0f});
    m.u8(ANDROID_FLASH_MODE, {ANDROID_FLASH_MODE_OFF});
    m.f32(ANDROID_LENS_FOCAL_LENGTH, {focalLength(camera)});
    m.f32(ANDROID_LENS_APERTURE, {aperture(camera)});
    m.f32(ANDROID_LENS_FILTER_DENSITY, {0.0f});
    m.u8(ANDROID_LENS_OPTICAL_STABILIZATION_MODE, {ANDROID_LENS_OPTICAL_STABILIZATION_MODE_OFF});
    m.i32(ANDROID_SCALER_CROP_REGION, {0, 0, mode.crop.w, mode.crop.h});
    m.u8(ANDROID_NOISE_REDUCTION_MODE, {ANDROID_NOISE_REDUCTION_MODE_FAST});
    m.u8(ANDROID_EDGE_MODE, {ANDROID_EDGE_MODE_FAST});
    m.u8(ANDROID_STATISTICS_FACE_DETECT_MODE, {ANDROID_STATISTICS_FACE_DETECT_MODE_OFF});
    m.u8(ANDROID_STATISTICS_HOT_PIXEL_MAP_MODE, {ANDROID_STATISTICS_HOT_PIXEL_MAP_MODE_OFF});
    m.u8(ANDROID_STATISTICS_LENS_SHADING_MAP_MODE, {ANDROID_STATISTICS_LENS_SHADING_MAP_MODE_OFF});
    m.i32(ANDROID_SENSOR_TEST_PATTERN_MODE, {ANDROID_SENSOR_TEST_PATTERN_MODE_OFF});
    m.i32(ANDROID_JPEG_ORIENTATION, {0});
    m.u8(ANDROID_JPEG_QUALITY, {95});
    m.u8(ANDROID_JPEG_THUMBNAIL_QUALITY, {90});
    m.i32(ANDROID_JPEG_THUMBNAIL_SIZE, {320, 240});
    if (!m.ok()) return nullptr;
    return m.release();
}
