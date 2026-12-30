// H.264 decoder for the Galaxy J3 2017 (Exynos 7570 MFC, s5p-mfc driver). See V4L2Decoder.h.

//#define LOG_NDEBUG 0
#define ATRACE_TAG ATRACE_TAG_VIDEO
#define LOG_TAG "V4L2Decoder-J3"

#include <v4l2_codec2/v4l2/V4L2Decoder.h>

#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>

#include <C2Buffer.h>
#include <base/bind.h>
#include <base/memory/ptr_util.h>
#include <log/log.h>
#include <utils/Trace.h>

namespace android {
namespace {

constexpr char kDevice[] = "/dev/video0";
constexpr uint32_t kNumStreamBuffers = 6;
constexpr uint32_t kNumExtraPictures = 3;  // may wait for a graphic block while the hardware goes on
constexpr int kPollMs = 3;
constexpr int kStuckMs = 6000;  // the driver's own watchdog acts after 10 s; give up before the user does

int xioctl(int fd, unsigned long request, void* arg) {
    int ret;
    do {
        ret = ioctl(fd, request, arg);
    } while (ret < 0 && errno == EINTR);
    return ret;
}

struct Nal {
    size_t start;  // of the start code
    size_t end;
    int type;
};

// Next NAL unit at or after |pos|. With |stopAtPicture| the end of a slice is not searched (it is the bulk of the data).
bool nextNal(const uint8_t* d, size_t size, size_t pos, Nal* nal) {
    size_t i = pos;
    while (i + 3 < size && !(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1)) i++;
    if (i + 3 >= size) return false;
    nal->type = d[i + 3] & 0x1f;
    nal->start = (i > pos && d[i - 1] == 0) ? i - 1 : i;
    nal->end = size;
    if (nal->type >= 1 && nal->type <= 5) return true;
    for (size_t k = i + 3; k + 2 < size; k++) {
        if (d[k] == 0 && d[k + 1] == 0 && (d[k + 2] == 1 || (k + 3 < size && d[k + 2] == 0 && d[k + 3] == 1))) {
            nal->end = k;
            break;
        }
    }
    return true;
}

}  // namespace

// static
std::unique_ptr<VideoDecoder> V4L2Decoder::Create(
        uint32_t debugStreamId, const VideoCodec& codec, const size_t inputBufferSize,
        const size_t minNumOutputBuffers, GetPoolCB getPoolCb, OutputCB outputCb, ErrorCB errorCb,
        scoped_refptr<::base::SequencedTaskRunner> taskRunner, bool isSecure) {
    if (codec != VideoCodec::H264 || isSecure) {
        ALOGE("only H.264 without protection");
        return nullptr;
    }
    std::unique_ptr<V4L2Decoder> decoder =
            ::base::WrapUnique<V4L2Decoder>(new V4L2Decoder(debugStreamId, std::move(taskRunner)));
    decoder->mInputBufferSize = std::clamp<size_t>(inputBufferSize, 256 * 1024, 1024 * 1024);
    decoder->mMinNumOutputBuffers = minNumOutputBuffers;
    decoder->mGetPoolCb = std::move(getPoolCb);
    decoder->mOutputCb = std::move(outputCb);
    decoder->mErrorCb = std::move(errorCb);
    // Opened here and not at the first buffer: if it fails, the framework can still take the software decoder.
    if (!decoder->openDevice()) return nullptr;
    return decoder;
}

V4L2Decoder::V4L2Decoder(uint32_t debugStreamId,
                         scoped_refptr<::base::SequencedTaskRunner> taskRunner)
      : mDebugStreamId(debugStreamId), mTaskRunner(std::move(taskRunner)) {
    mWeakThis = mWeakThisFactory.GetWeakPtr();
}

V4L2Decoder::~V4L2Decoder() {
    mWeakThisFactory.InvalidateWeakPtrs();
    mPool.reset();
    closeDevice();
}

// ---- driver ----

bool V4L2Decoder::openDevice() {
    mFd = open(kDevice, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (mFd < 0) {
        ALOGE("open %s: %s", kDevice, strerror(errno));
        return false;
    }
    v4l2_capability cap = {};
    if (xioctl(mFd, VIDIOC_QUERYCAP, &cap) || strcmp(reinterpret_cast<char*>(cap.driver), "s5p-mfc")) {
        ALOGE("%s is not the MFC", kDevice);
        closeDevice();
        return false;
    }

    v4l2_event_subscription sub = {};
    sub.type = V4L2_EVENT_EOS;
    v4l2_format fmt = {};
    fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
    fmt.fmt.pix_mp.num_planes = 1;
    fmt.fmt.pix_mp.plane_fmt[0].sizeimage = mInputBufferSize;
    v4l2_requestbuffers req = {};
    req.count = kNumStreamBuffers;
    req.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(mFd, VIDIOC_SUBSCRIBE_EVENT, &sub) || xioctl(mFd, VIDIOC_S_FMT, &fmt) ||
        xioctl(mFd, VIDIOC_REQBUFS, &req)) {
        ALOGE("stream queue: %s", strerror(errno));
        closeDevice();
        return false;
    }
    for (uint32_t i = 0; i < req.count; i++) {
        v4l2_plane plane = {};
        v4l2_buffer buf = {};
        buf.type = req.type;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.m.planes = &plane;
        buf.length = 1;
        void* p = MAP_FAILED;
        if (!xioctl(mFd, VIDIOC_QUERYBUF, &buf))
            p = mmap(nullptr, plane.length, PROT_READ | PROT_WRITE, MAP_SHARED, mFd, plane.m.mem_offset);
        if (p == MAP_FAILED) {
            ALOGE("stream buffer %u: %s", i, strerror(errno));
            closeDevice();
            return false;
        }
        mStream.push_back({static_cast<uint8_t*>(p), plane.length});
        mFreeStream.push_back(i);
    }
    mPicturesReady = false;
    mStopSent = mEos = false;
    mSps.clear();
    mPps.clear();
    return true;
}

void V4L2Decoder::closeDevice() {
    for (auto& m : mStream) munmap(m.addr, m.size);
    for (auto& p : mPictures)
        for (auto& m : p)
            if (m.addr) munmap(m.addr, m.size);
    mStream.clear();
    mFreeStream.clear();
    mPictures.clear();
    mDecoded.clear();
    mPicturesReady = false;
    if (mFd >= 0) close(mFd);
    mFd = -1;
}

// Needs a free stream buffer.
bool V4L2Decoder::queueStream(const uint8_t* data, size_t size, int32_t id) {
    const uint32_t index = mFreeStream.back();
    if (size > mStream[index].size) {
        ALOGE("picture of %zu bytes, buffer has %zu", size, mStream[index].size);
        return false;
    }
    memcpy(mStream[index].addr, data, size);
    v4l2_plane plane = {};
    plane.bytesused = size;
    v4l2_buffer buf = {};
    buf.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = index;
    buf.timestamp.tv_sec = id;
    buf.m.planes = &plane;
    buf.length = 1;
    if (xioctl(mFd, VIDIOC_QBUF, &buf)) {
        ALOGE("QBUF stream: %s", strerror(errno));
        return false;
    }
    mFreeStream.pop_back();
    return true;
}

bool V4L2Decoder::queuePicture(uint32_t index) {
    v4l2_plane planes[2] = {};
    v4l2_buffer buf = {};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = index;
    buf.m.planes = planes;
    buf.length = 2;
    if (xioctl(mFd, VIDIOC_QBUF, &buf)) {
        ALOGE("QBUF picture: %s", strerror(errno));
        return false;
    }
    return true;
}

// The header is queued and streaming. G_FMT waits until the firmware has parsed it.
bool V4L2Decoder::setupPictures() {
    ATRACE_CALL();
    v4l2_format fmt = {};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    v4l2_crop crop = {};
    crop.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    v4l2_control ctrl = {};
    ctrl.id = V4L2_CID_MIN_BUFFERS_FOR_CAPTURE;
    if (xioctl(mFd, VIDIOC_G_FMT, &fmt) || xioctl(mFd, VIDIOC_G_CROP, &crop) ||
        xioctl(mFd, VIDIOC_G_CTRL, &ctrl)) {
        ALOGE("header not accepted: %s", strerror(errno));
        return false;
    }
    const v4l2_pix_format_mplane& pix = fmt.fmt.pix_mp;
    mStride = pix.plane_fmt[0].bytesperline;
    mCodedSize = ui::Size(pix.width, pix.height);
    mCrop = Rect(crop.c.left, crop.c.top, crop.c.left + crop.c.width, crop.c.top + crop.c.height);
    if (mCrop.isEmpty() || mCrop.left < 0 || mCrop.top < 0 || mCrop.right > mCodedSize.width ||
        mCrop.bottom > mCodedSize.height || mStride < pix.width) {
        ALOGE("bad picture size");
        return false;
    }

    v4l2_requestbuffers req = {};
    req.count = ctrl.value + kNumExtraPictures;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(mFd, VIDIOC_REQBUFS, &req)) {
        ALOGE("REQBUFS %u pictures: %s", ctrl.value + kNumExtraPictures, strerror(errno));
        return false;
    }
    ALOGI("#%u: %dx%d (buffer %dx%d, stride %u), %u pictures", mDebugStreamId, mCrop.getWidth(),
          mCrop.getHeight(), mCodedSize.width, mCodedSize.height, mStride, req.count);
    mPictures.resize(req.count);
    for (uint32_t i = 0; i < req.count; i++) {
        v4l2_plane planes[2] = {};
        v4l2_buffer buf = {};
        buf.type = req.type;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.m.planes = planes;
        buf.length = 2;
        if (xioctl(mFd, VIDIOC_QUERYBUF, &buf)) return false;
        for (int p = 0; p < 2; p++) {
            void* a = mmap(nullptr, planes[p].length, PROT_READ, MAP_SHARED, mFd, planes[p].m.mem_offset);
            if (a == MAP_FAILED) return false;
            mPictures[i][p] = {static_cast<uint8_t*>(a), planes[p].length};
        }
        if (mPictures[i][0].size < size_t{mStride} * mCodedSize.height ||
            mPictures[i][1].size < size_t{mStride} * mCodedSize.height / 2) {
            ALOGE("picture buffers are too small");
            return false;
        }
        if (!queuePicture(i)) return false;
    }
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (xioctl(mFd, VIDIOC_STREAMON, &type)) return false;

