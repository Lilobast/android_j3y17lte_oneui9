#!/usr/bin/env python3
# m3-gen.py: scratch build folder for the 64-bit radio adapter of One UI 9 (AIDL radio v5/ims v4 in front of the blob's HIDL radio@1.2).
# Reads ~/los24 (compat library with the LineageOS 24 session's 1.2 changes), writes only ~/oneui9/agents/ril/m3. Makes build.ninja.
import os, subprocess, shutil, glob, sys
H=os.path.expanduser("~/"); L=H+"los24/"; M=H+"oneui9/agents/ril/m3/"; P="/mnt/e/Home/AI/LOS_J3/oneui9/src/ril/"; I=L+"out/soong/.intermediates/"
B=L+"out/host/linux-x86/bin/"; R=L+"hardware/interfaces/radio/"; A=R+"aidl/aidl_api/"
os.makedirs(M,exist_ok=True)
def run(c): 
    r=subprocess.run(c,cwd=L,capture_output=True,text=True)
    if r.returncode: print(" ".join(c)[:300],r.stderr[-1500:]); sys.exit(1)
if "nogen" not in sys.argv:
    for d in ("compat","aidl","aidlh","hidl"): shutil.rmtree(M+d,ignore_errors=True)
    shutil.copytree(R+"aidl/compat",M+"compat")
    pk={"":5,".config":5,".data":5,".ims":4,".ims.media":4,".messaging":5,".modem":5,".network":5,".sap":1,".sim":5,".voice":5}
    dirs={p:A+"android.hardware.radio"+p+"/"+str(v) for p,v in pk.items()}
    for p,d in dirs.items():
        h=open(d+"/.hash").read().split()[0]; f=subprocess.run(["find",d,"-name","*.aidl"],capture_output=True,text=True).stdout.split()
        imp=[]
        for q,e in dirs.items():
            if q!=p: imp+=["-I",e]
        run([B+"aidl","--lang=ndk","--structured","--stability=vintf","--min_sdk_version=35","--version",str(pk[p]),"--hash",h,"-I",d]+imp+["-h",M+"aidlh","-o",M+"aidl"]+f)
    for q in ["android.hardware.radio@1.%d"%i for i in range(7)]+["android.hardware.radio.config@1.%d"%i for i in range(4)]:
        for l in ("c++-headers","c++-sources"): run([B+"hidl-gen","-p",L,"-o",M+"hidl","-L",l,"-r","android.hardware:hardware/interfaces","-r","android.hidl:system/libhidl/transport",q])
cc=L+"prebuilts/clang/host/linux-x86/clang-r596125/"; T="android_vendor_arm64_armv8-a_cortex-a53"
inc=" ".join("-I"+x if not x.startswith("bionic") and not x.startswith("external/libdrm") else "-isystem "+x for x in [i.strip()[2:].strip() if i.strip().startswith("-I") else i.strip() for i in open(H+"oneui9/health.inc").read().replace("-isystem ","-I").split()] if "health" not in x)
flags=("-target aarch64-linux-android37 -march=armv8-a -mcpu=cortex-a53 -Os -fPIE -std=gnu++20 -fno-rtti -fno-exceptions -ffunction-sections -fdata-sections -nostdlibinc -D__ANDROID_VNDK__ -D__ANDROID_VENDOR__ -D__ANDROID_VENDOR_API__=202604 "
 "-DANDROID -DNDEBUG -Wno-everything -Werror=return-type "
 f"-I{M}aidlh -I{M}seh/h -I{M}hidl -I{M}compat/libradiocompat -I{M}compat/libradiocompat/include -I{M}compat/service -I{P} -I{M} -I{I}system/libhidl/transport/safe_union/1.0/android.hidl.safe_union@1.0_genc++_headers/gen ")
def src(p): return sorted(subprocess.run(["find",M+p,"-name","*.cpp"],capture_output=True,text=True).stdout.split())
lib=[f for f in src("aidl")+src("hidl")+src("compat/libradiocompat")+src("seh/cpp")]+[M+"compat/service/hidl-utils.cpp",P+"radio_seh.cpp"]
bins={"radio_adapter":[P+"radio_adapter.cpp"],"fake_radio":[P+"fake_radio.cpp"]}
def o(f): return M+"obj/"+f.replace(M,"").replace(P,"own/").replace("/","_")+".o"
crt=I+"bionic/libc/"; so=lambda d,n: I+d+"/"+T+"_shared/"+n+".so"
libs=" ".join([so("system/libhidl/libhidlbase","libhidlbase"),so("system/libbase/libbase","libbase"),so("system/core/libutils/libutils","libutils"),so("system/core/libcutils/libcutils","libcutils"),
 so("frameworks/native/libs/binder/ndk/libbinder_ndk","libbinder_ndk"),so("system/logging/liblog/liblog","liblog"),so("prebuilts/clang/host/linux-x86/libc++","libc++"),so("bionic/libc/libc","libc"),so("bionic/libm/libm","libm"),so("bionic/libdl/libdl","libdl")])
rt=glob.glob(cc+"lib/clang/*/lib/linux/libclang_rt.builtins-aarch64-android.a")[0]; uw=glob.glob(cc+"lib/clang/*/lib/linux/aarch64/libunwind.a")[0]
subprocess.run(["python3","-I",P+"fake-gen.py"],check=True)
w=[f"rule cc\n  command = cd {L} && {cc}bin/clang++ {flags} {inc} -MD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = CC $in\n",
 f"rule ar\n  command = rm -f $out && {cc}bin/llvm-ar rcs $out @$out.rsp\n  rspfile = $out.rsp\n  rspfile_content = $in\n",
 f"rule ld\n  command = {cc}bin/clang++ -target aarch64-linux-android37 -fuse-ld=lld -pie -nostdlib -Bdynamic -Wl,--gc-sections -Wl,--no-undefined -Wl,--fix-cortex-a53-843419 -Wl,-z,max-page-size=4096 -Wl,-z,relro -Wl,-z,now -Wl,--as-needed -Wl,-dynamic-linker,/system/bin/linker64 -o $out {crt}crtbegin_dynamic/{T}/crtbegin_dynamic.o $in {libs} {rt} {uw} {crt}crtend_android/{T}/crtend_android.o && {cc}bin/llvm-strip -o $out.strip $out\n"]
for f in lib+[x for b in bins.values() for x in b if os.path.exists(x)]: w.append(f"build {o(f)}: cc {f}")
w.append(f"build {M}lib.a: ar "+" ".join(o(f) for f in lib))
for b,fs in bins.items():
    if all(os.path.exists(x) for x in fs): w.append(f"build {M}{b}: ld "+" ".join(o(x) for x in fs)+f" {M}lib.a")
open(M+"build.ninja","w").write("\n".join(w)+"\n"); print(len(lib),"library sources")
