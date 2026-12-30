/* Galaxy J3 2017 camera HAL: JPEG with EXIF (libjpeg-turbo, raw 4:2:0 input) */
#include "jpeg.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <cmath>
#include <string>
#include <vector>

#include "image.h"
extern "C" {
#include <jpeglib.h>
}

namespace {

struct ErrorManager {
    jpeg_error_mgr base;
    jmp_buf jump;
};

void onError(j_common_ptr c) {
    longjmp(reinterpret_cast<ErrorManager*>(c->err)->jump, 1);
}
void onMessage(j_common_ptr) {}

struct Destination {
    jpeg_destination_mgr base;
    bool full;
    uint8_t dummy[4096];
};
void destInit(j_compress_ptr) {}
boolean destEmpty(j_compress_ptr c) {
    /* the picture does not fit: finish into a dummy buffer and report it */
    auto* d = reinterpret_cast<Destination*>(c->dest);
    d->full = true;
    d->base.next_output_byte = d->dummy;
    d->base.free_in_buffer = sizeof(d->dummy);
    return TRUE;
}
void destTerm(j_compress_ptr) {}

size_t encode(const uint8_t* y, const uint8_t* vu, int w, int h, int stride, int quality, const uint8_t* app1,
              size_t app1Size, uint8_t* out, size_t capacity) {
    jpeg_compress_struct c;
    ErrorManager err;
    static thread_local Destination dest;
    const int cw = (w + 1) / 2, cstride = (cw + 15) & ~15, ystride = (w + 15) & ~15;
    /* rows that libjpeg reads up to a multiple of 16 */
    std::vector<uint8_t> chroma(cstride * 8 * 2), luma(ystride * 16);
    c.err = jpeg_std_error(&err.base);
    err.base.error_exit = onError;
    err.base.output_message = onMessage;
    if (setjmp(err.jump)) {
        jpeg_destroy_compress(&c);
        return 0;
    }
    jpeg_create_compress(&c);
    dest = {};
    dest.base.init_destination = destInit;
    dest.base.empty_output_buffer = destEmpty;
    dest.base.term_destination = destTerm;
    dest.base.next_output_byte = out;
    dest.base.free_in_buffer = capacity;
    c.dest = &dest.base;
    c.image_width = w;
    c.image_height = h;
    c.input_components = 3;
    c.in_color_space = JCS_YCbCr;
    jpeg_set_defaults(&c);
    jpeg_set_quality(&c, quality < 1 ? 1 : quality > 100 ? 100 : quality, TRUE);
    c.raw_data_in = TRUE;
    c.dct_method = JDCT_IFAST;
    c.write_JFIF_header = app1Size ? FALSE : TRUE;
    c.comp_info[0].h_samp_factor = c.comp_info[0].v_samp_factor = 2;
    for (int i = 1; i < 3; i++) c.comp_info[i].h_samp_factor = c.comp_info[i].v_samp_factor = 1;
    jpeg_start_compress(&c, TRUE);
    if (app1Size) jpeg_write_marker(&c, JPEG_APP0 + 1, app1, app1Size);

    JSAMPROW rows[16], cb[8], cr[8];
    JSAMPARRAY data[3] = {rows, cb, cr};
    for (int i = 0; i < 8; i++) {
        cb[i] = chroma.data() + i * cstride;
        cr[i] = chroma.data() + (8 + i) * cstride;
    }
    for (int row = 0; row < h; row += 16) {
        for (int i = 0; i < 16; i++) {
            const uint8_t* s = y + (row + i < h ? row + i : h - 1) * stride;
            uint8_t* d = luma.data() + i * ystride;
            memcpy(d, s, w);
            memset(d + w, s[w - 1], ystride - w);
            rows[i] = d;
        }
        for (int i = 0; i < 8; i++) {
            int r = row / 2 + i;
            if (r > (h - 1) / 2) r = (h - 1) / 2;
            splitVu(vu + r * stride, cr[i], cb[i], cw);
            memset(cb[i] + cw, cb[i][cw - 1], cstride - cw);
            memset(cr[i] + cw, cr[i][cw - 1], cstride - cw);
        }
        jpeg_write_raw_data(&c, data, 16);
    }
    jpeg_finish_compress(&c);
    size_t size = dest.full ? 0 : dest.base.next_output_byte - out;
    jpeg_destroy_compress(&c);
    return size;
}

/* EXIF: TIFF, little endian */
class Exif {
  public:
    using Rational = std::pair<uint32_t, uint32_t>;