    // Only one pool at a time.
    mPool.reset();
    mFetching = false;
    mPool = mGetPoolCb.Run(ui::Size((mCrop.getWidth() + 15) & ~15, (mCrop.getHeight() + 15) & ~15),
                           HalPixelFormat::YCBCR_420_888,
                           std::max<size_t>(mMinNumOutputBuffers, req.count));
    if (!mPool) return false;
    mPicturesReady = true;
    return true;
}

// Drop everything in the driver, keep the instance: flush, and after the end of a stream.
bool V4L2Decoder::restartQueues() {
    int out = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, cap = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if (xioctl(mFd, VIDIOC_STREAMOFF, &cap) || xioctl(mFd, VIDIOC_STREAMOFF, &out)) return false;
    mDecoded.clear();
    mFreeStream.clear();
    for (uint32_t i = 0; i < mStream.size(); i++) mFreeStream.push_back(i);
    v4l2_event ev = {};
    while (!xioctl(mFd, VIDIOC_DQEVENT, &ev)) {
    }
    mStopSent = mEos = false;
    for (uint32_t i = 0; i < mPictures.size(); i++)
        if (!queuePicture(i)) return false;
    return !xioctl(mFd, VIDIOC_STREAMON, &cap) && !xioctl(mFd, VIDIOC_STREAMON, &out);
}

