#pragma once
#include <stddef.h>
#include <stdint.h>
struct JpegInfo {
    int quality;
    int orientation;      /* degrees clockwise: 0, 90, 180, 270 */
    int thumbW, thumbH, thumbQuality;
    int64_t exposureNs;
    int iso;
    float aperture, focalLength;
    bool flash;
    bool gps;
    double latitude, longitude, altitude;
    int64_t gpsTime;
    char gpsMethod[33];
};
/* NV21 to JPEG with EXIF. Returns the size, or 0 when it does not fit. */
size_t encodeJpeg(const uint8_t* y, const uint8_t* vu, int w, int h, int stride, const JpegInfo& info, uint8_t* out,
                  size_t capacity);
