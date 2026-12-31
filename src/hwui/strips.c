/*
 * Stretch at the end of a list without Android's extra full-screen layer, for Samsung's finished libhwui (One UI 9, S24 FE).
 * Android draws the view into a layer and bends it with a shader. Here the view is drawn directly in 3 strips; each edge of a strip sits
 * exactly where the shader's curve puts it, straight in between (at most 0.8 pixel off, src/dexpatch/stretchcheck.py). Same idea as
 * effects/StretchStrips.h of the LineageOS 24 port. src/hwui/strips.py puts this into the library.
 *
 * The amounts are kept in maxStretchAmountX/Y (nobody else needs them without the shader), so mStretchDirection stays 0 and no
 * other part of the library asks for a layer.
 */
typedef struct { float l, t, r, b; } Rect;
typedef struct SkCanvas SkCanvas;
int  canvas_save(SkCanvas *);
void canvas_restore(SkCanvas *);
void canvas_clipRect(SkCanvas *, const Rect *, int op, _Bool aa);
void canvas_translate(SkCanvas *, float, float);
void canvas_scale(SkCanvas *, float, float);
void draw_content(const void *drawable, SkCanvas *);

#define F(p, o) (*(const float *)((const char *)(p) + (o)))
#define I(p, o) (*(const int *)((const char *)(p) + (o)))
#define P(p, o) (*(const void *const *)((const char *)(p) + (o)))
#define B(p, o) (*(const unsigned char *)((const char *)(p) + (o)))

/* content line that the shader shows at line pos; o < 0 = stretch at the end */
static inline float line(float pos, float size, float o)
{
	float rest;

	if (o < 0)
		pos = size - pos;
	rest = size - pos;
	float a = __builtin_fabsf(o);
	float v = size / (1.f + a) - rest / (1.f + a * (.3f + .7f * rest / size));
	return o < 0 ? size - v : v;
}

__attribute__((noinline)) static void strips(const void *drawable, SkCanvas *c)
{
	const void *n = P(drawable, 0x10);	/* RenderNode, drawn properties from 0x28 on */
	float ox = F(n, 0x130), oy = F(n, 0x134);

	if ((ox != 0 && oy != 0) || P(n, 0xf8) || P(n, 0x100) || B(n, 0x86))
		goto plain;	/* both ways at once, or a matrix of its own */

	float sx = 1, sy = 1, tx = I(n, 0x30), ty = I(n, 0x34);
	const float *m = P(n, 0x148);

	if (m) {
		if (m[1] != 0 || m[3] != 0 || m[6] != 0 || m[7] != 0 || m[8] != 1 || !(m[0] > 0) || !(m[4] > 0))
			goto plain;	/* turned */
		sx = m[0]; sy = m[4];
		tx += m[2]; ty += m[5];
	}
	int w = I(n, 0x40), h = I(n, 0x44), vertical = oy != 0, size = vertical ? h : w;
	float o = vertical ? oy : ox;

	if (size < 48 || !(o > -1.f && o < 1.f))
		goto plain;
	for (int i = 0; i < 3; i++) {
		int a = i * size / 3, b = (i + 1) * size / 3;
		float from = line(a, size, o), to = line(b, size, o);
		float s = (b - a) / (to - from), off = a - from * s;
		Rect r;

		if (vertical)
			r = (Rect){ tx, ty + a * sy, tx + w * sx, ty + b * sy };
		else
			r = (Rect){ tx + a * sx, ty, tx + b * sx, ty + h * sy };
		canvas_save(c);
		canvas_clipRect(c, &r, 1, 0);
		/* the strip's scale, seen from the parent: q -> s * (q - t) + off * scale + t */
		if (vertical) {
			canvas_translate(c, 0, off * sy + ty - s * ty);
			canvas_scale(c, 1, s);
		} else {
			canvas_translate(c, off * sx + tx - s * tx, 0);
			canvas_scale(c, s, 1);
		}
		draw_content(drawable, c);
		canvas_restore(c);
	}
	return;
plain:
	draw_content(drawable, c);
}

/* every view comes through here: as short as possible */
__attribute__((section(".text.entry"))) void j3_draw(const void *drawable, SkCanvas *c)
{
	const void *n = P(drawable, 0x10);

	if (__builtin_expect(!(*(const unsigned long *)((const char *)n + 0x130)) || B(drawable, 0x40) != 1, 1))
		return draw_content(drawable, c);
	strips(drawable, c);
}