    struct Ifd {
        struct Entry {
            uint16_t tag, type;
            uint32_t count;
            std::string data;
        };
        std::vector<Entry> entries;

        void u16(uint16_t tag, uint16_t v) { entries.push_back({tag, 3, 1, std::string((char*)&v, 2)}); }
        void u32(uint16_t tag, uint32_t v) { entries.push_back({tag, 4, 1, std::string((char*)&v, 4)}); }
        void text(uint16_t tag, const std::string& s) {
            entries.push_back({tag, 2, (uint32_t)s.size() + 1, s + std::string(1, '\0')});
        }
        void bytes(uint16_t tag, uint16_t type, const std::string& s) {
            entries.push_back({tag, type, (uint32_t)s.size(), s});
        }
        void rational(uint16_t tag, std::vector<Rational> v) {
            entries.push_back({tag, 5, (uint32_t)v.size(), std::string((char*)v.data(), v.size() * 8)});
        }
        size_t size() const {
            size_t n = 2 + entries.size() * 12 + 4;
            for (auto& e : entries)
                if (e.data.size() > 4) n += (e.data.size() + 1) & ~1;
            return n;
        }
        /* entries must be in the order of their tags */
        void write(std::string* out, uint32_t base, uint32_t next) const {
            uint32_t extra = base + 2 + entries.size() * 12 + 4;
            uint16_t n = entries.size();
            out->append((char*)&n, 2);
            std::string tail;
            for (auto& e : entries) {
                out->append((char*)&e.tag, 2);
                out->append((char*)&e.type, 2);
                out->append((char*)&e.count, 4);
                std::string d = e.data;
                if (d.size() > 4) {
                    uint32_t offset = extra + tail.size();
                    if (d.size() & 1) d += '\0';
                    tail += d;
                    out->append((char*)&offset, 4);
                } else {
                    d.resize(4);
                    out->append(d);
                }
            }
            out->append((char*)&next, 4);
            out->append(tail);
        }
    };

    static std::vector<Rational> degrees(double v) {
        v = std::fabs(v);
        uint32_t d = v, m = (v - d) * 60;
        double s = ((v - d) * 60 - m) * 60;
        return {{d, 1}, {m, 1}, {(uint32_t)(s * 10000), 10000}};
    }

