// Draws each suspect GPU path off-screen, reads pixels back and counts the kernel's "js fault" lines. gltest [test-name]
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int faults(void){ usleep(150000); FILE*f=popen("logcat -d -b kernel | grep -c 'js fault'","r"); int n=-1; if(f){ if(fscanf(f,"%d",&n)!=1)n=-1; pclose(f);} return n; }
static GLuint sh(GLenum t,const char*s){ GLuint x=glCreateShader(t); glShaderSource(x,1,&s,0); glCompileShader(x); GLint ok; glGetShaderiv(x,GL_COMPILE_STATUS,&ok); if(!ok){char b[900];glGetShaderInfoLog(x,900,0,b);printf("compile: %s\n",b);} return x; }
static GLuint prog(const char*fs){ GLuint p=glCreateProgram(); glAttachShader(p,sh(GL_VERTEX_SHADER,"attribute vec2 a;varying vec2 v;void main(){v=a*.5+.5;gl_Position=vec4(a,0.,1.);}")); glAttachShader(p,sh(GL_FRAGMENT_SHADER,fs)); glBindAttribLocation(p,0,"a"); glLinkProgram(p); return p; }
static GLuint tex(int w,int h,GLenum f,GLenum ty){ GLuint t; glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t); glTexImage2D(GL_TEXTURE_2D,0,f,w,h,0,f,ty,0); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE); return t; }
static const float Q[]={-1,-1,1,-1,-1,1,1,1}, T[]={-.8f,-.9f,.9f,-.7f,0,.9f};
static void quad(void){ glVertexAttribPointer(0,2,GL_FLOAT,0,0,Q); glDrawArrays(GL_TRIANGLE_STRIP,0,4);} 
static void tri(void){ glVertexAttribPointer(0,2,GL_FLOAT,0,0,T); glDrawArrays(GL_TRIANGLES,0,3);} 
static GLuint white,grad,src; enum{W=256,H=512};
static void target(GLenum f,GLenum ty,int stencil){ GLuint fb,rb; glGenFramebuffers(1,&fb); glBindFramebuffer(GL_FRAMEBUFFER,fb); glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex(W,H,f,ty),0);
 if(stencil){ glGenRenderbuffers(1,&rb); glBindRenderbuffer(GL_RENDERBUFFER,rb); glRenderbufferStorage(GL_RENDERBUFFER,stencil,W,H); glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_RENDERBUFFER,rb); if(stencil==GL_DEPTH24_STENCIL8_OES) glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rb);} 
 GLenum s=glCheckFramebufferStatus(GL_FRAMEBUFFER); if(s!=GL_FRAMEBUFFER_COMPLETE) printf("  incomplete %x\n",s);
 glViewport(0,0,W,H); glClearColor(.1,.2,.3,1); glClear(GL_COLOR_BUFFER_BIT|GL_STENCIL_BUFFER_BIT); }
static const char*only; static int want(const char*n){ return !only||strstr(n,only); }
static void done(const char*n,int f0){ unsigned char p[8]={0}; glFinish(); glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p); glReadPixels(3,H-3,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p+4); int f=faults();
 printf("%-26s faults %-3d mid %3d,%3d,%3d,%3d corner %3d,%3d,%3d,%3d err %x\n",n,f-f0,p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],glGetError()); fflush(stdout);
 glDisable(GL_BLEND); glDisable(GL_STENCIL_TEST); glColorMask(1,1,1,1); glDisable(GL_SCISSOR_TEST); glBlendEquation(GL_FUNC_ADD); glStencilMask(255); }
