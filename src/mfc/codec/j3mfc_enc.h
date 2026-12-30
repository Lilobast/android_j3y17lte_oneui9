// Encoder half of j3mfc.h. Included by C2SoftAvcEnc.cpp after libavc's headers.
#pragma once
#include "j3mfc.h"

#include <map>
#include <memory>
#include <mutex>

namespace j3mfc {

struct Encoder {
    // what the component has told libavc
    uint32_t w = 0, h = 0, fps = 30, bitrate = 0, gop = 30;
    IV_PROFILE_T profile = IV_PROFILE_BASE;
    bool cabac = false;

    std::unique_ptr<Device> dev;
    bool asked = false, started = false;
    int held = -1;  // stream buffer kept back until the pictures stream
    uint32_t frames = 0;
    int64_t usCopy = 0, usChip = 0;

    bool active() const { return dev != nullptr; }

    int h264Level() const {
        const uint32_t mb = ((w + 15) / 16) * ((h + 15) / 16), mbs = mb * fps;
        struct { uint32_t mbs, fs, kbit; int l; } t[] = {
                {11880, 396, 2000, V4L2_MPEG_VIDEO_H264_LEVEL_2_0},   {20250, 1620, 4000, V4L2_MPEG_VIDEO_H264_LEVEL_2_2},
                {40500, 1620, 10000, V4L2_MPEG_VIDEO_H264_LEVEL_3_0}, {108000, 3600, 14000, V4L2_MPEG_VIDEO_H264_LEVEL_3_1},
                {216000, 5120, 20000, V4L2_MPEG_VIDEO_H264_LEVEL_3_2}};
        for (auto& e : t)
            if (mbs <= e.mbs && mb <= e.fs && bitrate / 1000 <= e.kbit) return e.l;
        return V4L2_MPEG_VIDEO_H264_LEVEL_4_0;
    }

