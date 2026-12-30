// Decoder half of j3mfc.h. Included by C2SoftAvcDec.cpp after libavc's headers.
//
// libavc reads the headers (picture size, colours) as before. The chip starts with the first picture and gets the parameter
// sets libavc has consumed. New parameter sets in the stream: "resolution changed", the component then drains and starts over.
// After a flush the chip is closed and opened again with the next picture.
#pragma once
#include "j3mfc.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace j3mfc {

// The chip's memory is slow to read for one core (1920x1080: 17 ms); three cores share a big picture, strip by strip.
class Copiers {
  public:
    ~Copiers() {
        {
            std::lock_guard<std::mutex> g(lock);
            quit = true;
        }
        go.notify_all();
        for (auto& t : threads) t.join();
    }

    void run(uint32_t count, std::function<void(uint32_t)> f) {
        while (threads.size() < 2) threads.emplace_back([this] { helper(); });
        {
            std::lock_guard<std::mutex> g(lock);
            work = std::move(f);
            strips = count;
            next = 0;
            busy = threads.size();
            round++;
        }
        go.notify_all();
        strip();
        std::unique_lock<std::mutex> g(lock);
        done.wait(g, [this] { return !busy; });
    }

  private:
    void strip() {
        for (uint32_t i; (i = next.fetch_add(1)) < strips;) work(i);
    }

    void helper() {
        std::unique_lock<std::mutex> g(lock);
        for (uint32_t seen = 0;;) {
            go.wait(g, [&] { return quit || round != seen; });
            if (quit) return;
            seen = round;
            g.unlock();
            strip();
            g.lock();
            if (!--busy) done.notify_one();
        }
    }

    std::vector<std::thread> threads;
    std::mutex lock;
    std::condition_variable go, done;
    std::function<void(uint32_t)> work;
    std::atomic<uint32_t> next{0};
    uint32_t strips = 0, round = 0;
    size_t busy = 0;
    bool quit = false;
};

struct Nal {
    size_t start, begin, end;  // start code, first byte, end
    int type;
};

inline bool nextNal(const uint8_t* d, size_t n, size_t pos, Nal* o) {
    auto code = [&](size_t p) {
        for (; p + 3 <= n; p++)
            if (!d[p] && !d[p + 1] && d[p + 2] == 1) return p;
        return n;
    };
    const size_t s = code(pos);
    if (s + 3 >= n) return false;
    o->start = s && !d[s - 1] ? s - 1 : s;
    o->begin = s + 3;
    o->end = code(s + 3);
    o->type = d[s + 3] & 31;
    return true;
}

inline std::string nalText(const uint8_t* d, const Nal& n) {
    size_t e = n.end;
    while (e > n.begin && !d[e - 1]) e--;
    return std::string(reinterpret_cast<const char*>(d + n.begin), e - n.begin);
}

struct Decoder {
    uint32_t w = 0, h = 0, dstStride = 0;
    bool headerMode = false, useSoft = false;
    std::map<std::string, std::string> sets;  // parameter sets in use: type and id -> NAL
    std::unique_ptr<Device> dev;
    bool ready = false, draining = false, eos = false;

    bool active() const { return dev != nullptr; }

    static std::string key(const std::string& n) { return n.substr(0, 1) + ((n[0] & 31) == 7 ? "" : std::string(1, n.size() > 1 ? n[1] : 0)); }

    void remember(const uint8_t* d, size_t n) {
        Nal x;
        for (size_t p = 0; nextNal(d, n, p, &x); p = x.end)
            if (x.type == 7 || x.type == 8) {
                auto t = nalText(d, x);
                sets[key(t)] = t;
            }
    }

    std::string headers() const {
        std::string s;
        for (int type : {7, 8})
            for (auto& e : sets)
                if ((e.second[0] & 31) == type) s += std::string("\0\0\0\1", 4) + e.second;
        return s;
    }

    // Can the chip do it? 8 bit 4:2:0, up to High profile
    bool suitable() const {
        for (auto& e : sets)
            if ((e.second[0] & 31) == 7) {
                const uint8_t profile = e.second.size() > 1 ? e.second[1] : 0;
                if (profile != 66 && profile != 77 && profile != 100) return false;
            }
        return !sets.empty() && w >= 48 && h >= 48 && w <= 1920 && h <= 1920 && size_t{w} * h <= 1920 * 1088;
    }

