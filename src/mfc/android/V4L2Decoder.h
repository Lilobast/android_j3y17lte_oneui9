// H.264 decoder for the Galaxy J3 2017 (Exynos 7570 MFC, s5p-mfc driver). Replaces AOSP's V4L2Decoder.
//
// AOSP's version needs DMABUF import, a CAPTURE queue before the header is parsed, V4L2_BUF_FLAG_LAST and physically
// contiguous (or IOMMU-mapped) gralloc buffers. s5p-mfc has none of these. This one uses the driver's own (MMAP) buffers and
// copies the picture into the graphic block: 41 MB/s for 720p30.

#ifndef ANDROID_V4L2_CODEC2_V4L2_V4L2_DECODER_H
#define ANDROID_V4L2_CODEC2_V4L2_V4L2_DECODER_H

#include <stdint.h>

#include <array>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <base/callback.h>
#include <base/memory/weak_ptr.h>

#include <ui/Rect.h>
#include <ui/Size.h>
#include <v4l2_codec2/common/VideoTypes.h>
#include <v4l2_codec2/components/VideoDecoder.h>
#include <v4l2_codec2/components/VideoFrame.h>
#include <v4l2_codec2/components/VideoFramePool.h>

namespace android {

class V4L2Decoder : public VideoDecoder {
public:
    static std::unique_ptr<VideoDecoder> Create(
            uint32_t debugStreamId, const VideoCodec& codec, const size_t inputBufferSize,
            const size_t minNumOutputBuffers, GetPoolCB getPoolCB, OutputCB outputCb,
            ErrorCB errorCb, scoped_refptr<::base::SequencedTaskRunner> taskRunner, bool isSecure);
    ~V4L2Decoder() override;

    void decode(std::unique_ptr<ConstBitstreamBuffer> buffer, DecodeCB decodeCb) override;
    void drain(DecodeCB drainCb) override;
    void flush() override;

private:
    struct Mapping {
        uint8_t* addr = nullptr;
        size_t size = 0;
    };
    struct Request {
        std::vector<uint8_t> data;  // empty: drain (drainCb set) or restart with a new SPS (both empty)
        int32_t id = -1;
        DecodeCB drainCb;
        std::string sps, pps;  // restart only
    };
    struct Picture {
        uint32_t index;
        int32_t id;
    };

    V4L2Decoder(uint32_t debugStreamId, scoped_refptr<::base::SequencedTaskRunner> taskRunner);

    bool openDevice();
    void closeDevice();
    bool queueStream(const uint8_t* data, size_t size, int32_t id);
    bool setupPictures();
    bool queuePicture(uint32_t index);
    bool restartQueues();

    void schedulePump(int ms);
    void pump();
    bool feed();
    bool collect();
    void finishDrain();
    void fetchFrame();
    void onFrameReady(std::optional<VideoFramePool::FrameWithBlockId> frameWithBlockId);
    bool copyPicture(uint32_t index, VideoFrame* frame);
    void onError(const char* what);

    const uint32_t mDebugStreamId;
    size_t mInputBufferSize = 0;
    size_t mMinNumOutputBuffers = 0;
    GetPoolCB mGetPoolCb;
    OutputCB mOutputCb;
    ErrorCB mErrorCb;

    int mFd = -1;
    std::vector<Mapping> mStream;                   // OUTPUT queue
    std::vector<uint32_t> mFreeStream;
    std::vector<std::array<Mapping, 2>> mPictures;  // CAPTURE queue: Y, CbCr
    uint32_t mStride = 0;
    ui::Size mCodedSize;
    Rect mCrop;
    bool mPicturesReady = false;

    std::string mSps, mPps;            // of the running instance
    std::string mNextSps, mNextPps;    // collected, not used yet
    std::vector<uint8_t> mConfig;      // parameter sets that arrived alone: go in front of the next picture

    std::deque<Request> mRequests;
    std::deque<Picture> mDecoded;      // waiting for a graphic block, in display order
    bool mStopSent = false;            // the front request is a drain or restart and the driver knows
    bool mEos = false;
    bool mFetching = false;
    bool mPumpPosted = false;
    bool mError = false;
    int mIdleMs = 0;

    std::unique_ptr<VideoFramePool> mPool;
    scoped_refptr<::base::SequencedTaskRunner> mTaskRunner;
    ::base::WeakPtr<V4L2Decoder> mWeakThis;
    ::base::WeakPtrFactory<V4L2Decoder> mWeakThisFactory{this};
};

}  // namespace android

#endif  // ANDROID_V4L2_CODEC2_V4L2_V4L2_DECODER_H
