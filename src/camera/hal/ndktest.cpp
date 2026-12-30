/*
 * Galaxy J3 2017: camera2 through cameraserver (NDK), without an app. Run as root:
 *   j3cam-ndk <camera 0|1> <output folder> [seconds] [frames]
 * Preview (private format, 1280x720) + YUV 640x480 repeating, then one JPEG with autofocus state and metadata.
 */
#include <android/hardware_buffer.h>
#include <camera/NdkCameraCaptureSession.h>
#include <camera/NdkCameraDevice.h>
#include <camera/NdkCameraManager.h>
#include <media/NdkImageReader.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <string>

// libbinder_ndk: the camera service calls back into the picture queues of this process (apps always have these threads)
extern "C" bool ABinderProcess_setThreadPoolMaxThreadCount(uint32_t);
extern "C" void ABinderProcess_startThreadPool();

static std::string gDir;
static std::atomic<int> gPreview, gYuv, gJpeg, gResults, gFailed, gErrors;
static int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}
#define CHECK(x)                                              \
    do {                                                      \
        int r_ = (int)(x);                                    \
        if (r_) {                                             \
            printf("FAILED %s: %d\n", #x, r_);                \
            fflush(stdout);                                   \
            _exit(1);                                         \
        }                                                     \
    } while (0)

static void save(const char* name, const void* p, size_t n) {
    FILE* f = fopen((gDir + "/" + name).c_str(), "wb");
    if (!f || fwrite(p, 1, n, f) != n) printf("cannot write %s\n", name);
    if (f) fclose(f);
}

static void onPreview(void*, AImageReader* r) {
    AImage* i = nullptr;
    if (AImageReader_acquireNextImage(r, &i) || !i) return;
    if (++gPreview == 20) {
        AHardwareBuffer* b = nullptr;
        AHardwareBuffer_Desc d = {};
        void* p = nullptr;
        if (!AImage_getHardwareBuffer(i, &b) && b) {
            AHardwareBuffer_describe(b, &d);
            printf("preview buffer %ux%u format %x stride %u usage %llx\n", d.width, d.height, d.format, d.stride,
                   (unsigned long long)d.usage);
            if (d.format == 1 && !AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, nullptr, &p) && p) {
                save("preview.rgba", p, d.stride * d.height * 4);
                AHardwareBuffer_unlock(b, nullptr);
            }
        }
    }
    AImage_delete(i);
}

static void onYuv(void*, AImageReader* r) {
    AImage* i = nullptr;
    if (AImageReader_acquireNextImage(r, &i) || !i) return;
    if (++gYuv == 20) {
        uint8_t *y = nullptr, *u = nullptr, *v = nullptr;
        int n = 0, un = 0, vn = 0, ys = 0, us = 0, step = 0;
        AImage_getPlaneData(i, 0, &y, &n);
        AImage_getPlaneData(i, 1, &u, &un);
        AImage_getPlaneData(i, 2, &v, &vn);
        AImage_getPlaneRowStride(i, 0, &ys);
        AImage_getPlaneRowStride(i, 1, &us);
        AImage_getPlanePixelStride(i, 1, &step);
        printf("yuv: %d bytes, stride %d, chroma stride %d step %d, u-v %ld\n", n, ys, us, step, (long)(u - v));
        if (y) save("yuv.y", y, n);
        if (v) save("yuv.v", v, vn);
        if (u) save("yuv.u", u, un);
    }
    AImage_delete(i);
}

static void onJpeg(void*, AImageReader* r) {
    AImage* i = nullptr;
    if (AImageReader_acquireNextImage(r, &i) || !i) return;
    uint8_t* p = nullptr;
    int n = 0;
    AImage_getPlaneData(i, 0, &p, &n);
    if (p) save("picture.jpg", p, n);
    printf("JPEG %d bytes\n", n);
    gJpeg++;
    AImage_delete(i);
}

