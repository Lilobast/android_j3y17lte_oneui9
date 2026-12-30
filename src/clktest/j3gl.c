// j3gl <seconds>: draws the same heavy pictures again and again (textures, blending, sin/noise shader, big blur-like sampling) and compares every pixel with the first result.
// The GPU is deterministic for the same commands, so any difference is a calculation error. exit 1 on errors
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
enum{W=720,H=1280,N=4};
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static GLuint sh(GLenum t,const char*s){ GLuint x=glCreateShader(t); glShaderSource(x,1,&s,0); glCompileShader(x); GLint ok; glGetShaderiv(x,GL_COMPILE_STATUS,&ok); if(!ok){char b[900];glGetShaderInfoLog(x,900,0,b);printf("compile: %s\n",b);exit(2);} return x; }
static GLuint prog(const char*fs){ GLuint p=glCreateProgram(); glAttachShader(p,sh(GL_VERTEX_SHADER,"attribute vec2 a;varying vec2 v;void main(){v=a*.5+.5;gl_Position=vec4(a,0.,1.);}")); glAttachShader(p,sh(GL_FRAGMENT_SHADER,fs)); glBindAttribLocation(p,0,"a"); glLinkProgram(p); return p; }
int main(int c,char**v){ int sec=c>1?atoi(v[1]):20; EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d,0,0); EGLint a[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE},n; EGLConfig cfg; eglChooseConfig(d,a,&cfg,1,&n);
 EGLint pb[]={EGL_WIDTH,64,EGL_HEIGHT,64,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE}; EGLSurface s=eglCreatePbufferSurface(d,cfg,pb); EGLContext x=eglCreateContext(d,cfg,0,ca); if(!eglMakeCurrent(d,s,s,x)){printf("egl fail %x\n",eglGetError());return 2;}
 printf("%s\n",glGetString(GL_RENDERER)); static const float Q[]={-1,-1,1,-1,-1,1,1,1}; glEnableVertexAttribArray(0); glVertexAttribPointer(0,2,GL_FLOAT,0,0,Q);
 GLuint p[N]; p[0]=prog("precision highp float;varying vec2 v;void main(){vec2 z=v*3.-1.5;float k=0.;for(int i=0;i<24;i++){z=vec2(z.x*z.x-z.y*z.y,2.*z.x*z.y)+vec2(-.7,.27);k+=exp(-dot(z,z));z=clamp(z,-2.,2.);}gl_FragColor=vec4(fract(k),fract(k*7.),fract(k*31.),1.);}");
 p[1]=prog("precision highp float;varying vec2 v;uniform sampler2D t;void main(){vec4 s=vec4(0.);for(int i=0;i<12;i++){float q=float(i)*.0037;s+=texture2D(t,v+vec2(q,-q*.6));s+=texture2D(t,v-vec2(q*.7,q));}gl_FragColor=s/24.;}");
 p[2]=prog("precision highp float;varying vec2 v;uniform sampler2D t;void main(){vec3 c=texture2D(t,v.yx).rgb;gl_FragColor=vec4(sqrt(c)*sin(v.x*90.+c.g*6.)*.5+.5,.5);}"); p[3]=prog("precision mediump float;varying vec2 v;uniform sampler2D t;void main(){gl_FragColor=texture2D(t,v*vec2(3.,5.))*.5;}");
 GLuint tx[2],fb[2]; glGenTextures(2,tx); glGenFramebuffers(2,fb); for(int i=0;i<2;i++){ glBindTexture(GL_TEXTURE_2D,tx[i]); glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,0); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE); glBindFramebuffer(GL_FRAMEBUFFER,fb[i]); glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tx[i],0); }
 glViewport(0,0,W,H); unsigned*ref=malloc(W*H*4),*got=malloc(W*H*4); long bad=0,fr=0; double t0=now(),g=0;
 while(now()-t0<sec || fr<2){ double b=now(); glDisable(GL_BLEND); glBindFramebuffer(GL_FRAMEBUFFER,fb[0]); glUseProgram(p[0]); glDrawArrays(GL_TRIANGLE_STRIP,0,4);
  for(int i=0;i<6;i++){ glBindFramebuffer(GL_FRAMEBUFFER,fb[1-(i&1)]); glBindTexture(GL_TEXTURE_2D,tx[i&1]); glUseProgram(p[1+(i%3==2)]); glDrawArrays(GL_TRIANGLE_STRIP,0,4); }
  glBindFramebuffer(GL_FRAMEBUFFER,fb[1]); glBindTexture(GL_TEXTURE_2D,tx[0]); glEnable(GL_BLEND); glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA); glUseProgram(p[3]); for(int i=0;i<8;i++) glDrawArrays(GL_TRIANGLE_STRIP,0,4);
  glFinish(); g+=now()-b; unsigned*o=fr?got:ref; glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,o); if(!fr){ int k=0; for(int i=1;i<W*H;i++) k+=ref[i]!=ref[i-1]; if(k<1000||glGetError()){ printf("no real picture (%d)\n",k); return 2; } }
  else if(memcmp(ref,got,W*H*4)){ long k=0; for(int i=0;i<W*H;i++) k+=ref[i]!=got[i]; bad++; if(bad<8) printf("ERROR frame %ld: %ld pixels wrong\n",fr,k); } fr++; }
 printf("j3gl: %ld frames, %.1f ms each, wrong frames %ld\n",fr,g*1000/fr,bad); return bad?1:0; }
