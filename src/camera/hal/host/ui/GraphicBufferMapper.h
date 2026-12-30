/* stand-in for the host test: a handle is a private_handle_t whose base is ordinary memory */
#pragma once
#include <stdint.h>
#include <system/graphics.h>
#include <cutils/native_handle.h>
#include "Rect.h"
namespace android {
typedef int status_t;
struct GraphicBufferMapper {
    static GraphicBufferMapper& get();
    status_t lock(buffer_handle_t h, uint32_t usage, const Rect& r, void** out);
    status_t lockYCbCr(buffer_handle_t h, uint32_t usage, const Rect& r, android_ycbcr* out);
    status_t unlock(buffer_handle_t h);
};
}
