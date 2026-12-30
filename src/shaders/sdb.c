// sdb file.glsl...: compiles fragment shaders with Mesa for the T720 (drm-shim); a vertex shader with the same varyings is made on the fly. Mesa prints the statistics
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char *rd(const char *f) { FILE *p = fopen(f, "r"); if (!p) exit(3); char *b = calloc(1, 65536); fread(b, 1, 65535, p); fclose(p); return b; }
static GLuint sh(GLenum t, const char *s) { GLuint x = glCreateShader(t); GLint ok; glShaderSource(x, 1, &s, 0); glCompileShader(x); glGetShaderiv(x, GL_COMPILE_STATUS, &ok); if (!ok) { char l[2000]; glGetShaderInfoLog(x, 2000, 0, l); printf("ERROR %s\n", l); } return x; }
int main(int c, char **v) {
    EGLDisplay d = ((PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT"))(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); EGLConfig cf; EGLint n;
    if (!eglInitialize(d, 0, 0)) return 1; eglBindAPI(EGL_OPENGL_ES_API); EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}; eglChooseConfig(d, ca, &cf, 1, &n);
    EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}; EGLContext x = eglCreateContext(d, n ? cf : 0, 0, xa); eglMakeCurrent(d, 0, 0, x); fprintf(stderr, "GPU %s\n", glGetString(GL_RENDERER));
    GLuint fb, t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    for (int i = 1; i < c; i++) {
        char *f = rd(v[i]), vs[8000] = "attribute vec4 p;\n", body[4000] = "void main() { gl_Position = p;\n", ln[400]; fprintf(stderr, "FILE %s\n", strrchr(v[i], '/') ? strrchr(v[i], '/') + 1 : v[i]);
        for (char *l = strstr(f, "\nvarying "); l; l = strstr(l + 1, "\nvarying ")) { char q[20], ty[20], nm[80]; if (sscanf(l, "\nvarying %19s %19s %79[^;]", q, ty, nm) == 3) { sprintf(ln, "varying %s %s %s;\n", q, ty, nm); strcat(vs, ln); sprintf(ln, "%s = %s(p%s);\n", nm, ty, !strcmp(ty, "float") ? ".x" : !strcmp(ty, "vec2") ? ".xy" : !strcmp(ty, "vec3") ? ".xyz" : ""); strcat(body, ln); } }
        strcat(vs, body); strcat(vs, "}\n"); GLuint p = glCreateProgram(); glAttachShader(p, sh(GL_VERTEX_SHADER, vs)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, f)); glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char l[2000]; glGetProgramInfoLog(p, 2000, 0, l); printf("LINK %s\n", l); }
        glUseProgram(p); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); static float q[8] = {-1, -1, 1, -1, -1, 1, 1, 1}; glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, q); glEnableVertexAttribArray(0); glViewport(0, 0, 64, 64); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glFinish(); free(f);
    }
    return 0;
}
