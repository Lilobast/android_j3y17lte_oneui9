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
highp float easeIn_S1_c0_fff(highp float t, highp float d);
highp float computeOverscrollStart_S1_c0_fffffff(highp float inPos, highp float overscroll, highp float uStretchAffectedDist, highp float uInverseStretchAffectedDist, highp float distanceStretched, highp float interpolationStrength);
highp float computeOverscrollEnd_S1_c0_fffffffff(highp float inPos, highp float overscroll, highp float reverseStretchDist, highp float uStretchAffectedDist, highp float uInverseStretchAffectedDist, highp float distanceStretched, highp float interpolationStrength, highp float viewportDimension);
highp float computeOverscroll_S1_c0_fffffffff(highp float inPos, highp float overscroll, highp float uStretchAffectedDist, highp float uInverseStretchAffectedDist, highp float distanceStretched, highp float distanceDiff, highp float interpolationStrength, highp float viewportDimension);
highp float computeOverscroll_S1_c0_fffffffff(highp float inPos, highp float overscroll, highp float uStretchAffectedDist, highp float uInverseStretchAffectedDist, highp float distanceStretched, highp float distanceDiff, highp float interpolationStrength, highp float viewportDimension) {
if (overscroll > 0.0) {
if (inPos <= uStretchAffectedDist) {
highp float _0_offsetPos = uStretchAffectedDist - inPos;
highp float _1_posBasedVariation = mix(1.0, _0_offsetPos * uInverseStretchAffectedDist, interpolationStrength);
highp float _2_stretchIntensity = overscroll * _1_posBasedVariation;
return distanceStretched - _0_offsetPos / (1.0 + _2_stretchIntensity);
} else {
return distanceDiff + inPos;
}
} else if (overscroll < 0.0) {
highp float stretchAffectedDist = viewportDimension - uStretchAffectedDist;
if (inPos >= stretchAffectedDist) {
highp float _3_offsetPos = inPos - stretchAffectedDist;
highp float _4_posBasedVariation = mix(1.0, _3_offsetPos * uInverseStretchAffectedDist, interpolationStrength);
highp float _5_stretchIntensity = -overscroll * _4_posBasedVariation;
return viewportDimension - (distanceStretched - _3_offsetPos / (1.0 + _5_stretchIntensity));
} else {
return -distanceDiff + inPos;
}
} else {
return inPos;
}
}
void main() {
highp vec2 _13_tmp_1_coords = vTransformedCoords_2_S0;
highp float _14_inU = _13_tmp_1_coords.x;
highp float _15_inV = _13_tmp_1_coords.y;
highp float _16_outU;
highp float _17_outV;
_14_inU += uScrollX_S1_c0;
_15_inV += uScrollY_S1_c0;
_16_outU = computeOverscroll_S1_c0_fffffffff(_14_inU, uOverscrollX_S1_c0, uStretchAffectedDistX_S1_c0, uInverseDistanceStretchedX_S1_c0, uDistanceStretchedX_S1_c0, uDistDiffX_S1_c0, uInterpolationStrength_S1_c0, uviewportWidth_S1_c0);
_17_outV = computeOverscroll_S1_c0_fffffffff(_15_inV, uOverscrollY_S1_c0, uStretchAffectedDistY_S1_c0, uInverseDistanceStretchedY_S1_c0, uDistanceStretchedY_S1_c0, uDistDiffY_S1_c0, uInterpolationStrength_S1_c0, uviewportHeight_S1_c0);
_13_tmp_1_coords.x = _16_outU;
_13_tmp_1_coords.y = _17_outV;
mediump vec4 output_S1 = texture2D(uTextureSampler_0_S1, (umatrix_S1_c0_c0 * vec3(_13_tmp_1_coords, 1.0)).xy, -0.475);
{
gl_FragColor = output_S1;
}
}