// ---- requests ----

void V4L2Decoder::decode(std::unique_ptr<ConstBitstreamBuffer> buffer, DecodeCB decodeCb) {
    ATRACE_CALL();
    if (mError) {
        mTaskRunner->PostTask(FROM_HERE, ::base::BindOnce(std::move(decodeCb), DecodeStatus::kError));
        return;
    }
    // |dmabuf| already is the part of the block given by offset and size.
    C2ReadView view = buffer->dmabuf.map().get();
    if (view.error() != C2_OK) {
        ALOGE("cannot read the stream buffer");
        mTaskRunner->PostTask(FROM_HERE, ::base::BindOnce(std::move(decodeCb), DecodeStatus::kError));
        onError("input");
        return;
    }
    const uint8_t* d = view.data();
    const size_t size = view.capacity();

    // Parameter sets often come alone (csd-0, csd-1). The driver takes one picture per buffer, so they wait for it.
    bool picture = false;
    Nal nal;
    for (size_t pos = 0; nextNal(d, size, pos, &nal); pos = nal.end) {
        if (nal.type >= 1 && nal.type <= 5) {
            picture = true;
            break;
        }
        std::string unit(reinterpret_cast<const char*>(d) + nal.start, nal.end - nal.start);
        if (nal.type == 7) {
            // the start code may have 3 or 4 bytes: compare without it
            const std::string body = unit.substr(unit.find('\1') + 1);
            if (mNextSps.empty() || mNextSps.substr(mNextSps.find('\1') + 1) != body) {
                mNextSps = unit;
                mNextPps.clear();
            }
        } else if (nal.type == 8 && mNextPps.find(unit.substr(unit.find('\1') + 1)) == std::string::npos) {
            mNextPps += unit;
        }
    }

    if (!picture) {
        mConfig.insert(mConfig.end(), d, d + size);
    } else if (mNextSps.empty() || mNextPps.empty()) {
        ALOGW("picture %d without SPS/PPS dropped", buffer->id);
    } else {
        Request last;  // a new SPS means a new instance: the old one is drained first
        const std::string* active = &mSps;
        for (const auto& r : mRequests)
            if (!r.sps.empty()) active = &r.sps;
        if (*active != mNextSps) {
            last.sps = mNextSps;
            last.pps = mNextPps;
            mRequests.push_back(std::move(last));
        }
        Request r;
        r.id = buffer->id;
        r.data.reserve(mConfig.size() + size);
        r.data = std::move(mConfig);
        mConfig.clear();
        r.data.insert(r.data.end(), d, d + size);
        mRequests.push_back(std::move(r));
    }
    // The data is copied, the framework can have its buffer back.
    mTaskRunner->PostTask(FROM_HERE, ::base::BindOnce(std::move(decodeCb), DecodeStatus::kOk));
    schedulePump(0);
}

