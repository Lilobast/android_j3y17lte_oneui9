// fadebench <shader.glsl>: old and new fade shader on the real GPU: time per full 720x1280 layer, and the largest pixel difference
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <time.h>
#include <math.h>
#include "fadefast.h"
static double now(){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
#define W 720
#define H 1280
static unsigned char A[W*H*4],B[W*H*4];
static GLuint prog(const char*fs){ const char*vs="attribute vec2 p; varying mediump vec4 vcolor_S0; varying highp vec2 vTransformedCoords_3_S0; void main(){ gl_Position=vec4(p,0.0,1.0); vcolor_S0=vec4(1.0); vTransformedCoords_3_S0=vec2(p.x*360.0+360.0,p.y*0.5+0.5); }";
 GLuint P=glCreateProgram(); const char*s[2]={vs,fs}; for(int i=0;i<2;i++){ GLuint h=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER); glShaderSource(h,1,&s[i],0); glCompileShader(h); GLint ok; glGetShaderiv(h,GL_COMPILE_STATUS,&ok); if(!ok){char l[2000]; glGetShaderInfoLog(h,2000,0,l); printf("compile: %s\n",l); exit(1);} glAttachShader(P,h);} glBindAttribLocation(P,0,"p"); glLinkProgram(P); return P; }
static void draw(GLuint P,const float*e,float dith,int n){ glUseProgram(P); 
#define U(x) glGetUniformLocation(P,x "_S1_c0_c0")
 glUniform2f(U("uresolution"),1,1); glUniform4f(U("ucolor"),.95,.95,.96,1); glUniform1f(U("ustartAlpha"),.04); glUniform4fv(U("ueasing"),1,e); glUniform1f(U("uditherStrength"),dith); glUniform1i(U("ucustomXfer"),1);
 for(int i=0;i<n;i++) glDrawArrays(GL_TRIANGLE_STRIP,0,4); }
static void bl(int on){ if(on)glEnable(GL_BLEND); else glDisable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA); }
int main(int c,char**v){ static char src[20000]; FILE*f=fopen(v[1],"r"); fread(src,1,sizeof src-1,f);
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d,0,0); EGLint a[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE},n,ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE}; EGLConfig cfg; eglChooseConfig(d,a,&cfg,1,&n);
 EGLContext x=eglCreateContext(d,cfg,0,ca); if(!eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,x)){printf("egl %x\n",eglGetError());return 1;} printf("%s\n",glGetString(GL_RENDERER));
 GLuint t,fb; glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t); glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,0); glGenFramebuffers(1,&fb); glBindFramebuffer(GL_FRAMEBUFFER,fb); glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0); printf("fb %x\n",glCheckFramebufferStatus(GL_FRAMEBUFFER)); glViewport(0,0,W,H);
 float q[]={-1,-1,1,-1,-1,1,1,1}; glVertexAttribPointer(0,2,GL_FLOAT,0,0,q); glEnableVertexAttribArray(0);
 float E[][4]={{.38,0,.54,1},{.62,0,.74,1},{.42,0,.58,1},{.7,0,.8,1},{.8,0,.35,1},{.46,0,.58,1},{.35,0,.6,1},{.35,0,.4,1}};
 struct{const char*n;int s,z;} K[]={{"Samsung's",0,0},{"short curve",2,0},{"short curve + GPU blending",2,2},{"GPU blending only",0,2}}; GLuint P[4];
 for(int k=0;k<4;k++){ char*r=K[k].s?fade_fast(src,K[k].s,0):strdup(src); if(r&&K[k].z==2) r=fade_hwblend(r); if(!r){printf("no match\n");return 1;} P[k]=prog(r); if(c>2&&k==3) puts(r); }
 for(int k=0;k<4;k++){ int worst=0,wd=0; long sum=0; double T=0,Tm=0; for(int e=0;e<8;e++){
   for(int pass=0;pass<2;pass++){ float dith=pass?3:0; for(int w=0;w<2;w++){ glClearColor(.1,.3,.6,1); glClear(GL_COLOR_BUFFER_BIT); bl(w&&K[k].z==2); draw(P[w?k:0],E[e],dith,1); glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,w?B:A);} int m=0; for(int i=0;i<W*H*4;i++){int z=abs(A[i]-B[i]); if(z>m)m=z; if(!pass)sum+=z;} if(pass){if(m>wd)wd=m;} else if(m>worst)worst=m; }
   glClear(GL_COLOR_BUFFER_BIT); glFinish(); bl(K[k].z==2); double s=now(); glClear(GL_COLOR_BUFFER_BIT); draw(P[k],E[e],3,4); glFinish(); double u=(now()-s)/4; T+=u; if(u>Tm)Tm=u; }
  printf("%-24s %6.1f ms per full screen (slowest curve %.1f), max difference without noise %d, with noise %d, mean %.5f\n",K[k].n,T/8,Tm,worst,wd,sum/(8.0*W*H*4)); }
 printf("gl error %x\n",glGetError()); return 0; }
