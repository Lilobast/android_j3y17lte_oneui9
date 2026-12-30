// J3 MFC encoder test (s5p-mfc, V4L2 mem2mem): moving test picture -> H.264 file. Every step is printed before it is done.
//   mfce head W H OUT            SPS/PPS only (no hardware DMA of pictures)
//   mfce enc W H N OUT [BITRATE] encode N pictures
//   RAW=1 mfce ...             without the way round for older kernels (header buffer goes back at once, all pictures queued before STREAMON)
//   MID=1 mfce ...             bitrate / 4 at picture 40, key frame asked at picture 70; prints where key frames came and the size before/after
//   mfce speed W H N [BITRATE]   the same without drawing or writing: pictures per second of the hardware
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define NSRC 6
#define NDST 4
struct plane { uint8_t *p; size_t len; };
static struct plane src[16][2], dst[16][2];
static int xi(int fd, unsigned long r, void *a) { int e; do e = ioctl(fd, r, a); while (e < 0 && errno == EINTR); return e; }
static void say(const char *s) { printf("> %s\n", s); fflush(stdout); int k = open("/dev/kmsg", O_WRONLY); if (k >= 0) { dprintf(k, "mfce: %s\n", s); close(k); } }
static void die(const char *s) { printf("FAIL %s: %s\n", s, strerror(errno)); exit(1); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void ctl(int fd, uint32_t id, int v, const char *n) { struct v4l2_control c = { .id = id, .value = v }; if (xi(fd, VIDIOC_S_CTRL, &c)) printf("control %s=%d refused: %s\n", n, v, strerror(errno)); }
static void map(int fd, int type, int idx, int planes, struct plane *o)
{
	struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { 0 };
	b.type = type; b.memory = V4L2_MEMORY_MMAP; b.index = idx; b.m.planes = pl; b.length = planes;
	if (xi(fd, VIDIOC_QUERYBUF, &b)) die("QUERYBUF");
	for (int i = 0; i < planes; i++) { o[i].len = pl[i].length; o[i].p = mmap(NULL, pl[i].length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, pl[i].m.mem_offset); if (o[i].p == MAP_FAILED) die("mmap"); }
}
static void q(int fd, int type, int idx, int planes, size_t a, size_t c, int n)
{
	struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { 0 };
	b.type = type; b.memory = V4L2_MEMORY_MMAP; b.index = idx; b.m.planes = pl; b.length = planes; pl[0].bytesused = a; pl[1].bytesused = c;
	b.timestamp.tv_sec = n / 30; b.timestamp.tv_usec = n % 30 * 33333;
	if (xi(fd, VIDIOC_QBUF, &b)) die(planes == 2 ? "QBUF picture" : "QBUF stream");
}
// brightness ramp that moves, colour squares, a bright block that jumps with the picture number
static void draw(struct plane *s, int W, int H, int S, int n)
{
	for (int y = 0; y < H; y++) { uint8_t *p = s[0].p + y * S; for (int x = 0; x < W; x++) p[x] = 40 + ((x + y + n * 4) & 127); }
	int bx = n * 16 % (W - 64), by = H / 2; for (int y = by; y < by + 64 && y < H; y++) memset(s[0].p + y * S + bx, 235, 64);
	for (int y = 0; y < H / 2; y++) { uint8_t *p = s[1].p + y * S; for (int x = 0; x < W / 2; x++) { p[2 * x] = 64 + (x / 32 % 4) * 40; p[2 * x + 1] = 64 + (y / 32 % 4) * 40; } }
}
int main(int argc, char **argv)
{
	const int OT = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, CT = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	setvbuf(stdout, NULL, _IOLBF, 0);
	int head = argc > 4 && !strcmp(argv[1], "head"), enc = argc > 5 && !strcmp(argv[1], "enc"), speed = argc > 4 && !strcmp(argv[1], "speed");
	if (!head && !enc && !speed) { puts("mfce head W H OUT | enc W H N OUT [BITRATE] | speed W H N [BITRATE]"); return 1; }
	int W = atoi(argv[2]), H = atoi(argv[3]), N = head ? 0 : atoi(argv[4]), rate = enc ? (argc > 6 ? atoi(argv[6]) : 0) : speed && argc > 5 ? atoi(argv[5]) : 0, i, t;
	if (!rate) rate = W * H * 8; const char *out = head ? argv[4] : enc ? argv[5] : "/dev/null";
	alarm(30); int raw = !!getenv("RAW"), mid = !!getenv("MID"); size_t sa = 0, sb = 0; int na = 0, nb = 0;
	int o = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (o < 0) die("output file");
	say("open /dev/video1"); int fd = open("/dev/video1", O_RDWR | O_NONBLOCK); if (fd < 0) die("open");
	struct v4l2_capability cap = { 0 }; if (xi(fd, VIDIOC_QUERYCAP, &cap)) die("QUERYCAP"); printf("%s / %s\n", cap.driver, cap.card);
	if (strcmp((char *)cap.driver, "s5p-mfc")) { puts("FAIL not the MFC"); return 1; }
	struct v4l2_format f = { 0 }; f.type = CT; f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264; f.fmt.pix_mp.num_planes = 1; f.fmt.pix_mp.width = W; f.fmt.pix_mp.height = H;
	f.fmt.pix_mp.plane_fmt[0].sizeimage = 1 << 20; say("open instance"); if (xi(fd, VIDIOC_S_FMT, &f)) die("S_FMT stream");
	memset(&f, 0, sizeof f); f.type = OT; f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12M; f.fmt.pix_mp.num_planes = 2; f.fmt.pix_mp.width = W; f.fmt.pix_mp.height = H;
	if (xi(fd, VIDIOC_S_FMT, &f)) die("S_FMT picture");
	int S = f.fmt.pix_mp.plane_fmt[0].bytesperline; size_t ys = f.fmt.pix_mp.plane_fmt[0].sizeimage, cs = f.fmt.pix_mp.plane_fmt[1].sizeimage;
	printf("picture %dx%d stride %d planes %zu+%zu, %d bit/s\n", W, H, S, ys, cs, rate);
	struct v4l2_streamparm sp = { .type = OT }; sp.parm.output.timeperframe.numerator = 1; sp.parm.output.timeperframe.denominator = 30; if (xi(fd, VIDIOC_S_PARM, &sp)) die("S_PARM");
	ctl(fd, V4L2_CID_MPEG_VIDEO_GOP_SIZE, 30, "gop"); ctl(fd, V4L2_CID_MPEG_VIDEO_B_FRAMES, 0, "b"); ctl(fd, V4L2_CID_MPEG_VIDEO_FRAME_RC_ENABLE, 1, "rc");
	ctl(fd, V4L2_CID_MPEG_VIDEO_MB_RC_ENABLE, 1, "mbrc"); ctl(fd, V4L2_CID_MPEG_VIDEO_BITRATE, rate, "bitrate"); ctl(fd, V4L2_CID_MPEG_MFC51_VIDEO_RC_REACTION_COEFF, 200, "reaction");
	ctl(fd, V4L2_CID_MPEG_VIDEO_HEADER_MODE, V4L2_MPEG_VIDEO_HEADER_MODE_SEPARATE, "header"); ctl(fd, V4L2_CID_MPEG_VIDEO_H264_PROFILE, V4L2_MPEG_VIDEO_H264_PROFILE_HIGH, "profile");
	ctl(fd, V4L2_CID_MPEG_VIDEO_H264_LEVEL, V4L2_MPEG_VIDEO_H264_LEVEL_3_1, "level"); ctl(fd, V4L2_CID_MPEG_VIDEO_H264_ENTROPY_MODE, V4L2_MPEG_VIDEO_H264_ENTROPY_MODE_CABAC, "cabac");
	ctl(fd, V4L2_CID_MPEG_VIDEO_H264_8X8_TRANSFORM, 1, "8x8"); ctl(fd, V4L2_CID_MPEG_VIDEO_H264_I_FRAME_QP, 28, "qp"); ctl(fd, V4L2_CID_MPEG_VIDEO_H264_MIN_QP, 12, "minqp"); ctl(fd, V4L2_CID_MPEG_VIDEO_H264_MAX_QP, 45, "maxqp");
	// pictures first: the driver sizes its reference memory with their number
	say("buffers"); struct v4l2_requestbuffers rb = { .count = NSRC, .type = OT, .memory = V4L2_MEMORY_MMAP }; if (xi(fd, VIDIOC_REQBUFS, &rb)) die("REQBUFS picture");
	int ns = rb.count > 16 ? 16 : rb.count; for (i = 0; i < ns; i++) map(fd, OT, i, 2, src[i]);
	rb = (struct v4l2_requestbuffers){ .count = NDST, .type = CT, .memory = V4L2_MEMORY_MMAP }; if (xi(fd, VIDIOC_REQBUFS, &rb)) die("REQBUFS stream");
	int nd = rb.count > 16 ? 16 : rb.count; for (i = 0; i < nd; i++) { map(fd, CT, i, 1, dst[i]); q(fd, CT, i, 1, 0, 0, 0); }
	if (!head) for (i = 0; i < ns; i++) draw(src[i], W, H, S, i);
	say("make header"); t = CT; if (xi(fd, VIDIOC_STREAMON, &t)) die("STREAMON stream");
	int in = 0, got = 0, key = 0, bad = 0, eos = 0, free_[16], nf = 0, started = 0, hdr = 0, held = -1; size_t bytes = 0, big = 0; double t0 = now(), last = t0;
	for (i = 0; i < ns; i++) free_[nf++] = i;
	while (now() - last < 3 && got < N + 1) {
		struct pollfd pf = { .fd = fd, .events = POLLIN | POLLOUT };
		if (hdr && !head) {
			while (nf && in < N) { i = free_[--nf]; if (mid && in == 40) ctl(fd, V4L2_CID_MPEG_VIDEO_BITRATE, rate / 4, "bitrate"); if (mid && in == 70) ctl(fd, V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME, 0, "key"); if (enc) draw(src[i], W, H, S, in); q(fd, OT, i, 2, ys, cs, in++); }
			if (!started) { say("encode"); t = OT; if (xi(fd, VIDIOC_STREAMON, &t)) die("STREAMON picture"); started = 1; if (held >= 0) { usleep(20000); q(fd, CT, held, 1, 0, 0, 0); held = -1; } t0 = now(); }
			if (in == N && !eos) { struct v4l2_encoder_cmd ec = { .cmd = V4L2_ENC_CMD_STOP }; if (xi(fd, VIDIOC_ENCODER_CMD, &ec)) die("STOP"); eos = 1; }
		}
		poll(&pf, 1, 20); if (pf.revents & POLLERR) usleep(2000);
		for (;;) { struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { .type = OT, .memory = V4L2_MEMORY_MMAP, .length = 2 }; b.m.planes = pl; if (!started || xi(fd, VIDIOC_DQBUF, &b)) break; free_[nf++] = b.index; }
		for (;;) {
			struct v4l2_plane pl = { 0 }; struct v4l2_buffer b = { .type = CT, .memory = V4L2_MEMORY_MMAP, .length = 1 }; b.m.planes = &pl;
			if (xi(fd, VIDIOC_DQBUF, &b)) { if (errno == EIO) { puts("FAIL driver gave up (EIO)"); return 1; } break; }
			last = now(); if (b.flags & V4L2_BUF_FLAG_ERROR) bad++; if (b.flags & V4L2_BUF_FLAG_KEYFRAME) key++;
			if (pl.bytesused > dst[b.index][0].len) { puts("FAIL size"); return 1; }
			if (pl.bytesused) { if (!speed && write(o, dst[b.index][0].p, pl.bytesused) < 0) die("write"); bytes += pl.bytesused; if (pl.bytesused > big) big = pl.bytesused; }
			// the header's buffer goes back only after STREAMON: older kernels forget queued pictures while the buffers are set up
			if (!hdr) { hdr = 1; held = b.index; got = 1; printf("header %u bytes:", pl.bytesused); for (i = 0; i < (int)pl.bytesused && i < 48; i++) printf(" %02x", dst[b.index][0].p[i]); puts(""); if (raw) { q(fd, CT, held, 1, 0, 0, 0); held = -1; } continue; }
			if (mid && pl.bytesused) { int k = got - 1; if (b.flags & V4L2_BUF_FLAG_KEYFRAME) printf("key frame at %d\n", k); if (k > 8 && k < 38) { sa += pl.bytesused; na++; } if (k > 90) { sb += pl.bytesused; nb++; } }
			if (pl.bytesused) got++; else if (eos) { got = got > N ? got : got; q(fd, CT, b.index, 1, 0, 0, 0); goto end; }
			q(fd, CT, b.index, 1, 0, 0, 0);
		}
		if (head && hdr) break;
	}
end:;
	double dt = last - t0; got = got ? got - 1 : 0;
	if (!head) printf("%d of %d pictures, %d key, %d marked bad, %zu bytes (largest %zu), %.1f per second, %.0f kbit/s at 30 per second\n", got, N, key, bad, bytes, big, got / (dt > 0 ? dt : 1), got ? bytes * 8. * 30 / got / 1000 : 0);
	if (mid && na && nb) printf("average picture before %zu, after %zu bytes\n", sa / na, sb / nb);
	say("close"); close(fd); say("closed"); close(o);
	puts(hdr && got == N && !bad ? "RESULT good" : "RESULT not good"); return 0;
}
