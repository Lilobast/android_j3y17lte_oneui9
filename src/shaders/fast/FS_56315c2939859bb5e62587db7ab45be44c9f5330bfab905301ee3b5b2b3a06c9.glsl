#version 100

precision mediump float;
precision mediump sampler2D;
uniform highp mat3 umatrix_S1_c0_c0_c0_c0;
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
highp vec4 q = s * vec4(0.5, 0.5, 0.5, -0.5);
highp vec4 k = b.xyxy + q;
mediump vec3 c = vec3(r_ * 8.0) + T(k.xy);
c += T(k.zw);
k = b.xyxy - q;
c += T(k.xy);
c += T(k.zw);
c += T(b) * 4.0;
gl_FragColor = vec4(c * 0.125, 1.0);
}