int main(int c,char**v){ only=c>1?v[1]:0; EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d,0,0); EGLint a[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE},n; EGLConfig cfg; eglChooseConfig(d,a,&cfg,1,&n);
 EGLint pb[]={EGL_WIDTH,64,EGL_HEIGHT,64,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE}; EGLSurface s=eglCreatePbufferSurface(d,cfg,pb); EGLContext x=eglCreateContext(d,cfg,0,ca); if(!eglMakeCurrent(d,s,s,x)){printf("egl fail %x\n",eglGetError());return 1;}
 printf("%s | %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION)); glEnableVertexAttribArray(0);
 white=prog("precision mediump float;void main(){gl_FragColor=vec4(.5,.5,.5,.5);}"); grad=prog("precision mediump float;varying vec2 v;void main(){gl_FragColor=vec4(v,0.,1.)*.5;}"); src=prog("precision mediump float;varying vec2 v;uniform sampler2D t;void main(){gl_FragColor=texture2D(t,v);}");
#define T0(name) if(want(name)) for(int f0=faults(),k=1;k;k=0,done(name,f0))
 T0("plain"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(grad); quad(); }
 T0("srcover"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glEnable(GL_BLEND); glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA); glUseProgram(grad); quad(); }
 int st[]={GL_STENCIL_INDEX8,GL_DEPTH24_STENCIL8_OES}; const char*sn[]={"stencil-only s8","stencil-only d24s8"},*sm[]={"stencil-cover s8","stencil-cover d24s8"};
 for(int i=0;i<2;i++){ T0(sn[i]){ target(GL_RGBA,GL_UNSIGNED_BYTE,st[i]); glUseProgram(white); glEnable(GL_STENCIL_TEST); glStencilFunc(GL_ALWAYS,1,255); glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE); glColorMask(0,0,0,0); tri(); }
  T0(sm[i]){ target(GL_RGBA,GL_UNSIGNED_BYTE,st[i]); glUseProgram(white); glEnable(GL_STENCIL_TEST); glStencilFunc(GL_ALWAYS,1,255); glStencilOp(GL_KEEP,GL_KEEP,GL_REPLACE); glColorMask(0,0,0,0); tri(); glColorMask(1,1,1,1); glStencilFunc(GL_EQUAL,1,255); glStencilOp(GL_KEEP,GL_KEEP,GL_KEEP); glUseProgram(grad); quad(); } }
 T0("colormask0 nostencil"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(white); glColorMask(0,0,0,0); quad(); }
 T0("colormask rgb"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(white); glColorMask(1,1,1,0); quad(); }
 struct{const char*n;GLenum s,d;}B[]={{"blend dstcolor/zero",GL_DST_COLOR,GL_ZERO},{"blend zero/srccolor",GL_ZERO,GL_SRC_COLOR},{"blend screen",GL_ONE,GL_ONE_MINUS_SRC_COLOR},{"blend dstalpha/1-srca",GL_DST_ALPHA,GL_ONE_MINUS_SRC_ALPHA},{"blend 1-dsta/one",GL_ONE_MINUS_DST_ALPHA,GL_ONE},{"blend 1-dstc/1-srcc",GL_ONE_MINUS_DST_COLOR,GL_ONE_MINUS_SRC_COLOR},{"blend satur",GL_SRC_ALPHA_SATURATE,GL_ONE},{"blend const",GL_CONSTANT_COLOR,GL_ONE_MINUS_CONSTANT_COLOR},{"blend dst-in",GL_ZERO,GL_SRC_ALPHA},{"blend dst-out",GL_ZERO,GL_ONE_MINUS_SRC_ALPHA},{"blend 1-dsta/1-srca xor",GL_ONE_MINUS_DST_ALPHA,GL_ONE_MINUS_SRC_ALPHA}};
 for(unsigned i=0;i<sizeof B/sizeof*B;i++) T0(B[i].n){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glEnable(GL_BLEND); glBlendColor(.2,.4,.6,.8); glBlendFunc(B[i].s,B[i].d); glUseProgram(grad); quad(); }
 T0("blend min/max"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glEnable(GL_BLEND); glBlendEquation(0x8008); glUseProgram(grad); quad(); }
 struct{const char*n;GLenum f,t;}F[]={{"rgb565",GL_RGB,GL_UNSIGNED_SHORT_5_6_5},{"rgba4",GL_RGBA,GL_UNSIGNED_SHORT_4_4_4_4},{"alpha8",GL_ALPHA,GL_UNSIGNED_BYTE},{"r8",GL_RED_EXT,GL_UNSIGNED_BYTE},{"rg8",GL_RG_EXT,GL_UNSIGNED_BYTE},{"half float",GL_RGBA,GL_HALF_FLOAT_OES},{"lum8",GL_LUMINANCE,GL_UNSIGNED_BYTE},{"bgra",GL_BGRA_EXT,GL_UNSIGNED_BYTE},{"rgb8",GL_RGB,GL_UNSIGNED_BYTE}};
 for(unsigned i=0;i<sizeof F/sizeof*F;i++) for(int b=0;b<3;b++){ char nm[40]; snprintf(nm,40,"%s %s",F[i].n,b==2?"dst-in":b?"srcover":"opaque"); T0(nm){ target(F[i].f,F[i].t,0); if(b){glEnable(GL_BLEND); glBlendFunc(b==2?GL_ZERO:GL_ONE,b==2?GL_SRC_ALPHA:GL_ONE_MINUS_SRC_ALPHA);} glUseProgram(grad); quad(); } }
 T0("discard"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(prog("precision mediump float;varying vec2 v;void main(){if(v.x>.6)discard;gl_FragColor=vec4(v,0.,1.);}")); quad(); }
 T0("empty shader"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(prog("void main(){}")); quad(); }
 T0("loop blur"){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); GLuint t=tex(64,64,GL_RGBA,GL_UNSIGNED_BYTE); glBindTexture(GL_TEXTURE_2D,t); glUseProgram(prog("precision highp float;varying vec2 v;uniform sampler2D t;void main(){vec4 c=vec4(0.);for(int i=0;i<28;i++){c+=texture2D(t,v+vec2(float(i)*.01,0.));}gl_FragColor=c/28.+vec4(.2);}")); quad(); }
 T0("fbfetch"){ const char*e=(const char*)glGetString(GL_EXTENSIONS); if(strstr(e,"GL_EXT_shader_framebuffer_fetch")){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glUseProgram(prog("#extension GL_EXT_shader_framebuffer_fetch : require\nprecision mediump float;varying vec2 v;void main(){vec4 d=gl_LastFragData[0];gl_FragColor=vec4(v,0.,1.)*.5+d*.5;}")); quad(); } else printf("  no fbfetch ext\n"); }
 T0("advanced blend"){ const char*e=(const char*)glGetString(GL_EXTENSIONS); if(strstr(e,"GL_KHR_blend_equation_advanced")){ target(GL_RGBA,GL_UNSIGNED_BYTE,0); glEnable(GL_BLEND); glBlendEquation(0x9296); glUseProgram(prog("#extension GL_KHR_blend_equation_advanced : require\nprecision mediump float;varying vec2 v;void main(){gl_FragColor=vec4(v,0.,1.)*.5;}")); quad(); } else printf("  no advanced blend ext\n"); }
 return 0; }