    bool open() {
        auto d = std::make_unique<Device>();
        if (!d->open("/dev/video0", "s5p-mfc-dec")) return false;
        v4l2_event_subscription sub = {};
        sub.type = V4L2_EVENT_EOS;
        v4l2_format f = {};
        f.type = OUT;
        f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
        f.fmt.pix_mp.num_planes = 1;
        f.fmt.pix_mp.plane_fmt[0].sizeimage = std::clamp<uint32_t>(w * h * 3 / 4, 1 << 18, 3 << 19);
        if (xioctl(d->fd, VIDIOC_SUBSCRIBE_EVENT, &sub) || xioctl(d->fd, VIDIOC_S_FMT, &f)) return d->fail("stream format");
        if (!d->request(d->out, OUT, 1, 4)) return false;
        dev = std::move(d);
        ready = draining = eos = false;
        waiting.clear();
        pictures = 0;
        usCopy = usWait = 0;
        return true;
    }

    void close() {
        if (dev && pictures)
            ALOGI("j3mfc: decoder stops, %u pictures, copy %lld us, waited %lld us per picture", pictures,
                  static_cast<long long>(usCopy / pictures), static_cast<long long>(usWait / pictures));
        waiting.clear();
        dev.reset();
        ready = draining = eos = false;
    }

    // The header is queued: ask for its picture format, take picture buffers and start.
    bool setup() {
        Device& d = *dev;
        if (!d.stream(OUT, true)) return false;
        v4l2_format f = {};
        f.type = CAP;
        v4l2_crop c = {};
        c.type = CAP;
        v4l2_control m = {};
        m.id = V4L2_CID_MIN_BUFFERS_FOR_CAPTURE;
        if (xioctl(d.fd, VIDIOC_G_FMT, &f) || xioctl(d.fd, VIDIOC_G_CROP, &c) || xioctl(d.fd, VIDIOC_G_CTRL, &m))
            return d.fail("stream header");
        const auto& p = f.fmt.pix_mp;
        stride = p.plane_fmt[0].bytesperline;
        left = c.c.left & ~1;
        top = c.c.top & ~1;
        if (c.c.left < 0 || c.c.top < 0 || c.c.width != w || c.c.height != h || left + w > p.width || top + h > p.height ||
            stride < p.width) {
            ALOGE("j3mfc: chip sees %ux%u, libavc %ux%u", c.c.width, c.c.height, w, h);
            return false;
        }
        if (!d.request(d.cap, CAP, 2, m.value + 3)) return false;
        for (uint32_t i = 0; i < d.cap.b.size(); i++) {
            if (d.cap.b[i].len[0] < size_t{stride} * p.height || d.cap.b[i].len[1] < size_t{stride} * p.height / 2) return false;
            if (!d.queue(d.cap, i, 0, 0, 0)) return false;
        }
        if (!d.stream(CAP, true)) return false;
        minBuffers = m.value;
        ALOGI("j3mfc: decoder %ux%u, stride %u, %zu pictures (%d needed)", w, h, stride, d.cap.b.size(), m.value);
        return ready = true;
    }

    bool collect() {
        Device& d = *dev;
        v4l2_buffer b;
        v4l2_plane pl[2];
        int r;
        while ((r = d.dequeue(d.out, &b, pl)) == 1) d.out.free_.push_back(b.index);
        if (r < 0) return false;
        if (!ready) return true;
        while ((r = d.dequeue(d.cap, &b, pl)) == 1) {
            if (pl[0].bytesused)
                waiting.push_back({b.index, static_cast<uint32_t>(b.timestamp.tv_sec)});
            else if (!d.queue(d.cap, b.index, 0, 0, 0))
                return false;
        }
        if (r < 0) return false;
        v4l2_event ev = {};
        while (!xioctl(d.fd, VIDIOC_DQEVENT, &ev))
            if (ev.type == V4L2_EVENT_EOS && draining) eos = true;
        return true;
    }

    bool send(const uint8_t* d, size_t n, const std::string& before, uint32_t id) {
        Device& v = *dev;
        for (const int64_t t0 = nowUs(); v.out.free_.empty();) {
            if (!collect()) return false;
            if (!v.out.free_.empty()) break;
            // all picture buffers may be waiting for their turn: the caller has to take some
            if (nowUs() - t0 > 1000000) return ALOGE("j3mfc: the decoder does not take the stream"), false;
            usleep(500);
        }
        const uint32_t i = v.out.free_.back();
        if (before.size() + n > v.out.b[i].len[0]) return ALOGE("j3mfc: picture of %zu bytes is too big", n), false;
        memcpy(v.out.b[i].p[0], before.data(), before.size());
        memcpy(v.out.b[i].p[0] + before.size(), d, n);
        if (!v.queue(v.out, i, before.size() + n, 0, id)) return false;
        v.out.free_.pop_back();
        return true;
    }