static int u8(const ACameraMetadata* m, uint32_t tag) {
    ACameraMetadata_const_entry e;
    return ACameraMetadata_getConstEntry(m, tag, &e) ? -1 : e.data.u8[0];
}
static void onResult(void*, ACameraCaptureSession*, ACaptureRequest*, const ACameraMetadata* m) {
    const int n = ++gResults;
    if (n % 15 != 1) return;
    ACameraMetadata_const_entry exp = {}, iso = {};
    ACameraMetadata_getConstEntry(m, ACAMERA_SENSOR_EXPOSURE_TIME, &exp);
    ACameraMetadata_getConstEntry(m, ACAMERA_SENSOR_SENSITIVITY, &iso);
    printf("result %d: AE %d AF %d AWB %d exposure %lld us ISO %d\n", n, u8(m, ACAMERA_CONTROL_AE_STATE),
           u8(m, ACAMERA_CONTROL_AF_STATE), u8(m, ACAMERA_CONTROL_AWB_STATE),
           exp.count ? (long long)exp.data.i64[0] / 1000 : -1, iso.count ? iso.data.i32[0] : -1);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    setvbuf(stdout, nullptr, _IOLBF, 0);
    gDir = argv[2];
    const int seconds = argc > 3 ? atoi(argv[3]) : 60;
    const int frames = argc > 4 ? atoi(argv[4]) : 45;  // at least 20: that one is saved
    ABinderProcess_setThreadPoolMaxThreadCount(4);
    ABinderProcess_startThreadPool();
    ACameraManager* manager = ACameraManager_create();
    ACameraIdList* ids = nullptr;
    CHECK(ACameraManager_getCameraIdList(manager, &ids));
    printf("%d cameras\n", ids->numCameras);
    const int index = atoi(argv[1]);
    if (index >= ids->numCameras) return 1;
    ACameraMetadata* chars = nullptr;
    CHECK(ACameraManager_getCameraCharacteristics(manager, ids->cameraIds[index], &chars));
    ACameraMetadata_const_entry e;
    int jw = 640, jh = 480;
    CHECK(ACameraMetadata_getConstEntry(chars, ACAMERA_SCALER_AVAILABLE_STREAM_CONFIGURATIONS, &e));
    for (uint32_t i = 0; i + 3 < e.count; i += 4)
        if (e.data.i32[i] == AIMAGE_FORMAT_JPEG && !e.data.i32[i + 3] && e.data.i32[i + 1] * e.data.i32[i + 2] > jw * jh)
            jw = e.data.i32[i + 1], jh = e.data.i32[i + 2];
    printf("camera %s: facing %d level %d, %u stream sizes, JPEG %dx%d\n", ids->cameraIds[index],
           u8(chars, ACAMERA_LENS_FACING), u8(chars, ACAMERA_INFO_SUPPORTED_HARDWARE_LEVEL), e.count / 4, jw, jh);

    ACameraDevice_StateCallbacks dc = {nullptr, [](void*, ACameraDevice*) { printf("disconnected\n"); gErrors++; },
                                       [](void*, ACameraDevice*, int err) { printf("device error %d\n", err); gErrors++; }};
    ACameraDevice* device = nullptr;
    CHECK(ACameraManager_openCamera(manager, ids->cameraIds[index], &dc, &device));
    AImageReader *preview, *yuv, *jpeg;
    CHECK(AImageReader_newWithUsage(1280, 720, AIMAGE_FORMAT_PRIVATE,
                                    AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE, 3, &preview));
    CHECK(AImageReader_new(640, 480, AIMAGE_FORMAT_YUV_420_888, 3, &yuv));
    CHECK(AImageReader_new(jw, jh, AIMAGE_FORMAT_JPEG, 2, &jpeg));
    AImageReader_ImageListener lp = {nullptr, onPreview}, ly = {nullptr, onYuv}, lj = {nullptr, onJpeg};
    AImageReader_setImageListener(preview, &lp);
    AImageReader_setImageListener(yuv, &ly);
    AImageReader_setImageListener(jpeg, &lj);

    ACaptureSessionOutputContainer* outputs;
    ACaptureSessionOutputContainer_create(&outputs);
    ACaptureRequest *repeat, *still;
    CHECK(ACameraDevice_createCaptureRequest(device, TEMPLATE_PREVIEW, &repeat));
    CHECK(ACameraDevice_createCaptureRequest(device, TEMPLATE_STILL_CAPTURE, &still));
    int k = 0;
    for (AImageReader* r : {preview, yuv, jpeg}) {
        ANativeWindow* w;
        ACaptureSessionOutput* o;
        ACameraOutputTarget* t;
        CHECK(AImageReader_getWindow(r, &w));
        CHECK(ACaptureSessionOutput_create(w, &o));
        CHECK(ACaptureSessionOutputContainer_add(outputs, o));
        CHECK(ACameraOutputTarget_create(w, &t));
        CHECK(ACaptureRequest_addTarget(k < 2 ? repeat : still, t));
        k++;
    }
    ACameraCaptureSession_stateCallbacks sc = {nullptr, [](void*, ACameraCaptureSession*) {},
                                               [](void*, ACameraCaptureSession*) {}, [](void*, ACameraCaptureSession*) {}};
    ACameraCaptureSession* session = nullptr;
    CHECK(ACameraDevice_createCaptureSession(device, outputs, &sc, &session));
    ACameraCaptureSession_captureCallbacks cc = {};
    cc.onCaptureCompleted = onResult;
    cc.onCaptureFailed = [](void*, ACameraCaptureSession*, ACaptureRequest*, ACameraCaptureFailure*) { gFailed++; };
    const int64_t start = now();
    CHECK(ACameraCaptureSession_setRepeatingRequest(session, &cc, 1, &repeat, nullptr));
    while ((gPreview < frames || gYuv < frames) && now() - start < seconds * 1000 && !gErrors) usleep(20000);
    const int64_t t = now() - start;
    printf("%d preview, %d yuv frames, %d results in %lld ms\n", (int)gPreview, (int)gYuv, (int)gResults, (long long)t);
    CHECK(ACameraCaptureSession_capture(session, &cc, 1, &still, nullptr));
    while (!gJpeg && now() - start < seconds * 2000 && !gErrors) usleep(20000);
    CHECK(ACameraCaptureSession_stopRepeating(session));
    ACameraCaptureSession_close(session);
    ACameraDevice_close(device);
    const bool ok = gPreview >= frames && gYuv >= frames && gJpeg == 1 && !gErrors && !gFailed;
    printf("%s: failed requests %d, errors %d\n", ok ? "CAMERA OK" : "CAMERA NOT OK", (int)gFailed, (int)gErrors);
    fflush(stdout);
    _exit(ok ? 0 : 1);
}
