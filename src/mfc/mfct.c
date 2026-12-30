// J3 MFC phone test (s5p-mfc, V4L2 mem2mem). Every step is printed before it is done, so the last line shows where it stopped.
//   mfct open                      open + close of /dev/video0 (power, reset, firmware start up to hrvc_stage)
//   mfct header FILE               also parse SPS/PPS and print the size
//   mfct dec FILE CRCFILE N        decode N frames, compare the CRC of every picture with the PC's (N=0: all)
//   mfct speed FILE LOOPS          decode without reading the pictures, print frames per second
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
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NOUT 4
#define MAXCAP 32
#define MAXU 20000
struct plane { uint8_t *p; size_t len; };
static struct plane outb[NOUT], capb[MAXCAP][2];
static size_t units[MAXU][2]; static int nunits;
static uint32_t ref[MAXU]; static int nref;

static int xi(int fd, unsigned long r, void *a) { int e; do e = ioctl(fd, r, a); while (e < 0 && errno == EINTR); return e; }
static void say(const char *s) { printf("> %s\n", s); fflush(stdout); int k = open("/dev/kmsg", O_WRONLY); if (k >= 0) { dprintf(k, "mfct: %s\n", s); close(k); } }
static void die(const char *s) { printf("FAIL %s: %s\n", s, strerror(errno)); exit(1); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static uint32_t tab[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
	if (!tab[1]) for (int i = 0; i < 256; i++) { uint32_t v = i; for (int k = 0; k < 8; k++) v = v & 1 ? v >> 1 ^ 0xEDB88320 : v >> 1; tab[i] = v; }
	c = ~c; while (n--) c = tab[(c ^ *p++) & 255] ^ c >> 8; return ~c;
}

static size_t sc(const uint8_t *b, size_t len, size_t i)
{
	for (; i + 4 <= len; i++) if (!b[i] && !b[i + 1] && (b[i + 2] == 1 || (!b[i + 2] && b[i + 3] == 1))) return i;
	return len;
}
// unit 0 = SPS/PPS/SEI in front of the first slice, then one picture per unit. A slice whose first_mb_in_slice is not 0 (first bit after the NAL byte is 0) belongs to the picture before
static void split(const uint8_t *b, size_t len)
{
	size_t start = sc(b, len, 0), cur = start; int head = 0;
	while (cur < len && nunits < MAXU - 2) {
		size_t nxt = sc(b, len, cur + 3), h = cur + (b[cur + 2] == 1 ? 3 : 4); int t = h < len ? b[h] & 31 : -1;
		if (t == 1 || t == 5) {
			if (!head) { units[nunits][0] = start; units[nunits++][1] = cur - start; start = cur; head = 1; }
			if (nunits > 1 && h + 1 < len && !(b[h + 1] & 0x80)) units[nunits - 1][1] = nxt - units[nunits - 1][0];
			else { units[nunits][0] = start; units[nunits++][1] = nxt - start; }
			start = nxt;
		}
		cur = nxt;
	}
}
static void qbuf(int fd, int type, int idx, int planes, size_t used)
{
	struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { 0 };
	b.type = type; b.memory = V4L2_MEMORY_MMAP; b.index = idx; b.m.planes = pl; b.length = planes; pl[0].bytesused = used;
	if (xi(fd, VIDIOC_QBUF, &b)) die(type == V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE ? "QBUF stream" : "QBUF picture");
}
static void map(int fd, int type, int idx, int planes, struct plane *o, int prot)
{
	struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { 0 };
	b.type = type; b.memory = V4L2_MEMORY_MMAP; b.index = idx; b.m.planes = pl; b.length = planes;
	if (xi(fd, VIDIOC_QUERYBUF, &b)) die("QUERYBUF");
	for (int i = 0; i < planes; i++) {
		o[i].len = pl[i].length; o[i].p = mmap(NULL, pl[i].length, prot, MAP_SHARED, fd, pl[i].m.mem_offset);
		if (o[i].p == MAP_FAILED) die("mmap");
	}
}

int main(int argc, char **argv)
{
	const int OT = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, CT = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	const char *m = argc > 1 ? argv[1] : ""; int fd, i, t; uint8_t *d = NULL;
	int dec = !strcmp(m, "dec"), speed = !strcmp(m, "speed"), header = !strcmp(m, "header");
	if (!dec && !speed && !header && strcmp(m, "open")) { puts("mfct open|header|dec|speed ..."); return 1; }
	alarm(25);
	if (!strcmp(m, "open")) goto dev;
	if (argc < 3) return 1;
	struct stat st; fd = open(argv[2], O_RDONLY); if (fd < 0 || fstat(fd, &st)) die("stream file");
	d = malloc(st.st_size); if (read(fd, d, st.st_size) != st.st_size) die("read"); close(fd);
	split(d, st.st_size); if (nunits < 2) { puts("FAIL no pictures in the file"); return 1; }
	int total = nunits - 1, loops = 1;
	if (dec) {
		FILE *f = argc > 3 ? fopen(argv[3], "r") : NULL; if (!f) die("crc file");
		while (nref < MAXU && fscanf(f, "%x", &ref[nref]) == 1) nref++;
		fclose(f); if (argc > 4 && atoi(argv[4]) > 0 && atoi(argv[4]) < total) total = atoi(argv[4]);
	}
	if (speed && argc > 3) loops = atoi(argv[3]);
	printf("%d pictures, use %d x%d\n", nunits - 1, total, loops);
dev:
	say("open /dev/video0");
	fd = open("/dev/video0", O_RDWR | O_NONBLOCK); if (fd < 0) die("open");
	struct v4l2_capability cap = { 0 }; if (xi(fd, VIDIOC_QUERYCAP, &cap)) die("QUERYCAP");
	printf("%s / %s\n", cap.driver, cap.card);
	if (strcmp((char *)cap.driver, "s5p-mfc")) { puts("FAIL not the MFC"); return 1; }
	if (!d) { say("close"); close(fd); say("closed"); return 0; }

	struct v4l2_format f = { 0 }; f.type = OT; f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264; f.fmt.pix_mp.num_planes = 1;
	f.fmt.pix_mp.plane_fmt[0].sizeimage = 1 << 20; if (xi(fd, VIDIOC_S_FMT, &f)) die("S_FMT");
	say("open instance");
	struct v4l2_requestbuffers rb = { .count = NOUT, .type = OT, .memory = V4L2_MEMORY_MMAP };
	if (xi(fd, VIDIOC_REQBUFS, &rb)) die("REQBUFS stream");
	int nout = rb.count < NOUT ? rb.count : NOUT, fo[NOUT], nfo = 0;
	for (i = 0; i < nout; i++) map(fd, OT, i, 1, &outb[i], PROT_READ | PROT_WRITE);
	say("parse header");
	memcpy(outb[0].p, d + units[0][0], units[0][1]); qbuf(fd, OT, 0, 1, units[0][1]);
	t = OT; if (xi(fd, VIDIOC_STREAMON, &t)) die("STREAMON stream");
	memset(&f, 0, sizeof f); f.type = CT; if (xi(fd, VIDIOC_G_FMT, &f)) die("G_FMT (header not parsed)");
	struct v4l2_pix_format_mplane *p = &f.fmt.pix_mp;
	struct v4l2_crop cr = { .type = CT }; if (xi(fd, VIDIOC_G_CROP, &cr)) die("G_CROP");
	struct v4l2_control c = { .id = V4L2_CID_MIN_BUFFERS_FOR_CAPTURE }; if (xi(fd, VIDIOC_G_CTRL, &c)) die("MIN_BUFFERS");
	printf("format %.4s buffer %ux%u stride %u planes %u+%u, picture %ux%u+%d+%d, min buffers %d\n", (char *)&p->pixelformat, p->width, p->height,
	       p->plane_fmt[0].bytesperline, p->plane_fmt[0].sizeimage, p->plane_fmt[1].sizeimage, cr.c.width, cr.c.height, cr.c.left, cr.c.top, c.value);
	if (header) { say("close"); close(fd); say("closed"); return 0; }
	int W = cr.c.width, H = cr.c.height, S = p->plane_fmt[0].bytesperline;

	say("set picture buffers");
	rb = (struct v4l2_requestbuffers){ .count = c.value + 2, .type = CT, .memory = V4L2_MEMORY_MMAP };
	if (xi(fd, VIDIOC_REQBUFS, &rb)) die("REQBUFS picture");
	int ncap = rb.count; if (ncap > MAXCAP) return 1;
	for (i = 0; i < ncap; i++) { map(fd, CT, i, 2, capb[i], PROT_READ); qbuf(fd, CT, i, 2, 0); }
	t = CT; if (xi(fd, VIDIOC_STREAMON, &t)) die("STREAMON picture");
	struct v4l2_event_subscription es = { .type = V4L2_EVENT_EOS }; xi(fd, VIDIOC_SUBSCRIBE_EVENT, &es);
	say("decode");

	for (i = 1; i < nout; i++) fo[nfo++] = i;
	int next = 1, loop = 0, got = 0, bad = 0, eos = 0, stop = 0, errs = 0; double t0 = now(), last = t0;
	while (!eos && now() - last < 3) {
		while (!stop && nfo) {
			if (next > total) {
				if (++loop < loops) { next = 1; continue; }
				struct v4l2_decoder_cmd dc = { .cmd = V4L2_DEC_CMD_STOP }; if (xi(fd, VIDIOC_DECODER_CMD, &dc)) die("STOP");
				stop = 1; break;
			}
			i = fo[--nfo]; if (units[next][1] > outb[i].len) { puts("FAIL picture too big"); return 1; }
			memcpy(outb[i].p, d + units[next][0], units[next][1]); qbuf(fd, OT, i, 1, units[next][1]); next++;
		}
		struct pollfd pf = { .fd = fd, .events = POLLIN | POLLPRI | (stop ? 0 : POLLOUT) }; poll(&pf, 1, 200);
		if (pf.revents == POLLERR) usleep(5000);
		for (;;) {
			struct v4l2_plane pl = { 0 }; struct v4l2_buffer b = { .type = OT, .memory = V4L2_MEMORY_MMAP, .length = 1 }; b.m.planes = &pl;
			if (xi(fd, VIDIOC_DQBUF, &b)) break;
			fo[nfo++] = b.index;
		}
		for (;;) {
			struct v4l2_plane pl[2] = { 0 }; struct v4l2_buffer b = { .type = CT, .memory = V4L2_MEMORY_MMAP, .length = 2 }; b.m.planes = pl;
			if (xi(fd, VIDIOC_DQBUF, &b)) { if (errno == EIO) { puts("FAIL driver gave up (EIO)"); return 1; } break; }
			if (b.flags & V4L2_BUF_FLAG_ERROR) errs++;
			if (pl[0].bytesused) {
				if (dec) {
					uint32_t v = 0; const uint8_t *y = capb[b.index][0].p + cr.c.top * S + cr.c.left, *u = capb[b.index][1].p + cr.c.top / 2 * S + cr.c.left;
					for (int l = 0; l < H; l++) v = crc(v, y + l * S, W);
					for (int l = 0; l < H / 2; l++) v = crc(v, u + l * S, W);
					if (got >= nref || v != ref[got]) { if (bad++ < 5) printf("picture %d: crc %08x, expected %08x\n", got, v, got < nref ? ref[got] : 0); }
					if (got == 0) { int o = open("/data/local/tmp/mfc0.nv12", O_WRONLY | O_CREAT | O_TRUNC, 0644);
						for (int l = 0; l < H; l++) if (write(o, y + l * S, W) < 0) break;
						for (int l = 0; l < H / 2; l++) if (write(o, u + l * S, W) < 0) break;
						close(o); }
				}
				got++; last = now();
			}
			struct v4l2_event ev; while (!xi(fd, VIDIOC_DQEVENT, &ev)) if (ev.type == V4L2_EVENT_EOS) eos = 1;
			if (!eos) qbuf(fd, CT, b.index, 2, 0);
		}
	}
	double dt = now() - t0; if (!eos) dt -= 3;
	printf("%d of %d pictures, %d wrong, %d marked bad, end %s, %.1f per second\n", got, total * loops, bad, errs, eos ? "seen" : "NOT seen", got / dt);
	say("close"); close(fd); say("closed");
	puts(got == total * loops && !bad && !errs ? "RESULT good" : "RESULT not good");
	return 0;
}
