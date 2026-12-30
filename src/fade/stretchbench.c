// stretchbench <shader.glsl>: Android's and the new stretch shader on the real GPU: ms per full 720x1280 layer, largest pixel difference
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <time.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fadefast.h"
#include "stretchfast.h"
static double now(){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
#define W 720
#define H 1280
static unsigned char A[W*H*4],B[W*H*4],T[W*H*4];
static GLuint prog(const char*fs){ const char*vs="attribute vec2 p; varying mediump vec4 vcolor_S0; varying highp vec2 vTransformedCoords_2_S0; void main(){ gl_Position=vec4(p,0.0,1.0); vcolor_S0=vec4(1.0); vTransformedCoords_2_S0=vec2(p.x*360.0+360.0,p.y*640.0+640.0); }";
 GLuint P=glCreateProgram(); const char*s[2]={vs,fs}; for(int i=0;i<2;i++){ GLuint h=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER); glShaderSource(h,1,&s[i],0); glCompileShader(h); GLint ok; glGetShaderiv(h,GL_COMPILE_STATUS,&ok); if(!ok){char l[2000]; glGetShaderInfoLog(h,2000,0,l); printf("compile: %s\n",l); exit(1);} glAttachShader(P,h);} glBindAttribLocation(P,0,"p"); glLinkProgram(P); return P; }
static void draw(GLuint P,float ox,float oy,int n){ glUseProgram(P);
#define U(x,v) glUniform1f(glGetUniformLocation(P,x "_S1_c0"),v)
 float dx=W/(1+fabsf(ox)),dy=H/(1+fabsf(oy)); U("uStretchAffectedDistX",W); U("uStretchAffectedDistY",H); U("uDistanceStretchedX",dx); U("uDistanceStretchedY",dy); U("uInverseDistanceStretchedX",1.f/W); U("uInverseDistanceStretchedY",1.f/H);
 U("uDistDiffX",dx-W); U("uDistDiffY",dy-H); U("uOverscrollX",ox); U("uOverscrollY",oy); U("uScrollX",0); U("uScrollY",0); U("uviewportWidth",W); U("uviewportHeight",H); U("uInterpolationStrength",.7f);
 float m[]={1.f/W,0,0,0,1.f/H,0,0,0,1}; glUniformMatrix3fv(glGetUniformLocation(P,"umatrix_S1_c0_c0"),1,0,m); glUniform1i(glGetUniformLocation(P,"uTextureSampler_0_S1"),0);
 for(int i=0;i<n;i++) glDrawArrays(GL_TRIANGLE_STRIP,0,4); }
int main(int c,char**v){ static char src[20000]; FILE*f=fopen(v[1],"r"); fread(src,1,sizeof src-1,f);
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d,0,0); EGLint a[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RED_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE},n,ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE}; EGLConfig cfg; eglChooseConfig(d,a,&cfg,1,&n);
 EGLContext x=eglCreateContext(d,cfg,0,ca); if(!eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,x)){printf("egl %x\n",eglGetError());return 1;} printf("%s\n",glGetString(GL_RENDERER));
 GLuint t[2],fb; glGenTextures(2,t); for(int i=0;i<W*H;i++){ int X=i%W,Y=i/W; T[i*4]=X*255/W; T[i*4+1]=((X/3+Y/3)&1)*255; T[i*4+2]=(Y%24<2)*255; T[i*4+3]=255; }
 for(int i=0;i<2;i++){ glBindTexture(GL_TEXTURE_2D,t[i]); glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,W,H,0,GL_RGBA,GL_UNSIGNED_BYTE,i?T:0); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE); }
 glGenFramebuffers(1,&fb); glBindFramebuffer(GL_FRAMEBUFFER,fb); glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t[0],0); glViewport(0,0,W,H);
 float q[]={-1,-1,1,-1,-1,1,1,1}; glVertexAttribPointer(0,2,GL_FLOAT,0,0,q); glEnableVertexAttribArray(0);
 float O[][2]={{0,.001},{0,.02},{0,.1},{0,.3},{0,-.02},{0,-.1},{0,-.3},{.1,0},{-.1,0},{.05,-.05}}; const int NO=10;
 char*nw=stretch_fast(src); if(!nw){printf("no match\n");return 1;} if(c>2)puts(nw);
 const char*pl="precision mediump float; uniform sampler2D uTextureSampler_0_S1; uniform highp mat3 umatrix_S1_c0_c0; varying highp vec2 vTransformedCoords_2_S0; void main(){ gl_FragColor=texture2D(uTextureSampler_0_S1,(umatrix_S1_c0_c0*vec3(vTransformedCoords_2_S0,1.0)).xy,-0.475); }";
 GLuint P[3]={prog(src),prog(nw),prog(pl)}; const char*N[]={"Android's","new","plain copy (floor)"};
 for(int k=0;k<3;k++){ double S=0; int w=0; long cnt=0,sum=0; for(int o=0;o<NO;o++){
   if(k<2){ for(int i=0;i<2;i++){ glClear(GL_COLOR_BUFFER_BIT); draw(P[i?k:0],O[o][0],O[o][1],1); glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,i?B:A);} for(int i=0;i<W*H*4;i++){int z=abs(A[i]-B[i]); if(z>w)w=z; cnt+=z>2; sum+=z;} }
   glClear(GL_COLOR_BUFFER_BIT); glFinish(); double s=now(); glClear(GL_COLOR_BUFFER_BIT); draw(P[k],O[o][0],O[o][1],4); glFinish(); S+=(now()-s)/4; struct timespec z={0,60000000}; nanosleep(&z,0); }
  printf("%-20s %5.2f ms per full screen, max difference %d, values off by more than 2: %.4f %%, mean %.5f\n",N[k],S/NO,w,cnt*100./(NO*W*H*4.),sum/(double)(NO*W*H*4.)); }
{ glClear(GL_COLOR_BUFFER_BIT); draw(P[2],0,0,1); glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,A); long n=0,m=0; glClear(GL_COLOR_BUFFER_BIT); draw(P[1],0,.1,1); glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,B); for(int i=0;i<W*H*4;i++){ n+=abs(A[i]-T[i])>2; m+=abs(A[i]-B[i])>2; } printf("sanity: copy differs from input in %ld values, stretched differs from copy in %ld of %d\n",n,m,W*H*4); }
 printf("gl error %x\n",glGetError()); return 0; }
