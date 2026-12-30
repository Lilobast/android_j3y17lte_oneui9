// mcdec FILE [N] [sum]: decode the video track of FILE through Android's own MediaCodec (c2.android.avc.decoder), count pictures and time.
// sum: one checksum per picture (visible part) to stdout, to compare the video chip with libavc (setprop debug.j3.mfc.dec 0)
#include <dlfcn.h>
#include <fcntl.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static void *L;
#define F(n) __typeof__(&n) p_##n = (__typeof__(&n))dlsym(L, #n); if (!p_##n) { printf("no %s\n", #n); return 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(int c, char **v)
{
	if (c < 2) { puts("mcdec FILE [N] [sum]"); return 1; }
	int max = c > 2 ? atoi(v[2]) : 0, sum = c > 3, seek = c > 4 ? atoi(v[4]) : 0, since = 0; int64_t jump = 0; // 4th: jump after every N pictures
	 L = dlopen("libmediandk.so", RTLD_NOW); if (!L) { puts(dlerror()); return 1; }
	F(AMediaExtractor_new) F(AMediaExtractor_setDataSourceFd) F(AMediaExtractor_getTrackCount) F(AMediaExtractor_getTrackFormat) F(AMediaExtractor_selectTrack)
	F(AMediaExtractor_readSampleData) F(AMediaExtractor_getSampleTime) F(AMediaExtractor_advance) F(AMediaFormat_getString) F(AMediaFormat_getInt32) F(AMediaFormat_toString)
	F(AMediaCodec_createCodecByName) F(AMediaCodec_configure) F(AMediaCodec_start) F(AMediaCodec_dequeueInputBuffer) F(AMediaCodec_getInputBuffer) F(AMediaCodec_queueInputBuffer)
	F(AMediaCodec_dequeueOutputBuffer) F(AMediaCodec_getOutputBuffer) F(AMediaCodec_releaseOutputBuffer) F(AMediaCodec_getOutputFormat) F(AMediaCodec_flush) F(AMediaExtractor_seekTo) F(AMediaCodec_stop) F(AMediaCodec_delete)
	void (*pool)(void) = (void (*)(void))dlsym(dlopen("libbinder_ndk.so", RTLD_NOW), "ABinderProcess_startThreadPool"); if (pool) pool();
	int fd = open(v[1], O_RDONLY); struct stat st; if (fd < 0 || fstat(fd, &st)) { perror(v[1]); return 1; }
	AMediaExtractor *x = p_AMediaExtractor_new(); if (p_AMediaExtractor_setDataSourceFd(x, fd, 0, st.st_size)) { puts("extractor failed"); return 1; }
	AMediaFormat *f = 0; const char *m = 0; int i, n = p_AMediaExtractor_getTrackCount(x);
	for (i = 0; i < n; i++) { f = p_AMediaExtractor_getTrackFormat(x, i); if (p_AMediaFormat_getString(f, "mime", &m) && !strcmp(m, "video/avc")) break; }
	if (i == n) { puts("no H.264 track"); return 1; } p_AMediaExtractor_selectTrack(x, i); fprintf(stderr, "%.300s\n", p_AMediaFormat_toString(f));
	AMediaCodec *d = p_AMediaCodec_createCodecByName("c2.android.avc.decoder"); if (!d || p_AMediaCodec_configure(d, f, 0, 0, 0) || p_AMediaCodec_start(d)) { puts("codec failed"); return 1; }
	int in = 0, out = 0, ie = 0, W = 0, H = 0, S = 0, SH = 0; double t0 = now(), last = t0;
	alarm(50);
	while (now() - last < 4) {
		if (!ie) { ssize_t b = p_AMediaCodec_dequeueInputBuffer(d, 0); if (b >= 0) {
			size_t cap; uint8_t *p = p_AMediaCodec_getInputBuffer(d, b, &cap); ssize_t s = max && in >= max ? -1 : p_AMediaExtractor_readSampleData(x, p, cap);
			if (s < 0) { p_AMediaCodec_queueInputBuffer(d, b, 0, 0, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM); ie = 1; }
			else { p_AMediaCodec_queueInputBuffer(d, b, 0, s, p_AMediaExtractor_getSampleTime(x), 0); p_AMediaExtractor_advance(x); in++; } } }
		AMediaCodecBufferInfo bi; ssize_t o = p_AMediaCodec_dequeueOutputBuffer(d, &bi, 4000);
		if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) { AMediaFormat *g = p_AMediaCodec_getOutputFormat(d); p_AMediaFormat_getInt32(g, "width", &W); p_AMediaFormat_getInt32(g, "height", &H); p_AMediaFormat_getInt32(g, "stride", &S); p_AMediaFormat_getInt32(g, "slice-height", &SH); fprintf(stderr, "out %.300s\n", p_AMediaFormat_toString(g)); }
		else if (o >= 0) {
			last = now(); size_t cap; uint8_t *p = p_AMediaCodec_getOutputBuffer(d, o, &cap);
			if (bi.size) { out++; if (sum && p) { uint64_t h = 1469598103934665603ull; int cw, ch, y, k; int32_t col = 0; AMediaFormat *g = p_AMediaCodec_getOutputFormat(d); p_AMediaFormat_getInt32(g, "color-format", &col); int l = 0, t = 0, r = W - 1, bt = H - 1;
				__typeof__(&AMediaFormat_getRect) gr = (__typeof__(&AMediaFormat_getRect))dlsym(L, "AMediaFormat_getRect"); if (gr) gr(g, "crop", &l, &t, &r, &bt); cw = r - l + 1; ch = bt - t + 1; p += bi.offset;
				for (y = t; y < t + ch; y++) for (k = l; k < l + cw; k++) h = (h ^ p[y * S + k]) * 1099511628211ull;
				uint8_t *q = p + S * SH; if (col == 21) for (y = 0; y < ch / 2; y++) for (k = 0; k < cw; k++) h = (h ^ q[y * S + k]) * 1099511628211ull;
				else for (int u = 0; u < 2; u++) for (y = 0; y < ch / 2; y++) for (k = 0; k < cw / 2; k++) h = (h ^ q[u * (S / 2) * (SH / 2) + y * (S / 2) + k]) * 1099511628211ull;
				printf("%lld %016llx\n", (long long)bi.presentationTimeUs, (unsigned long long)h); } }
			p_AMediaCodec_releaseOutputBuffer(d, o, false);
			if (seek && ++since == seek && jump < 9) { static const int to[9] = {3, 1, 2, 0, 4, 2, 3, 0, 1}; p_AMediaCodec_flush(d); p_AMediaExtractor_seekTo(x, to[jump++] * 1000000ll, AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC); since = 0; ie = 0; continue; }
			if (bi.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) break;
		} else if (o < -3) { printf("decoder error %zd\n", o); break; }
	}
	fprintf(stderr, "RESULT %d in, %d out, %dx%d, %.1f per second%s\n", in, out, W, H, out / (last - t0), sum ? " (with checksums)" : ""); p_AMediaCodec_stop(d); p_AMediaCodec_delete(d); return out ? 0 : 1;
}
