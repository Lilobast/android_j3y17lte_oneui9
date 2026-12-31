package com.honeyspace.common.taskscene;

import android.graphics.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/*
 * Cards of the recents screen, cheaper with the same picture (put into the launcher by src/dexpatch/launcher1.py).
 * One card was painted 3 times over its whole area: background colour, screenshot, dimming gradient. Here one shader computes the
 * same result in one pass.
 */
public final class J3Card {
	private static final String AGSL =
			"uniform shader s; uniform half4 bg; uniform half4 d0; uniform half4 d1; uniform float2 x;\n"
			+ "half4 main(float2 p) { half4 c = s.eval(p); c += bg * (1 - c.a);\n"
			+ "half4 d = mix(d0, d1, half(clamp((p.x + x.x) * x.y, 0, 1))); return c * (1 - d.a) + d; }";

	/** the dimming gradient of a card; also usable alone, like the original paint */
	static final class Dim extends Paint {
		final RectF b;
		final int start, end;
		RuntimeShader rs;
		Paint card;

		Dim(RectF b, int start, int end) {
			this.b = b; this.start = start; this.end = end;
			setShader(new LinearGradient(b.left, 0, b.right, 0, start, end, Shader.TileMode.CLAMP));
		}
	}

	public static Paint ramp(RectF b, int start, int end) { return new Dim(b, start, end); }

	private static void color(RuntimeShader r, String name, int c, float k) {
		float a = Color.alpha(c) / 255f * k;
		r.setFloatUniform(name, Color.red(c) / 255f * a, Color.green(c) / 255f * a, Color.blue(c) / 255f * a, a);
	}

	/** paints everything from the background to the outline; false: nothing painted, use the original way */
	public static boolean draw(TaskSceneView v, Canvas c, List<RectF> bounds, float ratio) {
		List<Paint> cards;
		List<RectF> db;
		List<float[]> br;
		try {
			List<Paint> bg = v.getBackgroundPaints(), fg = v.getForegroundPaints(), dim = v.getForegroundDimPaint();
			int n = bg.size();
			if (n == 0 || fg.size() != n || dim.size() != n || bounds.size() != n) return false;
			for (Paint p : (List<Paint>) v.getForegroundShadowPaints()) if (p != null) return false;
			List<RectF> fb = v.getSceneStateInfo().getDestCropBounds(ratio);
			db = v.getSceneStateInfo().getDestBgCropBounds(ratio, 0);
			List<float[]> fr = v.getForegroundCornerRadii();
			br = v.getBackgroundCornerRadii();
			if (fb.size() != n || db.size() != n || fr.size() != n || br.size() != n) return false;
			for (int i = 0; i < n; i++) {
				Paint b = bg.get(i), p = fg.get(i);
				RectF f = fb.get(i), g = db.get(i);
				if (b == null || b.getShader() != null || p == null || p.getAlpha() != 255 || !(p.getShader() instanceof BitmapShader)
						|| !(dim.get(i) instanceof Dim) || Math.abs(f.left - g.left) > .6f || Math.abs(f.top - g.top) > .6f
						|| Math.abs(f.right - g.right) > .6f || Math.abs(f.bottom - g.bottom) > .6f
						|| !Arrays.equals(fr.get(i), br.get(i))) return false;
			}
			v.initForegroundPaints(ratio, v.getRotateMatrix(), c.getWidth(), c.getHeight());
			v.initForegroundDimPaint();
			cards = new ArrayList<>(n);
			for (int i = 0; i < n; i++) {
				Dim d = (Dim) dim.get(i);
				BitmapShader s = (BitmapShader) fg.get(i).getShader();
				if (d.rs == null) {
					d.rs = new RuntimeShader(AGSL);
					d.rs.setFloatUniform("x", -d.b.left, 1 / Math.max(d.b.width(), 1));
					d.card = new Paint(fg.get(i));
				}
				if (s.getFilterMode() != BitmapShader.FILTER_MODE_LINEAR) s.setFilterMode(BitmapShader.FILTER_MODE_LINEAR);
				float k = d.getAlpha() / 255f;
				d.rs.setInputShader("s", s);
				color(d.rs, "bg", bg.get(i).getColor(), 1);
				color(d.rs, "d0", d.start, k);
				color(d.rs, "d1", d.end, k);
				d.card.setShader(d.rs);
				cards.add(d.card);
			}
		} catch (RuntimeException e) {
			android.util.Log.w("J3Card", e);
			return false;
		}
		PointF scale = v.getViewScaleEffect().invoke();
		v.draw(c, cards, db, br, scale);
		v.draw(c, v.getStrokePaint(), bounds, br, scale);
		return true;
	}
}
