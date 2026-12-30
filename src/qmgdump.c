/* decode frame n of a Samsung .qmg animation at w x h (RGB565) and write the raw pixels to stdout */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c,char**v){ if(c<5) return 2; int w=atoi(v[2]),h=atoi(v[3]),n=atoi(v[4]);
 void*l=dlopen("/system/lib64/libQmageDecoder.so",RTLD_NOW); if(!l){fprintf(stderr,"%s\n",dlerror());return 1;}
 void*(*mk)(void*,int,int)=dlsym(l,"QmageDecCreateAniInfo"); int(*dec)(void*,void*,int,int)=dlsym(l,"QmageDecodeAniScaledFrame"); if(!mk||!dec) return 1;
 FILE*f=fopen(v[1],"rb"); if(!f) return 1; fseek(f,0,SEEK_END); long s=ftell(f); rewind(f); char*b=malloc(s); if(fread(b,1,s,f)!=(size_t)s) return 1;
 char*o=calloc(1,(size_t)w*h*4+65536); void*a=mk(b,1,(int)s); if(!a){fprintf(stderr,"no info\n");return 1;}
 int r=0; for(int i=0;i<n;i++){ r=dec(a,o,w,h); if(r<0) break; } fprintf(stderr,"last result %d\n",r); fwrite(o,2,(size_t)w*h,stdout); return 0; }
