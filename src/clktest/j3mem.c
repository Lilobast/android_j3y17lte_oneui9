// j3mem <MB> <seconds> [threads]: memory stress with checking. Patterns are written, caches are far smaller than the area, then every word is checked.
// Tests data lines (random, checkerboard, walking bits, all lines switching), address lines (own address) and copies. Prints errors, MB/s; exit 1 on any error.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
static size_t per; static double until; static volatile uint64_t errs, bytes; static volatile int stop;
static double now(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+t.tv_nsec/1e9; }
static inline uint64_t mix(uint64_t x){ x^=x>>30; x*=0xbf58476d1ce4e5b9ull; x^=x>>27; x*=0x94d049bb133111ebull; return x^x>>31; }
static inline uint64_t pat(int k,uint64_t i,uint64_t s,uint64_t a){ switch(k){ case 0:return mix(i+s); case 1:return (i&1)?0xaaaaaaaaaaaaaaaaull:0x5555555555555555ull; case 2:return (i&1)?~0ull:0; case 3:return 1ull<<((i+s)&63); case 4:return ~(1ull<<((i+s)&63)); case 5:return a; default:return ((i>>1)&1)?0xffffffff00000000ull:0x00000000ffffffffull; } }
static void bad(int k,volatile uint64_t*p,uint64_t want,uint64_t got){ if(__sync_fetch_and_add(&errs,1)<12){ printf("ERROR pattern %d at %p want %016llx got %016llx again %016llx\n",k,(void*)p,(unsigned long long)want,(unsigned long long)got,(unsigned long long)*p); fflush(stdout);} }
static void* run(void*arg){ uint64_t*b=arg; size_t n=per/8,h=n/2; uint64_t s=(uintptr_t)b;
  for(int r=0; !stop && now()<until; r++){ int k=r%7; s=mix(s+r);
    for(size_t i=0;i<n;i++) b[i]=pat(k,i,s,(uintptr_t)&b[i]);
    for(size_t i=0;i<n;i++){ uint64_t w=pat(k,i,s,(uintptr_t)&b[i]),g=b[i]; if(g!=w) bad(k,&b[i],w,g); }
    if(k==0){ memcpy(b+h,b,h*8); for(size_t i=0;i<h;i++){ uint64_t w=pat(0,i,s,0),g=b[h+i]; if(g!=w) bad(8,&b[h+i],w,g); } __sync_fetch_and_add(&bytes,per*3/2); }
    __sync_fetch_and_add(&bytes,per*2); if(errs>1000) stop=1; }
  return 0; }
int main(int c,char**v){ setvbuf(stdout,0,_IOLBF,0); size_t mb=c>1?atoi(v[1]):400; int sec=c>2?atoi(v[2]):30,t=c>3?atoi(v[3]):4; pthread_t th[8]; if(t<1||t>8)t=4;
  per=(mb<<20)/t&~4095ul; double t0=now(); until=t0+sec; char*a=mmap(0,per*t,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_POPULATE,-1,0); if(a==MAP_FAILED){ puts("no memory"); return 2; }
  int lk=mlock(a,per*t); for(int i=0;i<t;i++) pthread_create(&th[i],0,run,a+per*i); for(int i=0;i<t;i++) pthread_join(th[i],0);
  double d=now()-t0; printf("j3mem: %zu MB%s, %d threads, %.0f s, %.0f MB/s checked, errors %llu\n",per*t>>20,lk?" (not locked)":"",t,d,bytes/1e6/d,(unsigned long long)errs); return errs?1:0; }
