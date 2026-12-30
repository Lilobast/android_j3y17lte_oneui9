/*
 * Galaxy J3 2017 (j3y17lte): camera HAL module (camera.universal7570), rear camera = id 0, front = id 1.
 *
 * Flash LEDs as torch: rear = S2MPU06 PMIC flash block at /sys/class/leds/flash, front = KTD2692 at
 * /sys/class/leds/flash-front. Pictures: device.cpp, when the kernel has the sensor driver (j3_camera=1) or the test
 * picture is on. Otherwise the module is torch-only: opening a camera fails with -ENODEV and the static metadata is the
 * minimum cameraserver needs to accept a LEGACY backward-compatible device.
 * Loaded by the LineageOS AIDL provider wrapper (android.hardware.camera.provider-service.lineage).
 */
#define LOG_TAG "j3_torch_camera"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hardware/camera3.h>

#include "characteristics.h"
#include <hardware/camera_common.h>
#include <log/log.h>
#include <system/camera_metadata.h>
#include <system/graphics.h>

#include "device.h"

#define NUM_CAMERAS 2
#define TORCH_LEVELS 5 /* as in CameraDevice.cpp */
static const char* const kLed[NUM_CAMERAS] = {"/sys/class/leds/flash", "/sys/class/leds/flash-front"};

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static camera_metadata_t* g_meta[NUM_CAMERAS];
static const camera_module_callbacks_t* g_callbacks;

static const char* led_file(int id, const char* name, char* buf, size_t len) {
    snprintf(buf, len, "%s/%s", kLed[id], name);
    return buf;
}

static int write_sysfs(const char* path, int value) {
    char buf[16];
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    int n = snprintf(buf, sizeof(buf), "%d\n", value);
    int ret = write(fd, buf, n) == n ? 0 : -errno;
    close(fd);
    return ret;
}

static int read_sysfs(const char* path, int fallback) {
    char buf[16] = {0};
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return fallback;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    return n > 0 ? atoi(buf) : fallback;
}

#define ADD(tag, data, count)                                                       \
    do {                                                                            \
        if (add_camera_metadata_entry(m, tag, data, count)) {                       \
            ALOGE("metadata: cannot add %s", get_camera_metadata_tag_name(tag));    \
            free_camera_metadata(m);                                                \
            return nullptr;                                                         \
        }                                                                           \
    } while (0)

