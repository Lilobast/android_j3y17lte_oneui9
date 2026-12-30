// First process of the zip test (s2-ziptest.sh): TWRP's 32-bit programs need /proc before they can start
static long sc(long n,long a,long b,long c,long d,long e){register long x8 asm("x8")=n,x0 asm("x0")=a,x1 asm("x1")=b,x2 asm("x2")=c,x3 asm("x3")=d,x4 asm("x4")=e;asm volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4):"memory");return x0;}
void _start(void){static char*v[]={"/sbin/sh","/init.sh",0},*e[]={"PATH=/sbin:/system/bin","LD_LIBRARY_PATH=/sbin",0};
sc(40,(long)"proc",(long)"/proc",(long)"proc",0,0);sc(40,(long)"dev",(long)"/dev",(long)"devtmpfs",0,0);
{long f=sc(56,-100,(long)"/dev/ttyAMA0",2,0,0);for(int i=0;i<3;i++)if(f!=i)sc(24,f,i,0,0,0);}
sc(221,(long)v[0],(long)v,(long)e,0,0);sc(93,9,0,0,0,0);}
