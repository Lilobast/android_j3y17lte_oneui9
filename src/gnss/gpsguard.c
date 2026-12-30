// libgpsguard.so: preloaded into gpsd only. Prints every GNSS driver call and answers the two "sensor" calls (0x4b05 pin, 0x4b07 supply of a
// motion sensor next to the GNSS chip, not needed for positions) itself: the kernel driver reads the user pointer of 0x4b07 directly, which crashes
// a 4.19 kernel with SW_TTBR0_PAN (kernel fix: 0002-*.patch).
#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
static const char *names[] = {"RESET", "LOAD_FIRMWARE", "REQ_FAULT_INFO", "REQ_BCMD", "READ_FIRMWARE", "SENSOR_PIN", "TCXO_MODE", "SENSOR_POWER", "RELEASE"};
__attribute__((constructor)) static void hello(void) { dprintf(2, "gpsguard: active in pid %d\n", getpid()); }
__attribute__((visibility("default"))) int ioctl(int fd, int cmd, ...) {
    static int (*real)(int, int, ...); static int count; va_list a; va_start(a, cmd); void *p = va_arg(a, void *); va_end(a);
    if (!real) real = (int (*)(int, int, ...))dlsym(RTLD_NEXT, "ioctl");
    if ((cmd & 0xffffff00) != 0x4b00 || (cmd & 0xff) > 8) return real(fd, cmd, p);
    int n = cmd & 0xff, r, e; if (n == 5 || n == 7) { r = -1; e = ENODEV; } else { r = real(fd, cmd, p); e = errno; }
    struct timespec t; clock_gettime(CLOCK_BOOTTIME, &t);
    if (count++ < 200) dprintf(2, "gpsguard: %ld.%03ld %s: %d%s%d\n", (long)t.tv_sec, t.tv_nsec / 1000000, names[n], r, r < 0 ? " errno " : " ok ", r < 0 ? e : 0);
    errno = e; return r;
}
