#version 100

uniform highp vec2 u_skRTFlip;
precision mediump float;
precision mediump sampler2D;
uniform mediump vec4 uthresholds1_7_S1_c0_c0_c0;
uniform mediump vec4 uthresholds9_13_S1_c0_c0_c0;
uniform highp vec4 uscale_S1_c0_c0_c0[5];
uniform highp vec4 ubias_S1_c0_c0_c0[5];
uniform highp mat3 umatrix_S1_c0_c0_c1;
uniform mediump vec4 uleftBorderColor_S1_c0_c0;
uniform mediump vec4 urightBorderColor_S1_c0_c0;
uniform highp mat3 umatrix_S1_c1;
uniform mediump float urange_S1;
uniform sampler2D uTextureSampler_0_S1;
varying mediump vec4 vcolor_S0;
varying highp vec2 vTransformedCoords_6_S0;
void main() {
highp float t = vTransformedCoords_6_S0.x + 1e-05;
mediump float th = t;
highp int i = int(dot(vec4(greaterThanEqual(vec4(th), uthresholds1_7_S1_c0_c0_c0)), vec4(1.0)));
mediump vec4 c = th * uscale_S1_c0_c0_c0[i] + ubias_S1_c0_c0_c0[i];
if (th < 0.0) c = uleftBorderColor_S1_c0_c0;
if (th > 1.0) c = urightBorderColor_S1_c0_c0;
mediump float d = texture2D(uTextureSampler_0_S1, (umatrix_S1_c1 * vec3(gl_FragCoord.x, u_skRTFlip.x + u_skRTFlip.y * gl_FragCoord.y, 1.0)).xy, -0.475).x - 0.5;
gl_FragColor = vec4(clamp(c.xyz + d * urange_S1, 0.0, c.w), c.w);
}