/* torch only */
static camera_metadata_t* build_metadata(int id) {
    camera_metadata_t* m = allocate_camera_metadata(80, 2560);
    if (!m) return nullptr;

    const int32_t W = 640, H = 480;
    const uint8_t facing = id ? ANDROID_LENS_FACING_FRONT : ANDROID_LENS_FACING_BACK;
    const int32_t orientation = id ? 270 : 90;
    const uint8_t flash = ANDROID_FLASH_INFO_AVAILABLE_TRUE;
    const uint8_t level = ANDROID_INFO_SUPPORTED_HARDWARE_LEVEL_LEGACY;
    const uint8_t caps[] = {ANDROID_REQUEST_AVAILABLE_CAPABILITIES_BACKWARD_COMPATIBLE};
    const int32_t active[] = {0, 0, W, H};
    const int32_t pixel[] = {W, H};
    const float phys[] = {3.6f, 2.7f};
    const int32_t streams[] = {
            HAL_PIXEL_FORMAT_YCbCr_420_888,       W, H, ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT,
            HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED, W, H, ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT,
            HAL_PIXEL_FORMAT_BLOB,                W, H, ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS_OUTPUT};
    const int64_t min_durations[] = {
            HAL_PIXEL_FORMAT_YCbCr_420_888,       W, H, 33333333,
            HAL_PIXEL_FORMAT_IMPLEMENTATION_DEFINED, W, H, 33333333,
            HAL_PIXEL_FORMAT_BLOB,                W, H, 33333333};
    const int64_t stalls[] = {HAL_PIXEL_FORMAT_BLOB, W, H, 33333333};
    const float zoom = 1.0f;
    const int32_t partial = 1;
    const uint8_t depth = 4;
    const int32_t max_streams[] = {0, 2, 1};
    const int32_t sync = ANDROID_SYNC_MAX_LATENCY_PER_FRAME_CONTROL;
    const int32_t jpeg_max = W * H * 3 / 2 + 4096;
    const uint8_t ae_modes[] = {ANDROID_CONTROL_AE_MODE_ON};
    const int32_t fps[] = {15, 30};
    const uint8_t modes[] = {ANDROID_CONTROL_MODE_AUTO};
    const uint8_t af_modes[] = {ANDROID_CONTROL_AF_MODE_OFF};
    const uint8_t awb_modes[] = {ANDROID_CONTROL_AWB_MODE_AUTO};
    const uint8_t scene_modes[] = {ANDROID_CONTROL_SCENE_MODE_DISABLED};
    const uint8_t effects[] = {ANDROID_CONTROL_EFFECT_MODE_OFF};
    const uint8_t antibanding[] = {ANDROID_CONTROL_AE_ANTIBANDING_MODE_AUTO};
    const int32_t ae_comp_range[] = {0, 0};
    const camera_metadata_rational_t ae_comp_step = {1, 1};
    const int32_t max_regions[] = {0, 0, 0};
    const float focus = 0.0f;
    const float focal = 3.3f;
    const float aperture = 2.2f;
    const uint8_t ts_source = ANDROID_SENSOR_INFO_TIMESTAMP_SOURCE_UNKNOWN;
    const uint8_t crop = ANDROID_SCALER_CROPPING_TYPE_CENTER_ONLY;
    const int32_t thumbs[] = {0, 0, 160, 120};
    const uint8_t face_modes[] = {ANDROID_STATISTICS_FACE_DETECT_MODE_OFF};
    const int32_t max_faces = 0;
    const uint8_t noise_modes[] = {ANDROID_NOISE_REDUCTION_MODE_OFF};
    const uint8_t edge_modes[] = {ANDROID_EDGE_MODE_OFF};
    const uint8_t stab_modes[] = {ANDROID_CONTROL_VIDEO_STABILIZATION_MODE_OFF};
    const uint8_t ae_lock = ANDROID_CONTROL_AE_LOCK_AVAILABLE_FALSE;
    const uint8_t awb_lock = ANDROID_CONTROL_AWB_LOCK_AVAILABLE_FALSE;

    ADD(ANDROID_LENS_FACING, &facing, 1);
    ADD(ANDROID_SENSOR_ORIENTATION, &orientation, 1);
    ADD(ANDROID_FLASH_INFO_AVAILABLE, &flash, 1);
    const int32_t torch_levels = TORCH_LEVELS;
    ADD(ANDROID_FLASH_INFO_STRENGTH_MAXIMUM_LEVEL, &torch_levels, 1);
    ADD(ANDROID_FLASH_INFO_STRENGTH_DEFAULT_LEVEL, &torch_levels, 1);
    ADD(ANDROID_INFO_SUPPORTED_HARDWARE_LEVEL, &level, 1);
    ADD(ANDROID_REQUEST_AVAILABLE_CAPABILITIES, caps, 1);
    ADD(ANDROID_SENSOR_INFO_ACTIVE_ARRAY_SIZE, active, 4);
    ADD(ANDROID_SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE, active, 4);
    ADD(ANDROID_SENSOR_INFO_PIXEL_ARRAY_SIZE, pixel, 2);
    ADD(ANDROID_SENSOR_INFO_PHYSICAL_SIZE, phys, 2);
    ADD(ANDROID_SENSOR_INFO_TIMESTAMP_SOURCE, &ts_source, 1);
    ADD(ANDROID_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, streams, sizeof(streams) / sizeof(streams[0]));
    ADD(ANDROID_SCALER_AVAILABLE_MIN_FRAME_DURATIONS, min_durations,
        sizeof(min_durations) / sizeof(min_durations[0]));
    ADD(ANDROID_SCALER_AVAILABLE_STALL_DURATIONS, stalls, 4);
    ADD(ANDROID_SCALER_AVAILABLE_MAX_DIGITAL_ZOOM, &zoom, 1);
    ADD(ANDROID_SCALER_CROPPING_TYPE, &crop, 1);
    ADD(ANDROID_REQUEST_PARTIAL_RESULT_COUNT, &partial, 1);
    ADD(ANDROID_REQUEST_PIPELINE_MAX_DEPTH, &depth, 1);
    ADD(ANDROID_REQUEST_MAX_NUM_OUTPUT_STREAMS, max_streams, 3);
    ADD(ANDROID_SYNC_MAX_LATENCY, &sync, 1);
    ADD(ANDROID_JPEG_MAX_SIZE, &jpeg_max, 1);
    ADD(ANDROID_JPEG_AVAILABLE_THUMBNAIL_SIZES, thumbs, 4);
    ADD(ANDROID_CONTROL_AE_AVAILABLE_MODES, ae_modes, 1);
    ADD(ANDROID_CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES, fps, 2);
    ADD(ANDROID_CONTROL_AE_AVAILABLE_ANTIBANDING_MODES, antibanding, 1);
    ADD(ANDROID_CONTROL_AE_COMPENSATION_RANGE, ae_comp_range, 2);
    ADD(ANDROID_CONTROL_AE_COMPENSATION_STEP, &ae_comp_step, 1);
    ADD(ANDROID_CONTROL_AE_LOCK_AVAILABLE, &ae_lock, 1);
    ADD(ANDROID_CONTROL_AVAILABLE_MODES, modes, 1);
    ADD(ANDROID_CONTROL_AF_AVAILABLE_MODES, af_modes, 1);
    ADD(ANDROID_CONTROL_AWB_AVAILABLE_MODES, awb_modes, 1);
    ADD(ANDROID_CONTROL_AWB_LOCK_AVAILABLE, &awb_lock, 1);
    ADD(ANDROID_CONTROL_AVAILABLE_SCENE_MODES, scene_modes, 1);
    ADD(ANDROID_CONTROL_AVAILABLE_EFFECTS, effects, 1);
    ADD(ANDROID_CONTROL_AVAILABLE_VIDEO_STABILIZATION_MODES, stab_modes, 1);
    ADD(ANDROID_CONTROL_MAX_REGIONS, max_regions, 3);
    ADD(ANDROID_LENS_INFO_MINIMUM_FOCUS_DISTANCE, &focus, 1);
    ADD(ANDROID_LENS_INFO_AVAILABLE_FOCAL_LENGTHS, &focal, 1);
    ADD(ANDROID_LENS_INFO_AVAILABLE_APERTURES, &aperture, 1);
    ADD(ANDROID_STATISTICS_INFO_AVAILABLE_FACE_DETECT_MODES, face_modes, 1);
    ADD(ANDROID_STATISTICS_INFO_MAX_FACE_COUNT, &max_faces, 1);
    ADD(ANDROID_NOISE_REDUCTION_AVAILABLE_NOISE_REDUCTION_MODES, noise_modes, 1);
    ADD(ANDROID_EDGE_AVAILABLE_EDGE_MODES, edge_modes, 1);

    const int32_t request_keys[] = {ANDROID_CONTROL_MODE, ANDROID_CONTROL_AE_MODE, ANDROID_FLASH_MODE,
                                    ANDROID_CONTROL_CAPTURE_INTENT};
    const int32_t result_keys[] = {ANDROID_CONTROL_MODE, ANDROID_CONTROL_AE_MODE, ANDROID_FLASH_MODE,
                                   ANDROID_SENSOR_TIMESTAMP};
    ADD(ANDROID_REQUEST_AVAILABLE_REQUEST_KEYS, request_keys, 4);
    ADD(ANDROID_REQUEST_AVAILABLE_RESULT_KEYS, result_keys, 4);

    /* every characteristics key added above */
    int32_t chars[64];
    size_t n = get_camera_metadata_entry_count(m);
    for (size_t i = 0; i < n && i < 64; i++) {
        camera_metadata_ro_entry_t e;
        get_camera_metadata_ro_entry(m, i, &e);
        chars[i] = (int32_t)e.tag;
    }
    ADD(ANDROID_REQUEST_AVAILABLE_CHARACTERISTICS_KEYS, chars, n < 64 ? n : 64);

    sort_camera_metadata(m);
    return m;
}

