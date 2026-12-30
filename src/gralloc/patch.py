#!/usr/bin/env python3
# patch.py <copy of gralloc.cpp>: keeps pictures that are only drawn as textures out of the 96 MB display memory pool (vframe_heap):
#  - snapshots of recent apps and screenshots: allocated by SurfaceFlinger itself (its own display buffers carry HW_FB and stay in the pool)
#  - icons and other hardware bitmaps: usage exactly HW_TEXTURE|HW_COMPOSER; window buffers always have HW_RENDER or CPU write
# LineageOS 24 does the same in the source of SurfaceFlinger and HWUI; here both are finished Samsung programs. Nothing changes in the picture: these buffers
# are drawn by the GPU instead of by their own display layer.
import sys
p=sys.argv[1]; s=open(p).read()
a='static int gralloc_alloc(alloc_device_t* dev,'; assert s.count(a)==1
s=s.replace(a,'''static bool j3_from_surfaceflinger() {
    auto* t = android::hardware::IPCThreadState::selfOrNull();
    const int pid = t ? t->getCallingPid() : -1;
    static std::atomic<int> sf{-1}, other{-1};
    if (pid <= 0 || pid == getpid()) return false;
    if (pid == sf) return true;
    if (pid == other) return false;
    char v[PROPERTY_VALUE_MAX] = "", n[32] = "", f[32];
    bool is = property_get("init.svc_debug_pid.surfaceflinger", v, "") > 0 && atoi(v) == pid;
    if (!v[0]) {
        snprintf(f, sizeof(f), "/proc/%d/comm", pid);
        const int fd = open(f, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) { if (read(fd, n, sizeof(n) - 1) < 0) n[0] = 0; close(fd); }
        is = !strncmp(n, "surfaceflinger", 14);
    }
    (is ? sf : other) = pid;
    return is;
}
/* buffers that are only sampled by the GPU don't need the small contiguous display pool */
static bool j3_texture_only(int usage) {
    const int all = GRALLOC_USAGE_HW_COMPOSER | GRALLOC_USAGE_HW_TEXTURE | GRALLOC_USAGE_HW_RENDER;
    if ((usage & ~all) || !(usage & GRALLOC_USAGE_HW_COMPOSER) || !(usage & GRALLOC_USAGE_HW_TEXTURE)) return false;
    return !(usage & GRALLOC_USAGE_HW_RENDER) || j3_from_surfaceflinger();
}

'''+a)
a='''    err = gralloc_alloc_rgb(m->ionfd, w, h, format, usage, ion_flags, &hnd,'''; assert s.count(a)==1
s=s.replace(a,'    if (j3_texture_only(usage)) usage &= ~GRALLOC_USAGE_HW_COMPOSER;\n'+a)
s=s.replace('#include <limits.h>\n','#include <limits.h>\n#include <atomic>\n#include <cutils/properties.h>\n#include <hwbinder/IPCThreadState.h>\n',1); open(p,'w').write(s)
