/* the half size path of rawsource.cpp against its full path: same picture, every zoom window inside the frame (AddressSanitizer), time */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <memory>
#include <vector>
#include <algorithm>
#include <errno.h>
#include "image.h"
#include "source.h"
extern double gLight;
extern "C" int property_get(const char* k, char* v, const char* d) { return strlen(strcpy(v, d ? d : "")); }
extern "C" int8_t property_get_bool(const char*, int8_t d) { return d; }
extern "C" int __android_log_print(int p, const char*, const char*, ...) { return p; }
int main() {
    int fails = 0; gLight = 3;
    for (int cam = 0; cam < 2; cam++) {
        std::unique_ptr<FrameSource> s(createRawSource()); const SensorMode m = rawMode(cam, true); assert(!s->start({cam, m, m.crop.w, m.crop.h}));
        Shot shot = {}; initControls(&shot.ctl, cam, m); const int W = m.crop.w, H = m.crop.h; Frame f;
        auto get = [&](Rect z, int w, int h, bool fine) { shot.zoom = z; shot.outW = w; shot.outH = h; shot.fine = fine; shot.seq++; assert(!s->queue(shot)); int r; while ((r = s->wait(&f, 200)) == -EAGAIN); assert(!r && f.w == w && f.h == h); std::vector<uint8_t> o(w * h * 3 / 2);
            for (int j = 0; j < h; j++) memcpy(&o[j * w], f.y + j * f.stride, w); for (int j = 0; j < h / 2; j++) memcpy(&o[(h + j) * w], f.vu + j * f.stride, w); s->release(f.index); return o; };
        for (int i = 0; i < 60; i++) get({0, 0, W, H}, 640, 480, false); /* the exposure settles */
        struct { Rect z; int w, h; } c[] = {{{0, 0, W, H}, W / 2, H / 2}, {{0, 0, W, H * 3 / 4 & ~1}, W / 2, H * 3 / 8 & ~1}, {{0, 0, W, H}, 640, 480}, {{W / 10 & ~1, H / 10 & ~1, W * 4 / 5 & ~1, H * 4 / 5 & ~1}, 640, 480}, {{W / 4, H / 4, W / 2, H / 2}, 640, 480}, {{W - 700, H - 526, 700, 526}, 640, 480}, {{0, 0, W, H}, 176, 144}, {{0, 192, 2048, 1152}, 1280, 720}};
        for (auto& t : c) { if (t.z.x + t.z.w > W || t.z.y + t.z.h > H || t.w > W || t.h > H) continue;
            auto big = get(t.z, t.z.w & ~1, t.z.h & ~1, true), small = get(t.z, t.w, t.h, false); const int bw = t.z.w & ~1, bh = t.z.h & ~1; std::vector<uint8_t> ref(t.w * t.h * 3 / 2);
            /* reference: box mean of the full picture */
            double dy = 0, bias = 0, dc = 0; for (int j = 0; j < t.h; j++) for (int i = 0; i < t.w; i++) { int x0 = i * bw / t.w, x1 = std::max(x0 + 1, (i + 1) * bw / t.w), y0 = j * bh / t.h, y1 = std::max(y0 + 1, (j + 1) * bh / t.h), n = 0, v = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) v += big[y * bw + x], n++; const double d = small[j * t.w + i] - (double)v / n; dy += fabs(d); bias += d; }
            for (int j = 0; j < t.h / 2; j++) for (int i = 0; i < t.w; i++) dc += abs(small[(t.h + j) * t.w + i] - big[(bh + std::min(j * bh / t.h, bh / 2 - 1)) * bw + std::min((i / 2) * bw / t.w, bw / 2 - 1) * 2 + (i & 1)]);
            dy /= t.w * t.h; bias /= t.w * t.h; dc /= t.w * t.h / 2; const bool bad = dy > 4 || fabs(bias) > 1.5 || dc > 4; fails += bad;
            printf("cam %d zoom %d,%d %dx%d -> %dx%d: mean difference %.2f, bias %.2f, colour %.2f%s\n", cam, t.z.x, t.z.y, t.z.w, t.z.h, t.w, t.h, dy, bias, dc, bad ? "  <-- BAD" : ""); }
        s->stop(); }
    puts(fails ? "HALF FAILED" : "HALF OK"); return fails;
}