static int get_number_of_cameras() { return NUM_CAMERAS; }

static int get_camera_info(int id, struct camera_info* info) {
    if (id < 0 || id >= NUM_CAMERAS || !info) return -EINVAL;
    pthread_mutex_lock(&g_lock);
    if (!g_meta[id]) {
        if (camerasUsable()) g_meta[id] = buildCharacteristics(id);
        if (!g_meta[id]) g_meta[id] = build_metadata(id);
    }
    pthread_mutex_unlock(&g_lock);
    if (!g_meta[id]) return -ENOMEM;
    memset(info, 0, sizeof(*info));
    info->facing = id ? CAMERA_FACING_FRONT : CAMERA_FACING_BACK;
    info->orientation = id ? 270 : 90;
    info->device_version = CAMERA_DEVICE_API_VERSION_3_2;
    info->static_camera_characteristics = g_meta[id];
    info->resource_cost = 100;
    info->conflicting_devices = nullptr;
    info->conflicting_devices_length = 0;
    return 0;
}

static int set_callbacks(const camera_module_callbacks_t* callbacks) {
    g_callbacks = callbacks;
    return 0;
}

static void get_vendor_tag_ops(vendor_tag_ops_t* ops) {
    if (ops) semTagOps(ops);
}

/* caller holds g_lock */
static int write_led(int id, int level) {
    char b[64], m[64];
    /* torch = the LED class brightness; max_brightness is the torch current cap */
    int value = level ? read_sysfs(led_file(id, "max_brightness", m, sizeof(m)), 1) : 0;
    if (value > 0) {
        value = (level * value + 2) / TORCH_LEVELS; /* never above max_brightness (the current cap) */
        if (value < 1) value = 1;
    }
    return write_sysfs(led_file(id, "brightness", b, sizeof(b)), value > 0 || !level ? value : 1);
}

