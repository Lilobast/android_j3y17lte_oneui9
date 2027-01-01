/*
 * Samsung's rounded corners (SeslRoundedCorner, part of 28 apps) rebuild their little shape on
 * every draw, so Skia cuts each one into triangles again in every frame. Here the shape is drawn
 * once into a small mask, and the mask is used from then on. Same picture. Called in place of
 * the last call in SkiaCanvas::drawPath; anything that is not exactly such a corner goes on as before.
 */
typedef unsigned long u64; typedef unsigned int u32; typedef unsigned char u8; typedef short s16;
typedef struct { float x, y; } Pt;
typedef struct { u64 v[3]; } Ret;	/* returned through x8, like the C++ objects */
typedef struct { void *cs; u32 ct, at; int w, h; } Info;
typedef struct { int aniso; u8 cubic; float b, c; int filter, mip; } Sampling;
typedef void (*DrawPath)(void *, const void *, const void *);

#pragma GCC visibility push(hidden)	/* addresses relative to the code; through a table they would be wrong after loading */

extern char rec_onDrawPath[];
void canvas_drawPath(void *, const void *, const void *);
void canvas_drawImage(void *, const void *, float, float, const Sampling *, const void *);
void canvas_translate(void *, float, float);
void canvas_ctor(void *, const void *bitmap);
void canvas_dtor(void *);
void bitmap_dtor(void *);
_Bool bitmap_alloc(void *, const Info *);
void bitmap_erase(const void *, u32);
void bitmap_immutable(void *);
void paint_ctor(void *);
void paint_dtor(void *);
Ret image_from(const void *bitmap);

#define N 16
typedef struct { void *img; s16 k[24]; } Slot;
extern struct { Slot s[N]; u32 used; } cache;	/* after the library's own variables */

#define Q(p, o) (*(const u64 *)((const char *)(p) + (o)))
#define D(p, o) (*(const u32 *)((const char *)(p) + (o)))

static __attribute__((noinline)) void *make(const void *path, float x, float y, int w, int h, const s16 *k)
{
	_Alignas(16) char canvas[0x1000], bitmap[0x40], paint[0x80];
	Info in = { 0, 1, 2, w, h };	/* alpha only */
	void *img = 0;
	u32 i;

	if (__atomic_load_n(&cache.used, __ATOMIC_RELAXED) >= N)
		return 0;
	for (i = 0; i < sizeof(bitmap) / 8; i++)
		((volatile u64 *)bitmap)[i] = 0;
	if (bitmap_alloc(bitmap, &in)) {
		bitmap_erase(bitmap, 0);
		paint_ctor(paint);
		*(u32 *)(paint + 0x48) |= 1;	/* smooth edges */
		canvas_ctor(canvas, bitmap);
		canvas_translate(canvas, -x, -y);
		canvas_drawPath(canvas, path, paint);
		canvas_dtor(canvas);
		paint_dtor(paint);
		bitmap_immutable(bitmap);
		img = (void *)image_from(bitmap).v[0];	/* kept for good */
	}
	bitmap_dtor(bitmap);
	if (img && (i = __atomic_fetch_add(&cache.used, 1, __ATOMIC_RELAXED)) < N) {
		for (int j = 0; j < 24; j++)
			cache.s[i].k[j] = k[j];
		__atomic_store_n(&cache.s[i].img, img, __ATOMIC_RELEASE);
	}
	return img;
}

static __attribute__((noinline)) _Bool corner(void *c, const void *path, const void *paint)
{
	const char *d = *(const char **)path;
	const Pt *p = (const Pt *)Q(d, 0x30);
	float x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
	static const Sampling linear = { 0, 0, 0, 0, 1, 0 };
	s16 k[24];
	void *img = 0;

	/* move, line, 3 curves, line, close; Android's parser adds a last move to the start */
	if ((*(const u64 *)Q(d, 0x50) & 0xffffffffffffffUL) != 0x05010404040100UL || (Q(d, 0x58) == 8 && ((const u8 *)Q(d, 0x50))[7]))
		return 0;
	/* filled, smooth, plain colour (a colour filter is fine) */
	if (Q(paint, 0) | Q(paint, 8) | Q(paint, 0x10) | Q(paint, 0x20) | Q(paint, 0x28) || (D(paint, 0x48) & 0xc1) != 1)
		return 0;
	for (int i = 1; i < 12; i++) {
		x0 = p[i].x < x0 ? p[i].x : x0; x1 = p[i].x > x1 ? p[i].x : x1;
		y0 = p[i].y < y0 ? p[i].y : y0; y1 = p[i].y > y1 ? p[i].y : y1;
	}
	if (!(x1 - x0 < 120 && y1 - y0 < 120 && x0 > -30000 && y0 > -30000 && x1 < 30000 && y1 < 30000))
		return 0;
	x0 = __builtin_floorf(x0 + 1 / 128.f); y0 = __builtin_floorf(y0 + 1 / 128.f);
	for (int i = 0; i < 12; i++) {
		k[2 * i] = (s16)((p[i].x - x0) * 128 + .5f);
		k[2 * i + 1] = (s16)((p[i].y - y0) * 128 + .5f);
	}
	for (int i = 0; i < N && !img; i++) {
		int j = 0;
		void *m = __atomic_load_n(&cache.s[i].img, __ATOMIC_ACQUIRE);

		if (!m)
			continue;
		while (j < 24 && (u32)(k[j] - cache.s[i].k[j] + 2) < 5)
			j++;
		if (j == 24)
			img = m;
	}
	if (!img)
		img = make(path, x0, y0, (int)(x1 - x0) + 1, (int)(y1 - y0) + 1, k);
	if (!img)
		return 0;
	canvas_drawImage(c, img, x0, y0, &linear, paint);
	return 1;
}

__attribute__((section(".text.entry"))) void j3_path(void *c, const void *path, const void *paint)
{
	const char *d = *(const char **)path;
	DrawPath draw = (*(DrawPath **)c)[0xe8 / 8];

	if (__builtin_expect(Q(d, 0x58) - 7 < 2 && Q(d, 0x38) == Q(d, 0x58) + 5 && (char *)draw == rec_onDrawPath, 0) && corner(c, path, paint))
		return;
	draw(c, path, paint);
}
