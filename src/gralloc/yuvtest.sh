#!/bin/bash
# yuvtest.sh: lock_ycbcr from the real source (orig and patched) on the PC, then Mesa's own arithmetic: do all planes lie inside the buffer?
set -e; W=~/oneui9/gralloc; T=$W/yt; rm -rf $T; mkdir -p $T; CC=~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin/clang++; H=~/los24/hardware/samsung_slsi-linaro/exynos
grep -rhoE "HAL_PIXEL_FORMAT_[A-Za-z0-9_]+ *= *0x[0-9A-Fa-f]+" $H/include/*.h ~/los24/system/core/libsystem/include/system/graphics*.h 2>/dev/null | sed 's/ *= */ /' | sort -u -k1,1 | sed 's/^/#define /' > $T/fmt.h
grep -q "HAL_PIXEL_FORMAT_YV12 " $T/fmt.h || echo "#define HAL_PIXEL_FORMAT_YV12 0x32315659" >> $T/fmt.h; grep -q "HAL_PIXEL_FORMAT_YCrCb_420_SP " $T/fmt.h || echo "#define HAL_PIXEL_FORMAT_YCrCb_420_SP 0x11" >> $T/fmt.h
grep -q "HAL_PIXEL_FORMAT_YCbCr_422_I " $T/fmt.h || echo "#define HAL_PIXEL_FORMAT_YCbCr_422_I 0x14" >> $T/fmt.h; grep -q "HAL_PIXEL_FORMAT_Y8 " $T/fmt.h || echo "#define HAL_PIXEL_FORMAT_Y8 0x20203859" >> $T/fmt.h; grep -q "HAL_PIXEL_FORMAT_Y16 " $T/fmt.h || echo "#define HAL_PIXEL_FORMAT_Y16 0x20363159" >> $T/fmt.h
for v in orig new; do sed -n '/^int gralloc_lock_ycbcr/,/^}/p' $W/$v/src/mapper.cpp > $T/$v.inc
cat > $T/$v.cpp <<Q
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <cstdlib>
#include "fmt.h"
#define ALOGE(...) (printf(__VA_ARGS__),printf("\n"))
#define ALIGN(x,a) (((x)+(a)-1)&~((size_t)(a)-1))
#define GRALLOC_USAGE_HW_VIDEO_ENCODER 0x10000
struct gralloc_module_t{}; struct private_handle_t{ int format,width,height,stride,vstride; uint64_t base,base1,base2; static int validate(const private_handle_t*){return 0;} }; typedef const private_handle_t* buffer_handle_t;
struct android_ycbcr{ void*y,*cb,*cr; size_t ystride,cstride,chroma_step; uint32_t reserved[8]; }; int maps;
static int gralloc_map(gralloc_module_t const*,private_handle_t*h){ maps++; h->base=0x7a926ef000ull; h->base1=0x7a91100000ull; h->base2=0x7a90c00000ull; return 0; }
#include "$v.inc"
int main(){ int bad=0; gralloc_module_t m; struct{int f,w,h;const char*n;}c[]={{(int)HAL_PIXEL_FORMAT_YV12,1280,720,"YV12 720p"},{(int)HAL_PIXEL_FORMAT_YV12,854,480,"YV12 480p"},{(int)HAL_PIXEL_FORMAT_YV12,1920,1080,"YV12 1080p"},{(int)HAL_PIXEL_FORMAT_YV12,176,144,"YV12 small"},{0x11,1280,720,"NV21 720p"}};
 for(auto&k:c){ int st=k.f==0x11?k.w:ALIGN(k.w,16); size_t size=k.f==0x11?st*k.h*3/2+256:st*k.h+ALIGN(st/2,16)*k.h+256; private_handle_t h{k.f,k.w,k.h,st,k.h,0,0,0}; android_ycbcr y{}; maps=0;
  int r=gralloc_lock_ycbcr(&m,&h,0,0,0,0,0,&y); uint32_t o[3]={(uint32_t)(size_t)y.y,(uint32_t)(size_t)y.cr,(uint32_t)(size_t)y.cb}; int crcb=(size_t)y.cr<(size_t)y.cb; size_t rows=k.h/2,cw=y.chroma_step==2?k.w:k.w/2;
  bool ok=!r&&crcb&&o[0]+y.ystride*k.h<=size; for(int i=1;i<(y.chroma_step==2?2:3);i++) ok=ok&&o[i]>=y.ystride*k.h&&o[i]+y.cstride*(rows-1)+cw<=size;
  private_handle_t g{k.f,k.w,k.h,st,k.h,0,0,0}; android_ycbcr z{}; gralloc_lock_ycbcr(&m,&g,0x33,0,0,k.w,k.h,&z); bool cpu=(uint64_t)z.y==0x7a926ef000ull&&(uint64_t)z.cr==0x7a926ef000ull+z.ystride*k.h&&z.ystride==y.ystride&&z.cstride==y.cstride;
  bad+=!ok||!cpu; printf("%-11s offsets %08x %08x %08x of %zu, strides %zu %zu, mapped %d: %s | CPU lock %s\n",k.n,o[0],o[1],o[2],size,y.ystride,y.cstride,maps-1,ok?"inside":"OUTSIDE THE PICTURE",cpu?"ok":"WRONG"); }
 return bad; }
Q
$CC -std=gnu++20 -w -I$T -o $T/$v $T/$v.cpp; echo "== $v"; $T/$v && echo "$v: all good" || echo "$v: $? wrong"; done