int setLed(int camera, int level) {
    pthread_mutex_lock(&g_lock);
    const int ret = write_led(camera, level);
    pthread_mutex_unlock(&g_lock);
    return ret;
}

static bool g_busy[NUM_CAMERAS]; /* camera open: its LED belongs to the camera app */

void torchAvailable(int camera, bool available) {
    const char id[2] = {(char)('0' + camera), 0};
    pthread_mutex_lock(&g_lock);
    g_busy[camera] = !available;
    write_led(camera, 0);
    pthread_mutex_unlock(&g_lock);
    if (g_callbacks && g_callbacks->torch_mode_status_change)
        g_callbacks->torch_mode_status_change(
                g_callbacks, id, available ? TORCH_MODE_STATUS_AVAILABLE_OFF : TORCH_MODE_STATUS_NOT_AVAILABLE);
}

static int set_torch_mode(const char* camera_id, bool enabled) {
    /* "<id>" = full brightness, "<id>:<level>" = level 1..5 (turnOnTorchWithStrengthLevel) */
    if (!camera_id || camera_id[0] < '0' || camera_id[0] >= '0' + NUM_CAMERAS) return -EINVAL;
    int id = camera_id[0] - '0', level = TORCH_LEVELS;
    if (camera_id[1]) {
        if (camera_id[1] != ':' || camera_id[2] < '1' || camera_id[2] > '0' + TORCH_LEVELS || camera_id[3]) return -EINVAL;
        level = camera_id[2] - '0';
    }
    const char plain_id[2] = {camera_id[0], 0};
    pthread_mutex_lock(&g_lock);
    const int ret = g_busy[id] ? -EBUSY : write_led(id, enabled ? level : 0);
    pthread_mutex_unlock(&g_lock);
    if (ret) {
        ALOGE("torch %s: %s (%d)", enabled ? "on" : "off", strerror(-ret), ret);
        return ret;
    }
    if (g_callbacks && g_callbacks->torch_mode_status_change)
        g_callbacks->torch_mode_status_change(
                g_callbacks, plain_id,
                enabled ? TORCH_MODE_STATUS_AVAILABLE_ON : TORCH_MODE_STATUS_AVAILABLE_OFF);
    return 0;
}

static int camera_open(const hw_module_t* module, const char* id, hw_device_t** device) {
    if (!id || !device || id[0] < '0' || id[0] >= '0' + NUM_CAMERAS || id[1]) return -EINVAL;
    return openCamera(module, id[0] - '0', device);
}

static int module_init() {
    /* make sure the LED starts off and the framework sees it as available */
    char b[64];
    for (int i = 0; i < NUM_CAMERAS; i++) write_sysfs(led_file(i, "brightness", b, sizeof(b)), 0);
    return 0;
}

static hw_module_methods_t camera_module_methods = {
        .open = camera_open,
};

camera_module_t HAL_MODULE_INFO_SYM __attribute__((visibility("default"))) = {
        .common =
                {
                        .tag = HARDWARE_MODULE_TAG,
                        .module_api_version = CAMERA_MODULE_API_VERSION_2_4,
                        .hal_api_version = HARDWARE_HAL_API_VERSION,
                        .id = CAMERA_HARDWARE_MODULE_ID,
                        .name = "J3 camera",
                        .author = "LineageOS j3y17lte",
                        .methods = &camera_module_methods,
                        .dso = nullptr,
                        .reserved = {0},
                },
        .get_number_of_cameras = get_number_of_cameras,
        .get_camera_info = get_camera_info,
        .set_callbacks = set_callbacks,
        .get_vendor_tag_ops = get_vendor_tag_ops,
        .open_legacy = nullptr,
        .set_torch_mode = set_torch_mode,
        .init = module_init,
        .get_physical_camera_info = nullptr,
        .is_stream_combination_supported = nullptr,
        .notify_device_state_change = nullptr,
        .reserved = {0},
};