    // Opens the chip and leaves the stream header in dst. Returns its size, 0: libavc has to do it.
    size_t start(uint8_t* dst, size_t room) {
        if (!enabled("enc") || w < 64 || h < 64 || w > 1920 || h > 1920 || w * h > 1920 * 1088 || (w | h) & 1) return 0;
        auto d = std::make_unique<Device>();
        if (!d->open("/dev/video1", "s5p-mfc-enc")) return 0;
        v4l2_format f = {};
        f.type = CAP;
        f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
        f.fmt.pix_mp.num_planes = 1;
        f.fmt.pix_mp.width = w;
        f.fmt.pix_mp.height = h;
        f.fmt.pix_mp.plane_fmt[0].sizeimage = std::max<uint32_t>(1 << 18, w * h);
        if (xioctl(d->fd, VIDIOC_S_FMT, &f)) return d->fail("stream format"), 0;
        f = {};
        f.type = OUT;
        f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12M;
        f.fmt.pix_mp.num_planes = 2;
        f.fmt.pix_mp.width = w;
        f.fmt.pix_mp.height = h;
        if (xioctl(d->fd, VIDIOC_S_FMT, &f)) return d->fail("picture format"), 0;
        stride = f.fmt.pix_mp.plane_fmt[0].bytesperline;
        size0 = f.fmt.pix_mp.plane_fmt[0].sizeimage;
        size1 = f.fmt.pix_mp.plane_fmt[1].sizeimage;
        if (stride < w || size0 < size_t{stride} * h || size1 < size_t{stride} * h / 2) return 0;
        const uint32_t rate = fps < 1 ? 30 : fps > 120 ? 120 : fps;
        v4l2_streamparm sp = {};
        sp.type = OUT;
        sp.parm.output.timeperframe.numerator = 1;
        sp.parm.output.timeperframe.denominator = rate;
        if (xioctl(d->fd, VIDIOC_S_PARM, &sp)) return d->fail("frame rate"), 0;
        const bool base = profile == IV_PROFILE_BASE;
        d->ctl(V4L2_CID_MPEG_VIDEO_GOP_SIZE, gop < 1 ? 1 : gop > 65535 ? 65535 : gop);
        d->ctl(V4L2_CID_MPEG_VIDEO_B_FRAMES, 0);
        d->ctl(V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE, 1);
        d->ctl(V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE, 1);
        d->ctl(V4L2_CID_MPEG_VIDEO_BITRATE, bitrate ? bitrate : w * h * 4);
        d->ctl(V4L2_CID_MPEG_MFC51_VIDEO_RC_REACTION_COEFF, 200);
        d->ctl(V4L2_CID_MPEG_VIDEO_HEADER_MODE, V4L2_MPEG_VIDEO_HEADER_MODE_SEPARATE);
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_PROFILE,
               base ? V4L2_MPEG_VIDEO_H264_PROFILE_BASELINE : V4L2_MPEG_VIDEO_H264_PROFILE_MAIN);
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_LEVEL, h264Level());
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_ENTROPY_MODE,
               base ? V4L2_MPEG_VIDEO_H264_ENTROPY_MODE_CAVLC : V4L2_MPEG_VIDEO_H264_ENTROPY_MODE_CABAC);
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_I_FRAME_QP, 28);
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_MIN_QP, 10);
        d->ctl(V4L2_CID_MPEG_VIDEO_H264_MAX_QP, 45);
        // pictures first: the driver sizes its reference memory with their number
        if (!d->request(d->out, OUT, 2, 6) || !d->request(d->cap, CAP, 1, 3)) return 0;
        for (uint32_t i = 0; i < d->cap.b.size(); i++)
            if (!d->queue(d->cap, i, 0, 0, 0)) return 0;
        if (!d->stream(CAP, true)) return 0;
        v4l2_buffer b;
        v4l2_plane pl[2];
        const int64_t t0 = nowUs();
        int r = 0;
        while (!(r = d->dequeue(d->cap, &b, pl)) && nowUs() - t0 < 500000) usleep(200);
        if (r != 1 || !pl[0].bytesused || pl[0].bytesused > room) {
            ALOGE("j3mfc: no stream header (%d, %u bytes), software codec", r, r == 1 ? pl[0].bytesused : 0);
            return 0;
        }
        memcpy(dst, d->cap.b[b.index].p[0], pl[0].bytesused);
        held = b.index;
        started = false;
        frames = 0;
        usCopy = usChip = 0;
        dev = std::move(d);
        ALOGI("j3mfc: encoder %ux%u, %u fps, %u bit/s, key frame every %u, %s", w, h, rate, bitrate, gop, base ? "baseline" : "main");
        return pl[0].bytesused;
    }

    void stop() {
        if (dev && frames)
            ALOGI("j3mfc: encoder stops, %u pictures, copy %lld us, chip %lld us per picture", frames,
                  static_cast<long long>(usCopy / frames), static_cast<long long>(usChip / frames));
        dev.reset();
        asked = false;
    }

    IV_STATUS_T encode(const ive_video_encode_ip_t* ip, ive_video_encode_op_t* op) {
        op->u4_error_code = 0;
        op->output_present = 0;
        op->dump_recon = 0;
        op->s_inp_buf = ip->s_inp_buf;
        op->u4_is_last = 0;
        const iv_raw_buf_t& in = ip->s_inp_buf;
        if (!in.apv_bufs[0]) {  // nothing is ever waiting: every picture comes back at once
            op->u4_is_last = 1;
            return IV_SUCCESS;
        }
        Device& d = *dev;
        v4l2_buffer b;
        v4l2_plane pl[2];
        int r = 0;
        while (started && (r = d.dequeue(d.out, &b, pl)) == 1) d.out.free_.push_back(b.index);
        if (started && r < 0) return IV_FAIL;
        if (d.out.free_.empty()) return ALOGE("j3mfc: no free picture"), IV_FAIL;
        const uint32_t i = d.out.free_.back();
        d.out.free_.pop_back();
        const int64_t t0 = nowUs();
        fill(d.out.b[i], in);
        const int64_t t1 = nowUs();
        if (!d.queue(d.out, i, size0, size1, frames & 0x7fffffff)) return IV_FAIL;
        if (!started) {
            if (!d.stream(OUT, true)) return IV_FAIL;
            started = true;
            // Older kernels forget the queued picture while they set up the buffers; a late stream buffer wakes them.
            usleep(5000);
        }
        if (held >= 0) {
            if (!d.queue(d.cap, held, 0, 0, 0)) return IV_FAIL;
            held = -1;
        }
        for (;;) {
            r = d.dequeue(d.cap, &b, pl);
            if (r < 0) return IV_FAIL;
            if (r) break;
            if (nowUs() - t1 > 1000000) return ALOGE("j3mfc: the encoder does not answer"), IV_FAIL;
            pollfd p = {d.fd, POLLIN, 0};
            poll(&p, 1, 5);
            if (!(p.revents & POLLIN)) usleep(300);
        }
        usCopy += t1 - t0;
        usChip += nowUs() - t1;
        const size_t n = pl[0].bytesused;
        if (!n || b.flags & V4L2_BUF_FLAG_ERROR) return ALOGE("j3mfc: picture failed (%zu bytes)", n), IV_FAIL;
        if (n > ip->s_out_buf.u4_bufsize) {
            // the component comes back with the same picture and more room: make it a key frame, this one is lost
            ALOGW("j3mfc: %zu bytes, room for %u", n, ip->s_out_buf.u4_bufsize);
            held = b.index;
            d.ctl(V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 0);
            op->u4_error_code = IH264E_BITSTREAM_BUFFER_OVERFLOW;
            return IV_FAIL;
        }
        copyFromChip(static_cast<uint8_t*>(ip->s_out_buf.pv_buf), d.cap.b[b.index].p[0], n);
        held = b.index;
        frames++;
        op->s_out_buf = ip->s_out_buf;
        op->s_out_buf.u4_bytes = n;
        op->output_present = 1;
        op->u4_encoded_frame_type = b.flags & V4L2_BUF_FLAG_KEYFRAME ? IV_IDR_FRAME : IV_P_FRAME;
        op->u4_timestamp_low = ip->u4_timestamp_low;
        op->u4_timestamp_high = ip->u4_timestamp_high;
        return IV_SUCCESS;
    }

  private:
    uint32_t stride = 0;
    size_t size0 = 0, size1 = 0;

    void fill(Buf& o, const iv_raw_buf_t& in) {
        const uint8_t *y = static_cast<uint8_t*>(in.apv_bufs[0]), *c = static_cast<uint8_t*>(in.apv_bufs[1]);
        for (uint32_t l = 0; l < h; l++) memcpy(o.p[0] + size_t{stride} * l, y + size_t{in.au4_strd[0]} * l, w);
        for (uint32_t l = 0; l < h / 2; l++) {
            uint8_t* d = o.p[1] + size_t{stride} * l;
            const uint8_t* s = c + size_t{in.au4_strd[1]} * l;
            if (in.e_color_fmt == IV_YUV_420SP_UV)
                memcpy(d, s, w);
            else if (in.e_color_fmt == IV_YUV_420SP_VU)
                for (uint32_t x = 0; x < w; x += 16) {  // stride and buffers are multiples of 16
                    if (x + 16 <= w) vst1q_u8(d + x, vrev16q_u8(vld1q_u8(s + x)));
                    else for (uint32_t k = x; k < w; k += 2) d[k] = s[k + 1], d[k + 1] = s[k];
                }
            else
                joinToChip(d, s, static_cast<uint8_t*>(in.apv_bufs[2]) + size_t{in.au4_strd[2]} * l, w / 2);
        }
    }
};

