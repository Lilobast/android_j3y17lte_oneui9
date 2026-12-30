/* the autofocus of rawsource.cpp against the made-up lens of fakeraw.cpp */
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <memory>
#include "source.h"
extern double gLight, gSharpAt, gDetail;
extern int gLens, gLensMoves;
extern "C" int property_get(const char* k, char* v, const char* d) { return strlen(strcpy(v, d ? d : "")); }
extern "C" int8_t property_get_bool(const char*, int8_t d) { return d; }
extern "C" int __android_log_print(int p, const char*, const char* f, ...) { if (getenv("LOG") && strstr(f, "focus")) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); } return p; }
static double sec() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static std::unique_ptr<FrameSource> S; static Shot shot = {}; static int fails, state; static float gDistance;
/* runs until the AF state is one of a, b or c, or the time is over */
static double run(double limit, int a = -1, int b = -1, int c = -1) {
    const double t = sec(); Frame f;
    while (sec() - t < limit) {
        while (S->freeSlots() > 0) { shot.seq++; if (S->queue(shot)) break; shot.ctl.aa.afTrigger = AA_AF_TRIGGER_IDLE; }
        const int r = S->wait(&f, 100); if (r == -EAGAIN) continue; assert(!r);
        state = f.dm->aa.afState; gDistance = f.dm->lens.focusDistance; S->release(f.index);
        if (state == a || state == b || state == c) break;
    }
    return sec() - t;
}
static void check(const char* name, bool ok, double t = 0) { printf("%-58s state %d lens %3d (sharp %3.0f) %.2f s%s\n", name, state, gLens, gSharpAt, t, ok ? "" : "  <-- BAD"); fails += !ok; }
static bool sharp() { return fabs(gLens - gSharpAt) < 25; }
static void begin(int cam, bool full) {
    const SensorMode m = rawMode(cam, full); assert(!S->start({cam, m, m.crop.w, m.crop.h})); const auto mode = shot.ctl.aa.afMode;
    initControls(&shot.ctl, cam, m); if (mode) shot.ctl.aa.afMode = mode; shot.zoom = {0, 0, m.crop.w, m.crop.h}; shot.outW = 640; shot.outH = 480; }
int main() {
    S.reset(createRawSource()); gLight = 1; gDetail = 0.3; double t; int n;
    shot.ctl.aa.afMode = AA_AFMODE_CONTINUOUS_PICTURE; begin(0, false);
    for (double at : {470.0, 250.0, 700.0, 390.0}) { gSharpAt = at; run(0.4); t = run(6, AA_AFSTATE_PASSIVE_SCAN); t += run(4, AA_AFSTATE_PASSIVE_FOCUSED, AA_AFSTATE_PASSIVE_UNFOCUSED); run(0.1); check(at == 470 ? "continuous, start" : "continuous, new scene", state == AA_AFSTATE_PASSIVE_FOCUSED && sharp(), t); }
    n = gLensMoves; run(4); check("continuous, nothing changes: the lens rests", n == gLensMoves && state == AA_AFSTATE_PASSIVE_FOCUSED);
    shot.ctl.aa.afTrigger = AA_AF_TRIGGER_START; t = run(2, AA_AFSTATE_FOCUSED_LOCKED); check("picture: locked at once", state == AA_AFSTATE_FOCUSED_LOCKED && t < 0.5 /* up to six queued pictures */ && n == gLensMoves, t);
    gSharpAt = 600; run(3.5); check("locked: a new scene moves nothing", state == AA_AFSTATE_FOCUSED_LOCKED && n == gLensMoves); gSharpAt = 390; run(.2);
    shot.ctl.aa.afTrigger = AA_AF_TRIGGER_CANCEL; run(1, AA_AFSTATE_INACTIVE); t = run(1, AA_AFSTATE_PASSIVE_FOCUSED); check("unlocked: still sharp, no new search", state == AA_AFSTATE_PASSIVE_FOCUSED && n == gLensMoves, t);
    S->stop(); begin(0, true); t = run(1, AA_AFSTATE_PASSIVE_FOCUSED); run(1); check("other sensor mode: position kept", state == AA_AFSTATE_PASSIVE_FOCUSED && sharp(), t);
    S->stop(); begin(0, false); run(.3);
    shot.ctl.aa.afMode = AA_AFMODE_AUTO; run(2, AA_AFSTATE_INACTIVE) /* up to six queued pictures first */; run(.3); check("auto: waits for the app", state == AA_AFSTATE_INACTIVE);
    for (double at : {520.0, 300.0}) { gSharpAt = at; run(.2); shot.ctl.aa.afTrigger = AA_AF_TRIGGER_START; t = run(1, AA_AFSTATE_ACTIVE_SCAN); t += run(4, AA_AFSTATE_FOCUSED_LOCKED, AA_AFSTATE_NOT_FOCUSED_LOCKED); run(.1); check("auto: touch", state == AA_AFSTATE_FOCUSED_LOCKED && sharp(), t); }
    gDetail = 0; shot.ctl.aa.afRegions[0] = 330; shot.ctl.aa.afRegions[1] = 100; shot.ctl.aa.afRegions[2] = 480; shot.ctl.aa.afRegions[3] = 250;
    shot.ctl.aa.afTrigger = AA_AF_TRIGGER_START; run(1, AA_AFSTATE_ACTIVE_SCAN); t = run(4, AA_AFSTATE_FOCUSED_LOCKED, AA_AFSTATE_NOT_FOCUSED_LOCKED); check("auto: an empty wall is not sharp", state == AA_AFSTATE_NOT_FOCUSED_LOCKED, t);
    gDetail = .3; gSharpAt = 470; shot.ctl.aa.afMode = AA_AFMODE_OFF;
    for (float d : {0.0f, 10.0f, 5.0f, 2.5f}) { shot.ctl.lens.focusDistance = d; run(.6); const int want = 200 + (int)(d * 60); n = gLensMoves; run(.4); check("by hand: the lens follows the app and rests", gLens == want && n == gLensMoves && state == AA_AFSTATE_INACTIVE && fabs(gDistance - d) < .01); }
    shot.ctl.aa.afMode = AA_AFMODE_CONTINUOUS_PICTURE; memset(shot.ctl.aa.afRegions, 0, sizeof(shot.ctl.aa.afRegions)); t = run(6, AA_AFSTATE_PASSIVE_SCAN); t += run(4, AA_AFSTATE_PASSIVE_FOCUSED, AA_AFSTATE_PASSIVE_UNFOCUSED); run(.1); check("automatic again after by hand", state == AA_AFSTATE_PASSIVE_FOCUSED && sharp(), t);
    S->stop(); S.reset(createRawSource()); shot.ctl.aa.afMode = AA_AFMODE_OFF; begin(1, false); n = gLensMoves; run(1); check("front camera: no lens", n == gLensMoves); S->stop();
    puts(fails ? "FOCUS FAILED" : "FOCUS OK"); return fails; }
