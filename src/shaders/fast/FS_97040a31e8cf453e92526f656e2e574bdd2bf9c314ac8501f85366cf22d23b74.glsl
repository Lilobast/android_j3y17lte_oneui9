#version 100

precision mediump float;
precision mediump sampler2D;
uniform highp mat3 umatrix_S1_c0_c0;
uniform highp float uMaxStretchIntensity_S1_c0;
uniform highp float uStretchAffectedDistX_S1_c0;
uniform highp float uStretchAffectedDistY_S1_c0;
uniform highp float uDistanceStretchedX_S1_c0;
uniform highp float uDistanceStretchedY_S1_c0;
uniform highp float uInverseDistanceStretchedX_S1_c0;
uniform highp float uInverseDistanceStretchedY_S1_c0;
uniform highp float uDistDiffX_S1_c0;
uniform highp float uDistDiffY_S1_c0;
uniform highp float uScrollX_S1_c0;
uniform highp float uScrollY_S1_c0;
uniform highp float uOverscrollX_S1_c0;
uniform highp float uOverscrollY_S1_c0;
uniform highp float uviewportWidth_S1_c0;
uniform highp float uviewportHeight_S1_c0;
uniform highp float uInterpolationStrength_S1_c0;
uniform highp mat3 umatrix_S1;
uniform sampler2D uTextureSampler_0_S1;
varying mediump vec4 vcolor_S0;
varying highp vec2 vTransformedCoords_2_S0;
void main() {
highp vec2 c = vTransformedCoords_2_S0 + vec2(uScrollX_S1_c0, uScrollY_S1_c0);
if (uOverscrollX_S1_c0 != 0.0) {
highp float g = sign(uOverscrollX_S1_c0), n = g < 0.0 ? uviewportWidth_S1_c0 : 0.0, d = uStretchAffectedDistX_S1_c0 - (n + g * c.x), o = max(d, 0.0);
c.x = n + g * (uDistanceStretchedX_S1_c0 + (o - d) - o / (1.0 + abs(uOverscrollX_S1_c0) * (1.0 - uInterpolationStrength_S1_c0 + o * uInverseDistanceStretchedX_S1_c0 * uInterpolationStrength_S1_c0)));
}
if (uOverscrollY_S1_c0 != 0.0) {
highp float g = sign(uOverscrollY_S1_c0), n = g < 0.0 ? uviewportHeight_S1_c0 : 0.0, d = uStretchAffectedDistY_S1_c0 - (n + g * c.y), o = max(d, 0.0);
c.y = n + g * (uDistanceStretchedY_S1_c0 + (o - d) - o / (1.0 + abs(uOverscrollY_S1_c0) * (1.0 - uInterpolationStrength_S1_c0 + o * uInverseDistanceStretchedY_S1_c0 * uInterpolationStrength_S1_c0)));
}
gl_FragColor = texture2D(uTextureSampler_0_S1, (umatrix_S1_c0_c0 * vec3(c, 1.0)).xy, -0.475);
}
