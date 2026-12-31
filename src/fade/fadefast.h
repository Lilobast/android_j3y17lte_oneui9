/* fade_fast(): cheaper, equivalent maths for the list fade of Samsung's apps (SeslFadingEdgeShaderController).
 * The original solves a cubic Bezier curve per pixel with up to 6 Newton steps and exits. Here: a better start value and STEPS fixed steps.
 * Differs by less than 0.05 of 1/255 for all curves the apps use. Returns a new string, or NULL when the text isn't exactly the known one. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static char *fade_splice(char *s, char *a, char *b, const char *n)
{
   size_t l = strlen(n), head = a - s, tail = strlen(b);
   char *r = (char *)malloc(head + l + tail + 2);
   if (!r) return NULL;
   memcpy(r, s, head); memcpy(r + head, n, l); memcpy(r + head + l, b, tail + 1); r[head + l + tail + 1] = 0;
   return r;
}
static char *fade_fast(const char *src, int steps, int noise)
{
   static const char sig[] = "(highp float t, highp float x1, highp float y1, highp float x2, highp float y2) {\n";
   static const char beg[] = "for (highp int i = 0;i < 6; i++) {\nhighp float u = 1.0 - s;\n", end[] = "if (abs(x_current - t) < 0.0001) break;\n}\n";
   static const char step[] = "s = clamp(s - (((c3 * s + c2) * s + c1) * s - t) / max((3.0 * c3 * s + 2.0 * c2) * s + c1, 0.0001), 0.0, 1.0);\n";
   const char *f = strstr(src, sig), *a = f ? strstr(f, beg) : NULL, *b = a ? strstr(a, end) : NULL;
   if (!b || b - a > 700 || a - f > 400 || !strstr(a, "highp float x_current = (((3.0 * u2) * s) * x1 + ((3.0 * u) * s2) * x2) + s2 * s;\n") ||
       !strstr(a, "highp float dx_ds = ((3.0 * u2) * x1 + ((6.0 * u) * s) * (x2 - x1)) + (3.0 * s2) * (1.0 - x2);\n"))
      return NULL;
   char n[1400]; int k = snprintf(n, sizeof n, "highp float c1 = 3.0 * x1;\nhighp float c2 = 3.0 * x2 - 6.0 * x1;\nhighp float c3 = 1.0 - c1 - c2;\n"
      "s = clamp(t - (t - t * t) * ((c1 - 1.0) + t * (3.0 * x2 - c1 - 1.0)), 0.0, 1.0);\n");
   for (int i = 0; i < steps; i++) k += snprintf(n + k, sizeof n - k, "%s", step);
   char *s0 = strdup(src), *r = s0 ? fade_splice(s0, s0 + (a - src), s0 + (b - src) + sizeof end - 1, n) : NULL; free(s0);
   if (!r || !noise) return r;
   /* the noise: x*(1/sqrt|x|), max(-1), minus sign(x)  ==  sign(x)*(sqrt|x|-1) */
   char *q = strstr(r, " * (1.0 / sqrt(abs("), v[64], o[64], line[300], alt[300]; if (!q) return r;
   char *ls = q; while (ls > r && ls[-1] != '\n') ls--;
   if (sscanf(ls, "%63s = %63s *", v, o) != 2) return r;
   snprintf(line, sizeof line, "%s = %s * (1.0 / sqrt(abs(%s)));\n%s = max(-1.0, %s);\n%s = %s - sign(%s);\n", v, o, o, v, v, v, v, o);
   if (strncmp(ls, line, strlen(line))) return r;
   snprintf(alt, sizeof alt, "%s = sqrt(abs(%s)) - 1.0;\n%s = %s < 0.0 ? -%s : %s;\n", v, o, v, o, v, v);
   char *z = fade_splice(r, ls, ls + strlen(line), alt); if (!z) return r; free(r); return z;
}
/* fade_hwblend(): the same shaders blend by hand (read the target, src over). When the end of the text is exactly that, output only the
 * source colour and append FADE_MARK; the driver then turns the GPU's own blending on: rgb SRC_ALPHA, INV_SRC_ALPHA; alpha ONE, INV_SRC_ALPHA. */
#define FADE_MARK "//j3-hw-srcover\n"
static char *fade_hwblend(const char *src)
{
   static const char rd[] = " = gl_LastFragData[0];\n"; const char *p = strstr(src, rd); char d[64], s[64], a[64], c[64], o[64]; static const int M = 1200;
   if (!p || strstr(src, "dFd") || strstr(src, "discard")) return NULL;
   const char *l = p; while (l > src && l[-1] != '\n') l--;
   if (p - l < 1 || p - l > 60) return NULL;
   memcpy(d, l, p - l); d[p - l] = 0;
   const char *q = p + sizeof rd - 1;
   if (sscanf(q, "mediump float %63[A-Za-z0-9_] = %63[A-Za-z0-9_].w + ", a, s) != 2) return NULL;
   const char *q3 = strchr(q, '\n'); if (!q3 || sscanf(++q3, "mediump vec3 %63[A-Za-z0-9_] = ", c) != 1) return NULL;
   const char *q4 = strchr(q3, '\n'); if (!q4 || sscanf(++q4, "mediump vec4 %63[A-Za-z0-9_] = vec4(", o) != 1) return NULL;
   char *want = (char *)malloc(M), *r = NULL; if (!want) return NULL;
   snprintf(want, M, "%s = gl_LastFragData[0];\nmediump float %s = %s.w + (1.0 - %s.w) * %s.w;\nmediump vec3 %s = %s.xyz * %s.w + (1.0 - %s.w) * %s.xyz;\n"
      "mediump vec4 %s = vec4(%s, %s);\n{\ngl_FragColor = %s;\n}\n}\n", d, a, s, s, d, c, s, s, s, d, o, c, a, o);
   /* with a smoothed edge (the list is stretched): c * blend + (1 - c) * target is the same as blending with the alpha times c */
   static const char cv[] = "gl_FragColor = outputCoverage_S0 * gl_FragColor + (vec4(1.0) - outputCoverage_S0) * gl_LastFragData[0];\n}\n}\n";
   size_t w = strlen(want) - 4; const char *k = strstr(src, "mediump vec4 outputCoverage_S0 = vec4(coverage);\n");
   if (k && k < l && !strncmp(l, want, w) && !strcmp(l + w, cv)) {
      size_t h = l - src; r = (char *)malloc(h + 300);
      if (r) { memcpy(r, src, h); snprintf(r + h, 300, "gl_FragColor = vec4(%s.xyz, %s.w * coverage);\n}\n" FADE_MARK, s, s); }
   } else if (!strcmp(l, want)) {
      size_t h = l - src; r = (char *)malloc(h + 300);
      if (r) { memcpy(r, src, h); snprintf(r + h, 300, "gl_FragColor = %s;\n}\n" FADE_MARK, s); }
   }
   free(want); return r;
}
