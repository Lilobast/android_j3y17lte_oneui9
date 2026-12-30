#!/usr/bin/env python3
# build.py [enc] [dec]: libcodec2_soft_avc{enc,dec}.so with the J3's video chip, compiled with the build plan's own commands
# (scr/avc.blk, scr/avc.glb: read from LineageOS 24's finished plan). Reads ~/los24, writes only ~/oneui9/avc.
import os, re, subprocess, sys
H = os.path.expanduser("~"); T = H + "/los24"; W = H + "/oneui9/avc"; P = os.path.dirname(os.path.abspath(__file__))
os.makedirs(W, exist_ok=True); os.chdir(T)
blk = open(H + "/oneui9/scr/avc.blk").read().split("\n#--\n"); G = {}
for l in open(H + "/oneui9/scr/avc.glb", errors="replace"):
    m = re.match(r"(g\.[\w.-]+) = (.*)", l)
    if m and m[1] not in G: G[m[1]] = m[2]
def ex(s):
    for _ in range(30):
        n = re.sub(r"\$\{([\w.-]+)\}", lambda m: G[m[1]], s)
        if n == s: return n.replace("$$", "$").replace("$ ", " ")
        s = n
    sys.exit("variables go in circles")
def var(b, k): m = re.search(r"^ +%s = (.*)$" % k, b, re.M); return ex(m[1]) if m else ""
def once(s, a, b):
    if s.count(a) != 1: sys.exit("%d matches for %r" % (s.count(a), a[:80]))
    return s.replace(a, b)
def run(c):
    r = subprocess.run(["bash", "-c", c], capture_output=True, text=True)
    if r.returncode: sys.exit(re.sub(r'\x1b\[[0-9;]*m', '', r.stderr or r.stdout)[:5000])
    if r.stderr.strip(): print(r.stderr[-1500:])
def source(k):
    A = "frameworks/av/media/codec2/components/avc/"
    s = subprocess.run(["git", "-C", "frameworks/av", "show", "HEAD:media/codec2/components/avc/C2SoftAvc%s.cpp" % k], capture_output=True, text=True, check=True).stdout
    if k == "Enc":
        s = once(s, "#define ive_api_function  ih264e_api_function\n", '#define ive_api_function  ::j3mfc::encApi\n')
        s = once(s, "pv_fxns = (void *)ive_api_function;", "pv_fxns = (void *)ih264e_api_function;")
        i = s.index("\nnamespace android {\n"); s = s[:i] + '\n#include "j3mfc_enc.h"\n' + s[i:]
        s, n = re.subn(r"mKeepThreadsActive = [^;]*avc_keep_threads_active\(\);", "mKeepThreadsActive = false;  // its idle threads spin (nopool.py)", s); print("thread pool off:", n)
        s = once(s, "u4_enc_speed_preset = mEncSpeed;", "u4_enc_speed_preset =\n            mSize->width * mSize->height >= 1280 * 720 ? IVE_HIGH_SPEED : mEncSpeed;  // libavc only")
        s = once(s, "            // copy to I420\n", """            if (::j3mfc::encoderActive(mCodecCtx) && layout.planes[layout.PLANE_Y].colInc == 1
                    && layout.planes[layout.PLANE_U].colInc == 2 && layout.planes[layout.PLANE_V].colInc == 2
                    && uStride == vStride && (vPlane == uPlane + 1 || uPlane == vPlane + 1)) {
                // NV12/NV21, as the camera delivers it: the video chip takes it without another copy
                const bool uv = vPlane > uPlane;
                ps_inp_raw_buf->e_color_fmt = uv ? IV_YUV_420SP_UV : IV_YUV_420SP_VU;
                ps_inp_raw_buf->apv_bufs[0] = yPlane;
                ps_inp_raw_buf->apv_bufs[1] = uv ? uPlane : vPlane;
                ps_inp_raw_buf->au4_wd[0] = ps_inp_raw_buf->au4_wd[1] = width;
                ps_inp_raw_buf->au4_ht[0] = height;
                ps_inp_raw_buf->au4_ht[1] = height / 2;
                ps_inp_raw_buf->au4_strd[0] = yStride;
                ps_inp_raw_buf->au4_strd[1] = uStride;
                return C2_OK;
            }

            // copy to I420
""")
    else:
        i = s.index("\nnamespace android {\n")
        s = s[:i] + '\n#include "j3mfc_dec.h"\n' + s[i:]
        s = once(s, "pv_fxns = (void *)ivdec_api_function;", "pv_fxns = (void *)ih264d_api_function;")
        n = s.count("ivdec_api_function("); s = s.replace("ivdec_api_function(", "::j3mfc::decApi("); print("decoder calls:", n)
    open("%s/C2SoftAvc%s.cpp" % (W, k), "w").write(s)
for k in [a.capitalize() for a in sys.argv[1:]] or ["Enc", "Dec"]:
    n = "libcodec2_soft_avc" + k.lower(); so = n + ".so"; source(k)
    cc = next(b for b in blk if ("C2SoftAvc%s.o:" % k) in b and "\n    cFlags" in b)
    ld = next(b for b in blk if "ldFlags" in b and ("soname," + so) in b)
    o = "%s/C2SoftAvc%s.o" % (W, k)
    run("%s -c %s -I%s -Iframeworks/av/media/codec2/components/avc -o %s %s/C2SoftAvc%s.cpp" % (var(cc, "ccCmd"), var(cc, "cFlags"), P, o, W, k))
    head = re.sub(r"\$\n *", "", ld.split("\n    description")[0]); objs = [x for x in head.split(":", 1)[1].split("|")[0].split() if x.endswith(".o") and "crt" not in x]
    print(so, "objects:", objs)
    lib = var(ld, "libFlags")
    run("%s %s %s %s -o %s/un-%s %s %s" % (var(ld, "ldCmd"), var(ld, "crtBegin"), o, lib, W, so, var(ld, "ldFlags"), var(ld, "crtEnd")))
    run("%s/llvm-strip --strip-unneeded -o %s/%s %s/un-%s" % (ex("${g.android.soong.cc.config.ClangBin}"), W, so, W, so))
    print(so, os.path.getsize(W + "/" + so), "bytes")