inline std::mutex gEncLock;
inline std::map<void*, std::shared_ptr<Encoder>> gEnc;

inline std::shared_ptr<Encoder> encoderOf(void* h, bool create) {
    std::lock_guard<std::mutex> g(gEncLock);
    auto it = gEnc.find(h);
    if (it != gEnc.end()) return it->second;
    return create && h ? gEnc[h] = std::make_shared<Encoder>() : nullptr;
}

inline bool encoderActive(void* h) {
    auto e = encoderOf(h, false);
    return e && e->active();
}

// In place of ih264e_api_function
inline IV_STATUS_T encApi(iv_obj_t* h, void* ipv, void* opv) {
    const int cmd = static_cast<int*>(ipv)[1];
    if (cmd == IV_CMD_RETRIEVE_MEMREC) {
        if (auto e = encoderOf(h, false)) e->stop();
        std::lock_guard<std::mutex> g(gEncLock);
        gEnc.erase(h);
    } else if (cmd == IVE_CMD_VIDEO_CTL && h) {
        auto e = encoderOf(h, true);
        switch (static_cast<int*>(ipv)[2]) {
            case IVE_CMD_CTL_SET_DIMENSIONS: {
                auto* p = static_cast<ive_ctl_set_dimensions_ip_t*>(ipv);
                e->w = p->u4_wd;
                e->h = p->u4_ht;
                break;
            }
            case IVE_CMD_CTL_SET_FRAMERATE:
                e->fps = static_cast<ive_ctl_set_frame_rate_ip_t*>(ipv)->u4_src_frame_rate;
                break;
            case IVE_CMD_CTL_SET_BITRATE:
                e->bitrate = static_cast<ive_ctl_set_bitrate_ip_t*>(ipv)->u4_target_bitrate;
                if (e->active()) e->dev->ctl(V4L2_CID_MPEG_VIDEO_BITRATE, e->bitrate);
                break;
            case IVE_CMD_CTL_SET_GOP_PARAMS:
                e->gop = static_cast<ive_ctl_set_gop_params_ip_t*>(ipv)->u4_idr_frm_interval;
                break;
            case IVE_CMD_CTL_SET_PROFILE_PARAMS:
                e->profile = static_cast<ive_ctl_set_profile_params_ip_t*>(ipv)->e_profile;
                break;
            case IVE_CMD_CTL_SET_FRAMETYPE:
                if (e->active() && static_cast<ive_ctl_set_frame_type_ip_t*>(ipv)->e_frame_type == IV_IDR_FRAME)
                    e->dev->ctl(V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 0);
                break;
        }
    } else if (cmd == IVE_CMD_VIDEO_ENCODE && h) {
        auto e = encoderOf(h, true);
        auto* ip = &static_cast<ih264e_video_encode_ip_t*>(ipv)->s_ive_ip;
        auto* op = &static_cast<ih264e_video_encode_op_t*>(opv)->s_ive_op;
        if (!e->asked && !ip->s_inp_buf.apv_bufs[0]) {  // first call: only the header is wanted
            e->asked = true;
            if (size_t n = e->start(static_cast<uint8_t*>(ip->s_out_buf.pv_buf), ip->s_out_buf.u4_bufsize)) {
                op->u4_error_code = 0;
                op->output_present = 0;
                op->s_out_buf = ip->s_out_buf;
                op->s_out_buf.u4_bytes = n;
                return IV_SUCCESS;
            }
        } else if (e->active()) {
            return e->encode(ip, op);
        }
    }
    return ih264e_api_function(h, ipv, opv);
}

}  // namespace j3mfc
