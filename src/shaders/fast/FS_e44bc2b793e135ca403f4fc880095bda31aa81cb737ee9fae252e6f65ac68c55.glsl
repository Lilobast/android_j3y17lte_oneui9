#version 100

precision mediump float;
precision mediump sampler2D;
uniform highp mat3 umatrix_S1_c0_c0_c0_c0_c0_c0;
uniform highp vec4 us_S1_c0_c0_c0_c0_c0;
uniform highp mat3 umatrix_S1_c0_c0_c0_c0;
uniform highp mat3 umatrix_S1_c0_c0;
uniform highp mat3 umatrix_S1_c0_c1;
uniform highp float usaturation_S1_c0;
uniform highp mat3 umatrix_S1;
uniform sampler2D uTextureSampler_0_S1;
uniform sampler2D uTextureSampler_1_S1;
varying mediump vec4 vcolor_S0;
varying highp vec2 vTransformedCoords_4_S0;
#define T(c) texture2D(uTextureSampler_0_S1, c, -0.475).xyz
#define L(x) dot(texture2D(uTextureSampler_1_S1, vec2(x, umatrix_S1_c0_c1[2][1]), -0.475).xy, vec2(0.996078432, 0.003921569))
void main() {
highp vec4 s = vec4(umatrix_S1_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0[1][1], umatrix_S1_c0_c0_c0_c0[0][0], -umatrix_S1_c0_c0_c0_c0[1][1]) * 0.25;
highp vec4 b = (vTransformedCoords_4_S0 * vec2(umatrix_S1_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0[1][1]) + umatrix_S1_c0_c0_c0_c0[2].xy).xyxy;
highp vec4 m = vec4(umatrix_S1_c0_c0_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0_c0_c0[1][1], umatrix_S1_c0_c0_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0_c0_c0[1][1]);
highp vec4 k = clamp(b + s, us_S1_c0_c0_c0_c0_c0.xyxy, us_S1_c0_c0_c0_c0_c0.zwzw) * m + umatrix_S1_c0_c0_c0_c0_c0_c0[2].xyxy;
mediump vec3 c = T(k.xy) + T(k.zw);
k = clamp(b - s, us_S1_c0_c0_c0_c0_c0.xyxy, us_S1_c0_c0_c0_c0_c0.zwzw) * m + umatrix_S1_c0_c0_c0_c0_c0_c0[2].xyxy;
c += T(k.xy) + T(k.zw);
highp vec3 i = c * (0.25 * 255.0 * umatrix_S1_c0_c1[0][0]) + umatrix_S1_c0_c1[2][0];
highp vec3 v = vec3(L(i.x), L(i.y), L(i.z));
highp float hi = max(max(v.x, v.y), v.z);
highp float lo = min(min(v.x, v.y), v.z);
highp float t = min(usaturation_S1_c0, hi / max(hi - lo, 0.0001));
gl_FragColor = vec4(min(hi - (hi - v) * t, 1.0), 1.0);
}
