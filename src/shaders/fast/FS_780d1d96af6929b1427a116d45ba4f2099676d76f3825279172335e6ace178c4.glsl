#version 100

precision mediump float;
precision mediump sampler2D;
uniform highp mat3 umatrix_S1_c0_c0_c0_c0;
uniform highp float uin_blurOffset_S1_c0_c0_c0;
uniform highp float uin_crossFade_S1_c0_c0_c0;
uniform highp float uin_weightedCrossFade_S1_c0_c0_c0;
uniform highp mat3 umatrix_S1_c0_c0;
uniform highp vec2 uiResolution_S1_c0;
uniform highp mat3 umatrix_S1;
uniform sampler2D uTextureSampler_0_S1;
varying mediump vec4 vcolor_S0;
varying highp vec2 vTransformedCoords_2_S0;
varying highp vec2 vTransformedCoords_4_S0;
#define T(c) texture2D(uTextureSampler_0_S1, c, -0.475).xyz
void main() {
highp float o = fract(sin(dot(vTransformedCoords_2_S0 / uiResolution_S1_c0, vec2(12.9898, 78.233))) * 43758.5469) * 2.0 - 1.0;
mediump float r_ = sign(o) * (sqrt(abs(o)) - 1.0) * 0.003921569;
highp vec4 s = vec4(umatrix_S1_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0[1][1], umatrix_S1_c0_c0_c0_c0[0][0], umatrix_S1_c0_c0_c0_c0[1][1]);
highp vec2 b = vTransformedCoords_4_S0 * s.xy + umatrix_S1_c0_c0_c0_c0[2].xy;
s *= uin_blurOffset_S1_c0_c0_c0;
highp vec4 q = s * vec4(0.6234898, 0.7818315, -0.222520933, 0.9749279);
highp vec4 r = s * vec4(0.90096885, -0.433883727, 1.0, 0.0);
highp vec4 k = b.xyxy + q;
mediump vec3 c = T(k.xy);
c += T(k.zw);
k = b.xyxy - vec4(q.xy, -q.z, q.w);
c += T(k.xy);
c += T(k.zw);
k = b.xyxy + r;
c += T(k.xy);
c += T(k.zw);
k.xy = b - r.xy;
c += T(k.xy);
c += T(b);
gl_FragColor = vec4(c * uin_weightedCrossFade_S1_c0_c0_c0 + r_, uin_crossFade_S1_c0_c0_c0);
}