void V4L2Decoder::drain(DecodeCB drainCb) {
    if (mError) {
        mTaskRunner->PostTask(FROM_HERE, ::base::BindOnce(std::move(drainCb), DecodeStatus::kError));
        return;
    }
    Request r;
    r.drainCb = std::move(drainCb);
    mRequests.push_back(std::move(r));
    schedulePump(0);
}

void V4L2Decoder::flush() {
    ATRACE_CALL();
    if (mError) return;
    for (auto& r : mRequests) {
        if (r.drainCb) std::move(r.drainCb).Run(DecodeStatus::kAborted);
    }
    mRequests.clear();
    mConfig.clear();
    mIdleMs = 0;
    if (mPicturesReady && !restartQueues()) onError("flush");
}

// ---- work ----

void V4L2Decoder::schedulePump(int ms) {
    if (mPumpPosted) return;
    mPumpPosted = true;
    mTaskRunner->PostDelayedTask(FROM_HERE, ::base::BindOnce(&V4L2Decoder::pump, mWeakThis),
                                 ::base::TimeDelta::FromMilliseconds(ms));
}

void V4L2Decoder::pump() {
    mPumpPosted = false;
    if (mError) return;
    const size_t freeBefore = mFreeStream.size(), requestsBefore = mRequests.size();
    const bool waiting = !mDecoded.empty();  // for the display side: not the hardware's fault
    if (!collect() || !feed()) return onError("decode");
    if (mEos && mDecoded.empty()) finishDrain();
    if (mError) return;
    fetchFrame();

    const bool busy = !mRequests.empty() || mFreeStream.size() < mStream.size();
    if (!busy) {
        mIdleMs = 0;
        return;  // decoded pictures that are still in the hardware come out with the next input or the drain
    }
    if (waiting || !mDecoded.empty() || mFreeStream.size() != freeBefore || mRequests.size() != requestsBefore) {
        mIdleMs = 0;
    } else if ((mIdleMs += kPollMs) > kStuckMs) {
        return onError("no progress");
    }
    schedulePump(kPollMs);
}

