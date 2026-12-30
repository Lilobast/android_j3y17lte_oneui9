// eglpre: what zygote's driver preload would do with Mesa. eglGetDisplay must open no file and start no thread, or zygote aborts when it forks an app.
#include <dlfcn.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
static int ls(const char*t,const char*d,int show){ DIR*D=opendir(d); struct dirent*e; int n=0; char p[300],l[300]; while((e=readdir(D))) if(e->d_name[0]!='.'){ n++; if(show){ snprintf(p,300,"%s/%s",d,e->d_name); int k=readlink(p,l,299); l[k>0?k:0]=0; printf("  %s %s %s\n",t,e->d_name,l);} } closedir(D); return n; }
static void mem(const char*t){ char b[256]; FILE*f=fopen("/proc/self/smaps_rollup","r"); printf("%s:",t); while(f&&fgets(b,256,f)) if(!strncmp(b,"Private_Dirty",13)||!strncmp(b,"Rss",3)||!strncmp(b,"Private_Clean",13)){ b[strcspn(b,"\n")]=0; printf(" %s",b);} printf("\n"); if(f)fclose(f); }
int main(int c,char**v){ const char*lib=c>1?v[1]:"libEGL.so"; mem("before"); int f0=ls("",  "/proc/self/fd",0),t0=ls("","/proc/self/task",0);
 void*h=dlopen(lib,RTLD_NOW); if(!h){printf("dlopen %s\n",dlerror());return 1;} void*(*g)(void*)=dlsym(h,"eglGetDisplay"); void*d=g(0);
 int f1=ls("fd","/proc/self/fd",1),t1=ls("","/proc/self/task",0); mem("after"); printf("EGLPRE %s display %p, files %d -> %d, threads %d -> %d: %s\n",lib,d,f0,f1,t0,t1,f0==f1&&t0==t1?"SAFE":"NOT SAFE"); return 0; }