    void copy(const ivd_out_bufdesc_t& o, uint32_t index) {
        const Buf& b = dev->cap.b[index];
        const uint8_t *y = b.p[0] + size_t{stride} * top + left, *c = b.p[1] + size_t{stride} * (top / 2) + left;
        const size_t ds = dstStride ? dstStride : w, dc = ds / 2;
        const auto strip = [&](uint32_t i) {
            for (uint32_t l = i * 16; l < std::min(h, i * 16 + 16); l++)
                copyFromChip(o.pu1_bufs[0] + ds * l, y + size_t{stride} * l, w);
            for (uint32_t l = i * 8; l < std::min((h + 1) / 2, i * 8 + 8); l++)
                splitFromChip(o.pu1_bufs[1] + dc * l, o.pu1_bufs[2] + dc * l, c + size_t{stride} * l, (w + 1) / 2);
        };
        const uint32_t strips = (h + 15) / 16;
        if (size_t{w} * h >= 1280 * 720) {
            copiers.run(strips, strip);
        } else {
            for (uint32_t i = 0; i < strips; i++) strip(i);
        }
    }

    // One picture for the caller if there is one
    bool give(const ivd_video_decode_ip_t* ip, ivd_video_decode_op_t* op) {
        if (waiting.empty()) return true;
        const auto p = waiting.front();
        waiting.pop_front();
        const int64_t t0 = nowUs();
        copy(ip->s_out_buffer, p.index);
        usCopy += nowUs() - t0;
        pictures++;
        op->u4_output_present = 1;
        op->u4_ts = p.id;
        return dev->queue(dev->cap, p.index, 0, 0, 0);
    }

    IV_API_CALL_STATUS_T error(ivd_video_decode_op_t* op, const char* what) {
        ALOGE("j3mfc: decoding failed: %s", what);
        op->u4_error_code = 1 << IVD_FATALERROR;
        op->u4_output_present = 0;
        close();
        return IV_FAIL;
    }

    IV_API_CALL_STATUS_T decode(const ivd_video_decode_ip_t* ip, ivd_video_decode_op_t* op) {
        op->u4_error_code = 0;
        op->u4_num_bytes_consumed = ip->u4_num_Bytes;
        op->u4_pic_wd = w;
        op->u4_pic_ht = h;
        op->u4_frame_decoded_flag = 0;
        op->u4_output_present = 0;
        op->u4_progressive_frame_flag = 1;
        op->i4_reorder_depth = -1;  // keep what the component has
        const uint8_t* d = static_cast<const uint8_t*>(ip->pv_stream_buffer);
        const size_t n = ip->u4_num_Bytes;

        if (!d || !n) {  // drain
            if (!dev) return IV_FAIL;
            if (!draining) {
                draining = true;
                v4l2_decoder_cmd c = {};
                c.cmd = V4L2_DEC_CMD_STOP;
                if (!ready || xioctl(dev->fd, VIDIOC_DECODER_CMD, &c)) eos = true;
            }
            for (const int64_t t0 = nowUs(); waiting.empty() && !eos;) {
                if (!collect()) return error(op, "end of the stream");
                if (!waiting.empty() || eos) break;
                if (nowUs() - t0 > 500000) {
                    ALOGW("j3mfc: no end of the stream");
                    break;
                }
                usleep(500);
            }
            if (!collect()) return error(op, "last pictures");
            if (!waiting.empty()) return give(ip, op) ? IV_SUCCESS : error(op, "last pictures");
            close();
            return IV_FAIL;  // nothing left
        }

        bool picture = false, changed = false;
        Nal x;
        for (size_t p = 0; nextNal(d, n, p, &x); p = x.end) {
            if (x.type == 1 || x.type == 5) picture = true;
            if (x.type == 7 || x.type == 8) {
                const auto t = nalText(d, x);
                auto it = sets.find(key(t));
                if (it == sets.end() || it->second != t) {
                    if (x.type == 7) changed = true;
                    else sets[key(t)] = t;
                }
            }
        }
        if (changed) {  // libavc reads the new header after the component has drained
            op->u4_error_code = IVD_RES_CHANGED;
            op->u4_num_bytes_consumed = 0;
            return IV_FAIL;
        }
        if (!picture) return IV_SUCCESS;  // parameter sets are remembered and go in front of the first picture

        std::string before;
        if (!dev) {
            if (!suitable() || !open()) {
                useSoft = true;
                return IV_FAIL;
            }
            before = headers();
        }
        const bool first = !ready;
        if (!send(d, n, before, ip->u4_ts)) return first ? soft() : error(op, "stream");
        if (first && !setup()) return soft();
        op->u4_frame_decoded_flag = 1;
        // Let the chip get ahead by at most two pictures, then wait for one.
        const int64_t t0 = nowUs();
        if (!collect()) return error(op, "picture");
        while (waiting.empty() && dev->out.b.size() - dev->out.free_.size() > 2 && nowUs() - t0 < 200000) {
            usleep(500);
            if (!collect()) return error(op, "picture");
        }
        usWait += nowUs() - t0;
        return give(ip, op) ? IV_SUCCESS : error(op, "picture");
    }

