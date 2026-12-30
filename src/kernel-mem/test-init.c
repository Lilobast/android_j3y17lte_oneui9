// first process of the emulator test: prints the memory size, fills most of the memory with a pattern, checks it, powers off. No libc.
typedef unsigned long u; 
static long sc(long n,long a,long b,long c,long d,long e,long f){register long x8 __asm__("x8")=n,x0 __asm__("x0")=a,x1 __asm__("x1")=b,x2 __asm__("x2")=c,x3 __asm__("x3")=d,x4 __asm__("x4")=e,x5 __asm__("x5")=f;__asm__ volatile("svc 0":"+r"(x0):"r"(x8),"r"(x1),"r"(x2),"r"(x3),"r"(x4),"r"(x5):"memory","cc");return x0;}
static u len(const char*s){u n=0;while(s[n])n++;return n;}
static void p(const char*s){sc(64,1,(long)s,len(s),0,0,0);}
static void num(u v){char b[24];int i=23;b[i]=0;do b[--i]='0'+v%10;while(v/=10);p(b+i);}
static char buf[4096];
static u info(const char*k){long f=sc(56,-100,(long)"/proc/meminfo",0,0,0,0);long r=sc(63,f,(long)buf,4095,0,0,0);sc(57,f,0,0,0,0,0);buf[r>0?r:0]=0;for(char*c=buf;*c;c++){u i=0;while(k[i]&&c[i]==k[i])i++;if(!k[i]){c+=i;while(*c==' ')c++;u v=0;while(*c>='0'&&*c<='9')v=v*10+*c++-'0';return v;}while(*c&&*c!='\n')c++;if(!*c)break;}return 0;}
void _start(void){
  sc(40,(long)"proc",(long)"/proc",(long)"proc",0,0,0); u t=info("MemTotal:"),a=info("MemAvailable:"); p("T total ");num(t);p(" kB, available ");num(a);p(" kB\n");
  u mb=(a>>10)-60,w=mb<<17,bad=0; u*m=(u*)sc(222,0,mb<<20,3,0x22,-1,0); if((long)m<0&&(long)m>-4096){p("T no memory\n");goto off;}
  for(u i=0;i<w;i+=8)m[i]=i*0x9E3779B97F4A7C15UL; for(u i=0;i<w;i+=8)if(m[i]!=i*0x9E3779B97F4A7C15UL)bad++;
  p("T filled and checked ");num(mb);p(" MB, wrong: ");num(bad);p("\n");
off: p("T END\n"); sc(142,0xfee1dead,672274793,0x4321fedc,0,0,0); for(;;);
}
