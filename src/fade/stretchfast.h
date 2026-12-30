/* stretch_fast(): Android's end-of-list stretch, same maths without branches and with both directions computed together.
 * Uses what StretchEffect.cpp guarantees: distanceDiff = distanceStretched - stretchAffectedDist. Both directions are the same curve, mirrored.
 * Returns a new string, or NULL when the text isn't exactly the known one. Needs fadefast.h. */
static char *stretch_fast(const char *src)
{
   static const char body[] = "(highp float inPos, highp float overscroll, highp float uStretchAffectedDist, highp float uInverseStretchAffectedDist, highp float distanceStretched, highp float distanceDiff, highp float interpolationStrength, highp float viewportDimension) {\n"
      "if (overscroll > 0.0) {\nif (inPos <= uStretchAffectedDist) {\nhighp float _0_offsetPos = uStretchAffectedDist - inPos;\n"
      "highp float _1_posBasedVariation = mix(1.0, _0_offsetPos * uInverseStretchAffectedDist, interpolationStrength);\n"
      "highp float _2_stretchIntensity = overscroll * _1_posBasedVariation;\nreturn distanceStretched - _0_offsetPos / (1.0 + _2_stretchIntensity);\n"
      "} else {\nreturn distanceDiff + inPos;\n}\n} else if (overscroll < 0.0) {\nhighp float stretchAffectedDist = viewportDimension - uStretchAffectedDist;\n"
      "if (inPos >= stretchAffectedDist) {\nhighp float _3_offsetPos = inPos - stretchAffectedDist;\n"
      "highp float _4_posBasedVariation = mix(1.0, _3_offsetPos * uInverseStretchAffectedDist, interpolationStrength);\n"
      "highp float _5_stretchIntensity = -overscroll * _4_posBasedVariation;\nreturn viewportDimension - (distanceStretched - _3_offsetPos / (1.0 + _5_stretchIntensity));\n"
      "} else {\nreturn -distanceDiff + inPos;\n}\n} else {\nreturn inPos;\n}\n}\n";
   if (!strstr(src, body)) return NULL;
   char o[2][64], v[2][8][64]; int len = 0; const char *m = strstr(src, "void main() {\n"), *a = m;
   while (a && (a = strstr(a, " = computeOverscroll_")) && a[-1] == '\n') a++;
   if (!a) return NULL;
   while (a > m && a[-1] != '\n') a--;
   const char *p = a;
   for (int i = 0; i < 2; i++) {
#define N "%63[A-Za-z0-9_]"
      len = 0;
      if (sscanf(p, N " = computeOverscroll_%*[A-Za-z0-9_](" N ", " N ", " N ", " N ", " N ", " N ", " N ", " N ");%n", o[i], v[i][0], v[i][1], v[i][2], v[i][3], v[i][4],
                 v[i][5], v[i][6], v[i][7], &len) != 9 || !len || p[len] != '\n') return NULL;
#undef N
      p += len + 1;
   }
   if (strcmp(v[0][6], v[1][6])) return NULL;
   char n[2400];
#define V(k) v[0][k], v[1][k]
   int k = snprintf(n, sizeof n, "{\nhighp vec2 j3p = vec2(%s, %s);\nhighp vec2 j3o = vec2(%s, %s);\nhighp vec2 j3v = vec2(%s, %s);\nhighp vec2 j3n = step(j3o, vec2(-1e-30));\n"
      "highp vec2 j3s = 1.0 - 2.0 * j3n;\nhighp vec2 j3d = vec2(%s, %s) - (j3n * j3v + j3s * j3p);\nhighp vec2 j3f = max(j3d, 0.0);\n"
      "highp vec2 j3r = vec2(%s, %s) + (j3f - j3d) - j3f / (1.0 + abs(j3o) * ((1.0 - %s) + j3f * (vec2(%s, %s) * %s)));\n"
      "j3r = j3n * j3v + j3s * j3r;\n%s = j3r.x;\n%s = j3r.y;\n}\n", V(0), V(1), V(7), V(2), V(4), v[0][6], V(3), v[0][6], o[0], o[1]);
#undef V
   if (k >= (int)sizeof n) return NULL;
   char *s0 = strdup(src), *r = s0 ? fade_splice(s0, s0 + (a - src), s0 + (p - src), n) : NULL; free(s0); return r;
}