  private:
    struct Picture {
        uint32_t index, id;
    };
    std::deque<Picture> waiting;
    Copiers copiers;
    uint32_t stride = 0, left = 0, top = 0, pictures = 0;
    int minBuffers = 0;
    int64_t usCopy = 0, usWait = 0;

    IV_API_CALL_STATUS_T soft() {
        ALOGW("j3mfc: the chip does not take this video, software codec");
        close();
        useSoft = true;
        return IV_FAIL;
    }
};

inline std::mutex gDecLock;
inline std::map<void*, std::shared_ptr<Decoder>> gDec;

inline std::shared_ptr<Decoder> decoderOf(void* h) {
    std::lock_guard<std::mutex> g(gDecLock);
    auto& d = gDec[h];
    if (!d) {
        d = std::make_shared<Decoder>();
        d->useSoft = !enabled("dec");
    }
    return d;
}

// In place of ih264d_api_function
inline IV_API_CALL_STATUS_T decApi(iv_obj_t* h, void* ipv, void* opv) {
    if (!h) return ih264d_api_function(h, ipv, opv);
    const int cmd = static_cast<int*>(ipv)[1];
    if (cmd == IVD_CMD_DELETE) {
        std::lock_guard<std::mutex> g(gDecLock);
        gDec.erase(h);
    } else if (cmd == IVD_CMD_VIDEO_CTL) {
        auto d = decoderOf(h);
        switch (static_cast<int*>(ipv)[2]) {
            case IVD_CMD_CTL_SETPARAMS: {
                auto* p = &static_cast<ih264d_ctl_set_config_ip_t*>(ipv)->s_ivd_ctl_set_config_ip_t;
                d->headerMode = p->e_vid_dec_mode == IVD_DECODE_HEADER;
                d->dstStride = p->u4_disp_wd;
                break;
            }
            case IVD_CMD_CTL_RESET:
                d->close();
                d->sets.clear();
                d->useSoft = !enabled("dec");
                break;
        }
    } else if (cmd == IVD_CMD_VIDEO_DECODE) {
        auto d = decoderOf(h);
        auto* ip = &static_cast<ih264d_video_decode_ip_t*>(ipv)->s_ivd_video_decode_ip_t;
        auto* op = &static_cast<ih264d_video_decode_op_t*>(opv)->s_ivd_video_decode_op_t;
        if (d->headerMode || d->useSoft || (!ip->pv_stream_buffer && !d->active())) {
            const auto r = ih264d_api_function(h, ipv, opv);
            if (d->headerMode && ip->pv_stream_buffer) {
                d->remember(static_cast<uint8_t*>(ip->pv_stream_buffer), std::min(ip->u4_num_Bytes, op->u4_num_bytes_consumed));
                if (op->u4_pic_wd && op->u4_pic_ht) {
                    d->w = op->u4_pic_wd;
                    d->h = op->u4_pic_ht;
                }
            }
            return r;
        }
        const auto r = d->decode(ip, op);
        if (!d->useSoft) return r;
        // The chip said no before its first picture. The parameter sets since the last reset went to us only: libavc needs them.
        std::string sets = d->headers();
        const size_t size = sets.size();
        sets.append(64, '\0');
        auto hip = *static_cast<ih264d_video_decode_ip_t*>(ipv);
        for (size_t at = 0; at < size;) {
            auto hop = *static_cast<ih264d_video_decode_op_t*>(opv);
            hip.s_ivd_video_decode_ip_t.pv_stream_buffer = &sets[at];
            hip.s_ivd_video_decode_ip_t.u4_num_Bytes = size - at;
            ih264d_api_function(h, &hip, &hop);
            const uint32_t n = hop.s_ivd_video_decode_op_t.u4_num_bytes_consumed;
            if (!n || n > size - at) break;
            at += n;
        }
        op->u4_error_code = 0;
    }
    return ih264d_api_function(h, ipv, opv);
}

}  // namespace j3mfc
