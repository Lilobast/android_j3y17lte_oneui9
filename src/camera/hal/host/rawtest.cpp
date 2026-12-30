/* rawsource.cpp against fakeraw.cpp: exposure and colours settle at every brightness, no hunting; speed; a picture to look at */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <memory>
#include <vector>
#include "jpeg.h"
#include "source.h"
extern double gLight;
extern "C" int property_get(const char* k, char* v, const char* d) { return strlen(strcpy(v, d ? d : "")); }
extern "C" int8_t property_get_bool(const char*, int8_t d) { return d; }
extern "C" int __android_log_print(int p, const char*, const char*, ...) { return p; }
static double sec() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(int argc, char** argv) { const int only = argc > 1 ? atoi(argv[1]) : -1;
    int fails = 0;
    for (int cam = 0; cam < 2; cam++) for (int full = 0; full < 2; full++) { if (only >= 0 && only != cam * 2 + full) continue;
        std::unique_ptr<FrameSource> s(createRawSource()); const SensorMode m = rawMode(cam, full);
        assert(!s->start({cam, m, m.crop.w, m.crop.h}));
        Shot shot = {}; initControls(&shot.ctl, cam, m); shot.zoom = {0, 0, m.crop.w, m.crop.h}; shot.outW = m.crop.w; shot.outH = m.crop.h;
        for (double light : {1.0, 0.02, 0.3, 40.0, 3.0}) {
            gLight = light; int settled = -1, changes = 0; uint64_t lastUs = 0; double y = 0; Frame f; int grey[3] = {};
            const double t = sec(); int n = 0;
            for (; n < 70;) { while (s->freeSlots() > 0) { shot.seq++; if (s->queue(shot)) break; }
                int r = s->wait(&f, 100); if (r == -EAGAIN) continue; assert(!r && f.w == m.crop.w && f.h == m.crop.h);
                if (settled < 0 && f.dm->aa.aeState == AE_STATE_CONVERGED && n > 4) settled = n;
                const uint64_t e = f.dm->sensor.exposureTime * f.dm->sensor.sensitivity; if (n > 45 && e != lastUs) changes++; lastUs = e;
                y = 0; for (int j = 0; j < f.h; j += 8) for (int i = 0; i < f.w; i += 8) y += f.y[j * f.stride + i]; y /= ((f.h + 7) / 8) * ((f.w + 7) / 8);
                grey[0] = f.y[(f.h / 4) * f.stride + f.w / 8]; const uint8_t* c = f.vu + (f.h / 8 * f.stride) + (f.w / 8 & ~1); grey[1] = c[0]; grey[2] = c[1];
                if (light == 3.0 && n == 69) { char name[40]; snprintf(name, sizeof name, "raw-%d%d.jpg", cam, full); JpegInfo i = {}; i.quality = 90; std::vector<uint8_t> o(f.w * f.h * 2); size_t k = encodeJpeg(f.y, f.vu, f.w, f.h, f.stride, i, o.data(), o.size()); FILE* p = fopen(name, "wb"); fwrite(o.data(), 1, k, p); fclose(p); }
                s->release(f.index); n++; }
            const bool bad = settled < 0 || settled > 40 || changes || abs(grey[1] - 128) > 14 || abs(grey[2] - 128) > 14 || y < 50 || y > 170; fails += bad;
            printf("cam %d full %d light %5.2f: settled after %2d, mean %3.0f, grey patch %d/%d/%d, late changes %d, %.0f fps%s\n", cam, full, light, settled, y, grey[0], grey[1], grey[2], changes, n / (sec() - t), bad ? "  <-- BAD" : ""); }
        s->stop();
    }
    puts(fails ? "RAW FAILED" : "RAW OK"); return fails;
}
