#version 100

#extension GL_EXT_shader_framebuffer_fetch : require
precision mediump float;
precision mediump sampler2D;
varying highp vec4 vinCircleEdge_S0;
varying mediump vec4 vinColor_S0;
void main() {
highp float d = length(vinCircleEdge_S0.xy);
mediump float a = clamp(vinCircleEdge_S0.z * (1.0 - d), 0.0, 1.0);
gl_FragColor = mix(gl_LastFragData[0], vinColor_S0, a);
}