bool V4L2Decoder::feed() {
    while (!mRequests.empty() && !mStopSent) {
        Request& r = mRequests.front();
        if (!r.data.empty()) {
            if (mFreeStream.empty()) return true;
            if (!queueStream(r.data.data(), r.data.size(), r.id)) return false;
            mRequests.pop_front();
            continue;
        }
        if (mPicturesReady) {  // drain, or the end of the old instance
            v4l2_decoder_cmd cmd = {};
            cmd.cmd = V4L2_DEC_CMD_STOP;
            if (xioctl(mFd, VIDIOC_DECODER_CMD, &cmd)) return false;
            mStopSent = true;
            return true;
        }
        // nothing was decoded yet
        if (r.drainCb) {
            DecodeCB cb = std::move(r.drainCb);
            mRequests.pop_front();
            mTaskRunner->PostTask(FROM_HERE, ::base::BindOnce(std::move(cb), DecodeStatus::kOk));
            continue;
        }
        mSps = r.sps;
        mPps = r.pps;
        mRequests.pop_front();
        const std::string header = mSps + mPps;
        int type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        if (!queueStream(reinterpret_cast<const uint8_t*>(header.data()), header.size(), 0) ||
            xioctl(mFd, VIDIOC_STREAMON, &type) || !setupPictures())
            return false;
    }
    return true;
}

bool V4L2Decoder::collect() {
    if (!mPicturesReady) return true;
    for (;;) {
        v4l2_plane plane = {};
        v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.m.planes = &plane;
        buf.length = 1;
        if (xioctl(mFd, VIDIOC_DQBUF, &buf)) {
            if (errno == EAGAIN) break;
            return false;
        }
        mFreeStream.push_back(buf.index);
    }
    for (;;) {
        v4l2_plane planes[2] = {};
        v4l2_buffer buf = {};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.m.planes = planes;
        buf.length = 2;
        if (xioctl(mFd, VIDIOC_DQBUF, &buf)) {
            if (errno == EAGAIN) break;
            return false;
        }
        if (planes[0].bytesused) {
            mDecoded.push_back({buf.index, static_cast<int32_t>(buf.timestamp.tv_sec)});
        } else if (!queuePicture(buf.index)) {
            return false;
        }
    }
    v4l2_event ev = {};
    while (!xioctl(mFd, VIDIOC_DQEVENT, &ev))
        if (ev.type == V4L2_EVENT_EOS && mStopSent) mEos = true;
    return true;
}

// The hardware has given its last picture and all of them are delivered.
void V4L2Decoder::finishDrain() {
    Request r = std::move(mRequests.front());
    mRequests.pop_front();
    if (r.drainCb) {
        if (!restartQueues()) return onError("restart after the end");
        std::move(r.drainCb).Run(DecodeStatus::kOk);
    } else {
        closeDevice();
        if (!openDevice()) return onError("reopen for a new size");
        mRequests.push_front(std::move(r));  // now without pictures: feed() starts with the new header
    }
    schedulePump(0);
}

void V4L2Decoder::fetchFrame() {
    if (mDecoded.empty() || mFetching || !mPool) return;
    mFetching = mPool->getVideoFrame(::base::BindOnce(&V4L2Decoder::onFrameReady, mWeakThis));
}

