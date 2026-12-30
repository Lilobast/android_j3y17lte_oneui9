#!/usr/bin/env python3
"""LOS 24 Codec2 component for the J3's MFC. Usage: patch-c2.py <external/v4l2_codec2>. Source changes only (no .bp), can run twice."""
import os, shutil, sys
R = sys.argv[1].rstrip("/") + "/"; H = os.path.dirname(os.path.abspath(__file__)) + "/"
shutil.copyfile(H + "V4L2Decoder.cpp", R + "v4l2/V4L2Decoder.cpp")
shutil.copyfile(H + "V4L2Decoder.h", R + "v4l2/include/v4l2_codec2/v4l2/V4L2Decoder.h")
def edit(name, old, new):
    s = open(R + name).read()
    if new in s: return print(name, "already done")
    if s.count(old) != 1: sys.exit("%s: %d matches" % (name, s.count(old)))
    open(R + name, "w").write(s.replace(old, new)); print(name, "changed")
edit("components/include/v4l2_codec2/components/VideoFrame.h", "    C2ConstGraphicBlock getGraphicBlock();\n",
     "    C2ConstGraphicBlock getGraphicBlock();\n    // J3: the decoder copies the picture into the block\n"
     "    const std::shared_ptr<C2GraphicBlock>& getWritableBlock() const { return mGraphicBlock; }\n")
edit("components/VideoFramePool.cpp", "    uint64_t usage = static_cast<uint64_t>(BufferUsage::VIDEO_DECODER);\n",
     "    // J3: written by the CPU, like a software decoder's\n    uint64_t usage = C2MemoryUsage::CPU_READ | C2MemoryUsage::CPU_WRITE;\n")
# the AOSP query opens every /dev/video* (camera too) and would start the MFC only to list the codec
edit("v4l2/V4L2ComponentFactory.cpp", """        mCapabilites = std::make_unique<SupportedCapabilities>(
                V4L2Device::queryDecodingCapabilities(*codec));
""", """        // J3: fixed values, no device access
        auto caps = std::make_unique<SupportedCapabilities>();
        caps->codec = *codec;
        for (auto profile : {C2Config::PROFILE_AVC_BASELINE, C2Config::PROFILE_AVC_CONSTRAINED_BASELINE,
                             C2Config::PROFILE_AVC_MAIN, C2Config::PROFILE_AVC_HIGH}) {
            SupportedProfile p;
            p.profile = profile;
            p.min_resolution = ui::Size(64, 64);
            p.max_resolution = ui::Size(1920, 1920);
            caps->supportedProfiles.push_back(p);
        }
        caps->defaultProfile = C2Config::PROFILE_AVC_MAIN;
        caps->supportedLevels = {
                C2Config::LEVEL_AVC_1,   C2Config::LEVEL_AVC_1B,  C2Config::LEVEL_AVC_1_1,
                C2Config::LEVEL_AVC_1_2, C2Config::LEVEL_AVC_1_3, C2Config::LEVEL_AVC_2,
                C2Config::LEVEL_AVC_2_1, C2Config::LEVEL_AVC_2_2, C2Config::LEVEL_AVC_3,
                C2Config::LEVEL_AVC_3_1, C2Config::LEVEL_AVC_3_2, C2Config::LEVEL_AVC_4,
                C2Config::LEVEL_AVC_4_1, C2Config::LEVEL_AVC_4_2};
        caps->defaultLevel = C2Config::LEVEL_AVC_3_1;
        mCapabilites = std::move(caps);
""")
