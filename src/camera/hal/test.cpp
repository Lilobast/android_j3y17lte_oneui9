/*
 * Galaxy J3 2017: camera pipeline without the framework.
 *   j3cam-test [-t|-l|-f] <0 rear|1 front> [frames] [output.jpg]
 *   raw frames + software; -f: the large sensor mode; -l: Samsung's library instead; -t: test picture
 * Prints the 3A values of every tenth frame and writes the last picture as JPEG.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <memory>
#include <vector>

#include "characteristics.h"
#include "jpeg.h"

static int64_t now() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

int main(int argc, char** argv) {
    bool pattern = argc > 1 && !strcmp(argv[1], "-t");
    const bool lib = argc > 1 && !strcmp(argv[1], "-l"), full = argc > 1 && !strcmp(argv[1], "-f");
    if (pattern || lib || full) argc--, argv++;
    if (argc < 2) {
        fprintf(stderr, "usage: j3cam-test [-t|-l|-f] <0|1> [frames] [output.jpg]\n");
        return 2;
    }
    const int camera = atoi(argv[1]) ? 1 : 0, frames = argc > 2 ? atoi(argv[2]) : 60;
    const SensorMode mode = !lib     ? rawMode(camera, full)
                            : camera ? SensorMode{2576, 1932, {8, 6, 2560, 1920}, 30}
                                   : SensorMode{2072, 1552, {4, 2, 2064, 1548}, 30};
    std::unique_ptr<FrameSource> source(pattern ? createTestPattern() : lib ? createPipeline() : createRawSource());
    int ret = source->start({camera, mode, mode.crop.w, mode.crop.h});
    if (ret) {
        printf("start: %s\n", strerror(-ret));
        return 1;
    }
    Shot shot = {};
    initControls(&shot.ctl, camera, mode);
    shot.zoom = {0, 0, mode.crop.w, mode.crop.h};
    int got = 0, bad = 0;
    int64_t first = 0, last = now();
    while (got < frames) {
        while (source->freeSlots() > 0) {
            shot.seq++;
            /* small pictures, the last ones in full size */
            const bool small = (int)shot.seq < frames - 4;
            shot.outW = small ? 640 : mode.crop.w;
            shot.outH = small ? 480 : mode.crop.h;
            if ((ret = source->queue(shot))) {
                printf("queue %u: %s\n", shot.seq, strerror(-ret));
                break;
            }
        }
        Frame f;
        ret = source->wait(&f, 200);
        if (ret == -EAGAIN) {
            if (now() - last > 5000000000LL) {
                printf("no frame for 5 s (%d received)\n", got);
                break;
            }
            continue;
        }
        if (ret) {
            printf("wait: %s\n", strerror(-ret));
            break;
        }
        last = now();
        if (!first) first = last;
        got++;
        bad += !f.ok;
        uint64_t sum = 0;
        for (int y = 0; y < f.h; y += 16)
            for (int x = 0; x < f.w; x += 16) sum += f.y[y * f.stride + x];
        const int mean = sum / (((f.h + 15) / 16) * ((f.w + 15) / 16));
        if (got % 10 == 1 || got == frames)
            printf("frame %d (shot %u) %dx%d ok %d mean %d time %lld ms AE %d AWB %d AF %d exposure %llu us ISO %u\n", got,
                   f.seq, f.w, f.h, f.ok, mean, (long long)(f.timestamp / 1000000), f.dm ? f.dm->aa.aeState : -1,
                   f.dm ? f.dm->aa.awbState : -1, f.dm ? f.dm->aa.afState : -1,
                   f.dm ? (unsigned long long)f.dm->sensor.exposureTime / 1000 : 0, f.dm ? f.dm->sensor.sensitivity : 0);
        if (got == frames && argc > 3) {
            JpegInfo info = {.quality = 92, .thumbW = 160, .thumbH = 120, .thumbQuality = 80};
            std::vector<uint8_t> out(f.w * f.h * 3 / 2 + 65536);
            const int64_t t = now();
            const size_t n = encodeJpeg(f.y, f.vu, f.w, f.h, f.stride, info, out.data(), out.size());
            printf("JPEG %zu bytes in %lld ms\n", n, (long long)((now() - t) / 1000000));
            FILE* file = fopen(argv[3], "wb");
            if (!file || fwrite(out.data(), 1, n, file) != n) printf("%s: %s\n", argv[3], strerror(errno));
            if (file) fclose(file);
        }
        source->release(f.index);
    }
    if (got > 1) printf("%d frames, %d bad, %.1f per second\n", got, bad, (got - 1) * 1e9 / (last - first));
    source->stop();
    return got == frames && !bad ? 0 : 1;
}