void V4L2Decoder::onFrameReady(std::optional<VideoFramePool::FrameWithBlockId> frameWithBlockId) {
    ATRACE_CALL();
    mFetching = false;
    if (mError) return;
    if (!frameWithBlockId) return onError("no graphic block");
    if (mDecoded.empty()) return;  // flushed meanwhile
    const Picture picture = mDecoded.front();
    mDecoded.pop_front();
    std::unique_ptr<VideoFrame> frame = std::move(frameWithBlockId->first);
    if (!copyPicture(picture.index, frame.get()) || !queuePicture(picture.index)) return onError("copy");
    frame->setBitstreamId(picture.id);
    frame->setVisibleRect(Rect(mCrop.getWidth(), mCrop.getHeight()));
    mOutputCb.Run(std::move(frame));
    fetchFrame();
    schedulePump(0);
}

bool V4L2Decoder::copyPicture(uint32_t index, VideoFrame* frame) {
    ATRACE_CALL();
    C2GraphicView view = frame->getWritableBlock()->map().get();
    if (view.error() != C2_OK) {
        ALOGE("cannot map the graphic block: %d", view.error());
        return false;
    }
    const C2PlanarLayout layout = view.layout();
    if (layout.type != C2PlanarLayout::TYPE_YUV || layout.numPlanes != 3) {
        ALOGE("graphic block is not YUV 4:2:0");
        return false;
    }
    const uint32_t w = mCrop.getWidth(), h = mCrop.getHeight(), cw = (w + 1) / 2, ch = (h + 1) / 2;
    if (view.width() < w || view.height() < h) return false;
    const C2PlaneInfo &yi = layout.planes[C2PlanarLayout::PLANE_Y], &ui = layout.planes[C2PlanarLayout::PLANE_U],
                      &vi = layout.planes[C2PlanarLayout::PLANE_V];
    uint8_t* y = view.data()[C2PlanarLayout::PLANE_Y];
    uint8_t* u = view.data()[C2PlanarLayout::PLANE_U];
    uint8_t* v = view.data()[C2PlanarLayout::PLANE_V];
    const uint8_t* sy = mPictures[index][0].addr + mCrop.top * mStride + mCrop.left;
    const uint8_t* sc = mPictures[index][1].addr + mCrop.top / 2 * mStride + (mCrop.left & ~1);

    if (yi.colInc != 1) return false;
    for (uint32_t l = 0; l < h; l++) memcpy(y + ptrdiff_t{yi.rowInc} * l, sy + size_t{mStride} * l, w);
    if (ui.colInc == 2 && vi.colInc == 2 && v == u + 1) {  // NV12, as the hardware writes it
        for (uint32_t l = 0; l < ch; l++) memcpy(u + ptrdiff_t{ui.rowInc} * l, sc + size_t{mStride} * l, cw * 2);
        return true;
    }
    std::vector<uint8_t> line(cw * 2);  // the source is uncached: read it once, in one go
    for (uint32_t l = 0; l < ch; l++) {
        memcpy(line.data(), sc + size_t{mStride} * l, cw * 2);
        uint8_t *du = u + ptrdiff_t{ui.rowInc} * l, *dv = v + ptrdiff_t{vi.rowInc} * l;
        const uint8_t* s = line.data();
        if (ui.colInc == 1 && vi.colInc == 1) {
            for (uint32_t x = 0; x < cw; x++) du[x] = s[2 * x], dv[x] = s[2 * x + 1];
        } else {
            for (uint32_t x = 0; x < cw; x++) du[x * ui.colInc] = s[2 * x], dv[x * vi.colInc] = s[2 * x + 1];
        }
    }
    return true;
}

void V4L2Decoder::onError(const char* what) {
    if (mError) return;
    ALOGE("#%u: %s failed (%s), giving up", mDebugStreamId, what, strerror(errno));
    mError = true;
    mErrorCb.Run();
}

}  // namespace android
