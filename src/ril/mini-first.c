// first process of the small emulator test: mounts /proc, /sys and /dev (Android 11's linker aborts without /proc/self/exe), then starts /init.sh
static long sc(long n, long a, long b, long c, long d, long e) {
    register long x8 asm("x8") = n, x0 asm("x0") = a, x1 asm("x1") = b, x2 asm("x2") = c, x3 asm("x3") = d, x4 asm("x4") = e;
    asm volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory", "cc");
    return x0;
}
#define M(s, d, t) sc(40, (long)s, (long)d, (long)t, 0, 0)
void _start(void) {
    char* av[] = {"/system/bin/sh", "/init.sh", 0};
    char* ev[] = {"PATH=/vendor/bin:/system/bin", 0};
    M("proc", "/proc", "proc"); M("sysfs", "/sys", "sysfs"); M("dev", "/dev", "devtmpfs");
    sc(221, (long)"/system/bin/sh", (long)av, (long)ev, 0, 0);
    sc(93, 1, 0, 0, 0, 0);
    for (;;) ;
}
