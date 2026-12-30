#!/bin/bash
# test.sh: the allocator's new rule on the PC, taken from the patched source, with a pretend caller
set -e; W=~/oneui9/gralloc/t; rm -rf $W; mkdir -p $W/hwbinder $W/cutils; C=~/los24/prebuilts/clang/host/linux-x86/clang-r596125/bin/clang++
cat > $W/t.cpp <<'Q'
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include "h.h"
#define PROPERTY_VALUE_MAX 92
int gPid; const char* gProp="";
int property_get(const char* k,char* v,const char*){ strcpy(v,strcmp(k,"init.svc_debug_pid.surfaceflinger")?"":gProp); return strlen(v); }
namespace android::hardware{ struct IPCThreadState{ static IPCThreadState* selfOrNull(){ static IPCThreadState s; return gPid<0?nullptr:&s;} int getCallingPid(){return gPid;} }; }
#include "rule.inc"
int bad=0; void ck(const char* n,int u,bool want){ bool r=j3_texture_only(u); if(r!=want) bad++; printf("%s %-46s usage %05x -> %s\n",r==want?"ok  ":"FAIL",n,u,r?"normal memory":"unchanged"); }
int main(int c,char** v){ int sf=atoi(v[1]),app=atoi(v[2]); if(c>3) gProp=v[3];
 gPid=app; ck("app window (GPU)",0xb00,false); ck("app window (CPU)",0x933,false); ck("icon / hardware bitmap",0x900,true); ck("plain texture",0x100,false); ck("video",0x10900,false); ck("protected",0x4b00,false); ck("display buffer",0x1a00,false);
 gPid=sf; ck("snapshot by surfaceflinger",0xb00,true); ck("display buffer by surfaceflinger",0x1a00,false); ck("display buffer + texture",0x1b00,false); ck("snapshot readable by CPU",0xb03,false); ck("protected snapshot",0x4b00,false); ck("snapshot again (remembered)",0xb00,true);
 gPid=app; ck("app window after that",0xb00,false); gPid=-1; ck("no caller known",0xb00,false); gPid=getpid(); ck("called directly",0xb00,false); printf("%d wrong\n",bad); return bad; }
Q
grep -hE "GRALLOC_USAGE_HW_(TEXTURE|RENDER|COMPOSER|FB) " ~/los24/hardware/libhardware/include_all/hardware/gralloc.h | sed 's/^ *\(GRALLOC[A-Z_]*\) *= *\(0x[0-9A-Fa-f]*\).*/#define \1 \2/' > $W/h.h; cat $W/h.h
sed -n '/^static bool j3_from_surfaceflinger/,/^static int gralloc_alloc(/p' ~/oneui9/gralloc/new/src/gralloc.cpp | sed '$d' > $W/rule.inc; $C -std=gnu++20 -o $W/t $W/t.cpp
cp /bin/sleep $W/surfaceflinger; $W/surfaceflinger 20 & a=$!; sleep 20 & b=$!; echo "-- found by name"; $W/t $a $b; echo "-- found by init's property"; $W/t $b $a $b; kill $a $b