    static std::string build(const JpegInfo& i, int w, int h, const std::vector<uint8_t>& thumb) {
        char date[20] = "";
        time_t t = time(nullptr);
        tm local;
        if (localtime_r(&t, &local)) strftime(date, sizeof(date), "%Y:%m:%d %H:%M:%S", &local);
        Ifd ifd0, exif, gps, ifd1;
        const int o = i.orientation;
        ifd0.text(0x10f, "samsung");
        ifd0.text(0x110, "SM-J330FN");
        ifd0.u16(0x112, o == 90 ? 6 : o == 180 ? 3 : o == 270 ? 8 : 1);
        ifd0.rational(0x11a, {{72, 1}});
        ifd0.rational(0x11b, {{72, 1}});
        ifd0.u16(0x128, 2);
        ifd0.text(0x132, date);
        ifd0.u16(0x213, 1);
        ifd0.u32(0x8769, 0);
        if (i.gps) ifd0.u32(0x8825, 0);
        if (i.exposureNs > 0) exif.rational(0x829a, {{(uint32_t)(i.exposureNs / 1000), 1000000}});
        if (i.aperture > 0) exif.rational(0x829d, {{(uint32_t)std::lround(i.aperture * 100), 100}});
        if (i.iso > 0) exif.u16(0x8827, i.iso);
        exif.bytes(0x9000, 7, "0220");
        exif.text(0x9003, date);
        exif.text(0x9004, date);
        exif.bytes(0x9101, 7, std::string("\1\2\3\0", 4));
        exif.u16(0x9209, i.flash ? 1 : 0);
        if (i.focalLength > 0) exif.rational(0x920a, {{(uint32_t)std::lround(i.focalLength * 100), 100}});
        exif.bytes(0xa000, 7, "0100");
        exif.u16(0xa001, 1);
        exif.u32(0xa002, w);
        exif.u32(0xa003, h);
        if (i.gps) {
            tm utc;
            time_t gt = i.gpsTime;
            gmtime_r(&gt, &utc);
            char day[12];
            strftime(day, sizeof(day), "%Y:%m:%d", &utc);
            gps.bytes(0, 1, std::string("\2\2\0\0", 4));
            gps.text(1, i.latitude < 0 ? "S" : "N");
            gps.rational(2, degrees(i.latitude));
            gps.text(3, i.longitude < 0 ? "W" : "E");
            gps.rational(4, degrees(i.longitude));
            gps.bytes(5, 1, std::string(1, i.altitude < 0 ? '\1' : '\0'));
            gps.rational(6, {{(uint32_t)(std::fabs(i.altitude) * 100), 100}});
            gps.rational(7, {{(uint32_t)utc.tm_hour, 1}, {(uint32_t)utc.tm_min, 1}, {(uint32_t)utc.tm_sec, 1}});
            if (i.gpsMethod[0]) gps.bytes(0x1b, 7, std::string("ASCII\0\0\0", 8) + i.gpsMethod);
            gps.text(0x1d, day);
        }
        if (!thumb.empty()) {
            ifd1.u16(0x103, 6);
            ifd1.rational(0x11a, {{72, 1}});
            ifd1.rational(0x11b, {{72, 1}});
            ifd1.u16(0x128, 2);
            ifd1.u32(0x201, 0);
            ifd1.u32(0x202, thumb.size());
        }
        const uint32_t exifAt = 8 + ifd0.size(), gpsAt = exifAt + exif.size();
        const uint32_t ifd1At = gpsAt + (i.gps ? gps.size() : 0), thumbAt = ifd1At + ifd1.size();
        auto set = [](Ifd& d, uint16_t tag, uint32_t v) {
            for (auto& e : d.entries)
                if (e.tag == tag) e.data.assign((char*)&v, 4);
        };
        set(ifd0, 0x8769, exifAt);
        set(ifd0, 0x8825, gpsAt);
        set(ifd1, 0x201, thumbAt);
        std::string out("Exif\0\0II\x2a\0\x08\0\0\0", 14);
        ifd0.write(&out, 8, thumb.empty() ? 0 : ifd1At);
        exif.write(&out, exifAt, 0);
        if (i.gps) gps.write(&out, gpsAt, 0);
        if (!thumb.empty()) {
            ifd1.write(&out, ifd1At, 0);
            out.append((const char*)thumb.data(), thumb.size());
        }
        return out;
    }
};

}  // namespace

size_t encodeJpeg(const uint8_t* y, const uint8_t* vu, int w, int h, int stride, const JpegInfo& info, uint8_t* out,
                  size_t capacity) {
    std::vector<uint8_t> thumb;
    if (info.thumbW > 0 && info.thumbH > 0) {
        const int tw = info.thumbW & ~1, th = info.thumbH & ~1;
        std::vector<uint8_t> small(tw * th * 3 / 2);
        Image src = {const_cast<uint8_t*>(y), const_cast<uint8_t*>(vu), w, h, stride};
        Image dst = {small.data(), small.data() + tw * th, tw, th, tw};
        scaleNv21(centerCrop(src, tw, th), dst);
        thumb.resize(48 * 1024);
        thumb.resize(encode(dst.y, dst.vu, tw, th, tw, info.thumbQuality, nullptr, 0, thumb.data(), thumb.size()));
    }
    std::string app1 = Exif::build(info, w, h, thumb);
    if (app1.size() > 65533) app1 = Exif::build(info, w, h, {});
    return encode(y, vu, w, h, stride, info.quality, (const uint8_t*)app1.data(), app1.size(), out, capacity);
}
