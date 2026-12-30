// j3gps: runs Samsung's 32-bit GPS programs of the J3 in a private 32-bit root (/vendor/gps32). Started by init when vendor.j3.gps is set.
//   j3gps check    looks only, switches nothing
//   j3gps driver   stage 1: writes j3_gnss.on=1; the kernel driver sets the GNSS memory window in the PMU, the GNSS core stays off
//   j3gps gpsd     stage 2: + Samsung's gpsd (loads the firmware and starts the GNSS core)
//   j3gps run      stage 3: + gpsfwd, the link to Android's location service
// Option: -r <root>, -t (emulator test: no driver needed)
// When one program ends, all are stopped and the GNSS core is put into reset. Nothing here touches EFS, the modem or any partition.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/system_properties.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
int __icu4x_bionic_is_white_space(unsigned c) { return c == 32 || (c >= 9 && c <= 13); } // wanted by bionic's static libc.a
#define GNSS_IOCTL_RESET _IO('K', 0)
#define PARAM "/sys/module/j3_gnss/parameters/on"
#define DATA "/data/vendor/gps"
enum { SYSTEM = 1000, GPS = 1021 };
static const char *root = "/vendor/gps32"; static int testing, klog = -1;
static void say(const char *f, ...) {
    char b[400]; int n = snprintf(b, sizeof b, "<5>j3gps: "); va_list a; va_start(a, f); int m = vsnprintf(b + n, sizeof b - n - 1, f, a); va_end(a);
    n += m < 0 ? 0 : m; if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n++] = '\n'; if (klog >= 0) (void)!write(klog, b, n);
    (void)!write(1, b + 3, n - 3);
}
static void state(const char *s) { __system_property_set("vendor.j3.gps.state", s); }
__attribute__((noreturn)) static void die(const char *f, ...) { char b[300]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); say("STOP: %s", b); state("refused"); exit(1); }
static char *P(const char *rel) { static char b[8][512]; static int i; i = (i + 1) & 7; snprintf(b[i], 512, "%s%s", root, rel); return b[i]; }
static int rd(const char *p, char *b, int n) { int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) return -1; int r = read(f, b, n - 1); close(f); b[r < 0 ? 0 : r] = 0; return r; }
static void mnt(const char *s, const char *d, const char *t, unsigned long fl, const char *o) { if (mount(s, d, t, fl, o)) die("mount %s: %s", d, strerror(errno)); }
static void node(const char *rel, int mode, int maj, int min, int uid, int gid) { char *p = P(rel); if (mknod(p, S_IFCHR | mode, makedev(maj, min)) || chown(p, uid, gid) || chmod(p, mode)) die("mknod %s: %s", rel, strerror(errno)); }
static void bindf(const char *src, const char *rel, int dir) {
    char r[512], *p = P(rel); if (!realpath(src, r)) { say("no %s", src); return; }
    if (dir) mkdir(p, 0755); else { int f = open(p, O_CREAT | O_WRONLY | O_CLOEXEC, 0644); if (f >= 0) close(f); }
    mnt(r, p, 0, MS_BIND, 0);
}
static pid_t run(char *const *av, const gid_t *g, int ng, int wakecap) {
    pid_t p = fork(); if (p < 0) die("fork"); if (p) return p;
    char *ev[] = {"PATH=/system/bin", "ANDROID_ROOT=/system", "ANDROID_DATA=/data", "TMPDIR=/data", wakecap ? "LD_PRELOAD=/vendor/lib/libgpsguard.so" : 0, 0}; unsigned c = wakecap ? 1u << (36 - 32) : 0;
    setsid(); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
    if (chroot(root) || chdir("/")) die("chroot: %s", strerror(errno));
    prctl(PR_SET_KEEPCAPS, 1); if (setgroups(ng, g) || setresgid(GPS, GPS, GPS) || setresuid(GPS, GPS, GPS)) die("user gps: %s", strerror(errno));
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0}; struct __user_cap_data_struct d[2] = {{0, 0, 0}, {c, c, c}};
    if (syscall(SYS_capset, &h, d)) die("capset: %s", strerror(errno));
    if (c) prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, 36, 0, 0);
    prctl(PR_SET_PDEATHSIG, SIGKILL); umask(0007); execve(av[0], av, ev); die("%s: %s", av[0], strerror(errno));
}
static volatile sig_atomic_t quit; static void onsig(int s) { quit = s; }
int main(int ac, char **av) {
    char b[256]; int o, stage, maj = 0, min = 0, st;
    klog = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); umask(0);
    while ((o = getopt(ac, av, "r:t")) != -1) if (o == 'r') root = optarg; else if (o == 't') testing = 1; else return 2;
    const char *m = optind + 1 == ac ? av[optind] : ""; stage = !strcmp(m, "check") ? 0 : !strcmp(m, "driver") ? 1 : !strcmp(m, "gpsd") ? 2 : !strcmp(m, "run") ? 3 : -1;
    if (stage < 0) { say("usage: j3gps [-r root] [-t] check|driver|gpsd|run"); return 2; }
    if (getuid()) die("must run as root");
    struct sockaddr_un u = {.sun_family = AF_UNIX}; memcpy(u.sun_path + 1, "j3gps", 5); int lk = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); // goes away with the process
    if (bind(lk, (void *)&u, offsetof(struct sockaddr_un, sun_path) + 6)) { say("already running"); return 1; }
    int drv = rd(PARAM, b, sizeof b); char on = drv > 0 ? b[0] : '-';
    if (access(P("/vendor/bin/hw/gpsd"), X_OK) || access(P("/vendor/lib/hw/gps.default.so"), R_OK) || access(P("/vendor/lib/libgpsguard.so"), R_OK)) die("no 32-bit root in %s", root);
    if (drv <= 0 && !testing) die("this kernel has no j3_gnss driver");
    say("%s: driver switch is %c", m, on);
    if (!stage) { state("checked"); return 0; }
    if (!testing) {
        if (on != 'Y') {
            say("switching the driver on"); int f = open(PARAM, O_WRONLY | O_CLOEXEC); if (f < 0 || write(f, "1", 1) != 1) die("driver: %s", strerror(errno)); close(f);
        }
        for (int i = 0; i < 20 && (o = rd("/sys/class/misc/gnss_ipc/dev", b, sizeof b)) <= 0; i++) usleep(100000);
        if (o <= 0 || sscanf(b, "%d:%d", &maj, &min) != 2) die("the driver made no gnss_ipc device, see dmesg");
        say("driver ready, device %d:%d", maj, min);
    }
    if (stage == 1) { state("driver"); return 0; }
    if (unshare(CLONE_NEWNS)) die("unshare: %s", strerror(errno));
    mnt("none", "/", 0, MS_REC | MS_PRIVATE, 0);
    mnt("tmpfs", P("/dev"), "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=0755,size=1m");
    node("/dev/null", 0666, 1, 3, 0, 0); node("/dev/zero", 0666, 1, 5, 0, 0); node("/dev/random", 0666, 1, 8, 0, 0); node("/dev/urandom", 0666, 1, 9, 0, 0);
    if (maj) node("/dev/gnss_ipc", 0660, maj, min, SYSTEM, SYSTEM);
    mkdir(P("/dev/socket"), 0755); bindf("/dev/__properties__", "/dev/__properties__", 1); bindf("/dev/socket/property_service", "/dev/socket/property_service", 0); bindf("/dev/socket/logdw", "/dev/socket/logdw", 0);
    // what gpsd keeps (satellite data) stays in /data/vendor/gps, as in the stock system
    mnt("tmpfs", P("/data"), "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0771,uid=1000,gid=1000,size=16m"); mkdir(P("/data/vendor"), 0771); mkdir(P("/data/system"), 0771);
    mkdir(P("/data/system/gps"), 0771); chown(P("/data/system/gps"), GPS, SYSTEM); mkdir(P(DATA), 0771); chown(P(DATA), GPS, SYSTEM);
    if (!testing) {
        mkdir("/data/vendor", 0771); if (mkdir(DATA, 0771) && errno != EEXIST) die(DATA ": %s", strerror(errno));
        chown(DATA, GPS, SYSTEM); chmod(DATA, 0771); mnt(DATA, P(DATA), 0, MS_BIND, 0);
    }
    mkdir(P(DATA "/sgee"), 0771); chown(P(DATA "/sgee"), GPS, SYSTEM);
    for (const char *const *f = (const char *const[]){"gps_started", "glonass_started", "beidou_started", "smd_started", "sv_cno.info", 0}; *f; f++) { snprintf(b, sizeof b, DATA "/%s", *f); unlink(P(b)); }
    mnt("proc", P("/proc"), "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0); mnt("/sys", P("/sys"), 0, MS_BIND | MS_REC, 0);
    struct sigaction sa = {.sa_handler = onsig}; sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0); prctl(PR_SET_CHILD_SUBREAPER, 1);
    static char *const gpsd[] = {"/vendor/bin/hw/gpsd", "-c", "/vendor/etc/gnss/gps.cfg", 0}, *const fwd[] = {"/vendor/bin/gpsfwd", 0};
    static const gid_t gd[] = {SYSTEM, 3003, 3004, 3010}, gf[] = {SYSTEM};
    pid_t d = run(gpsd, gd, 4, 1), f = -1; say("gpsd started, pid %d", d);
    if (stage == 3) { f = run(fwd, gf, 1, 0); say("gpsfwd started, pid %d", f); }
    state(stage == 3 ? "running" : "gpsd");
    while (!quit) {
        pid_t p = waitpid(-1, &st, 0); if (p < 0) { if (errno == EINTR) continue; break; }
        say("%s (pid %d) ended: %s %d", p == d ? "gpsd" : p == f ? "gpsfwd" : "a program", p, WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
        if (p == d || p == f) { if (p == d) d = -1; else f = -1; break; }
    }
    if (f > 0) { kill(f, SIGTERM); } if (d > 0) kill(d, SIGTERM);
    for (int i = 0; i < 20; i++) { while (waitpid(-1, &st, WNOHANG) > 0) {} if ((f <= 0 || kill(f, 0)) && (d <= 0 || kill(d, 0))) break; usleep(100000); if (i == 15) { if (f > 0) kill(f, SIGKILL); if (d > 0) kill(d, SIGKILL); } }
    if (maj) { int g = open(P("/dev/gnss_ipc"), O_RDWR | O_CLOEXEC); say("GNSS core into reset: %s", g < 0 || ioctl(g, GNSS_IOCTL_RESET, 0) ? strerror(errno) : "ok"); }
    state("stopped"); say("stopped"); return 0;
}
