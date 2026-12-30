// j3ril: starts Samsung's 32-bit modem programs (cbd, rild) of the J3 inside a private 32-bit root, by hand only.
//
//   j3ril check   everything up to the point where the modem would be started, then stop (starts nothing)
//   j3ril cbd     M1: boot the modem only
//   j3ril all     M2: cbd + rild (two of them on a phone with two SIM slots)
//   j3ril slots   only reads the number of SIM slots from EFS (read-only mount); exit code 2 = two slots, anything else = treat as one
// Options before the command: -r <root of the 32-bit runtime> (default /vendor/ril32), -t (emulator test: no modem needed)
//
// Rules this program keeps:
//  - EFS and CPEFS are never writable: the kernel must have the write guard, the partitions must report read-only, they
//    are mounted read-only without journal replay in a mount namespace nobody else sees, copied to RAM and unmounted
//    BEFORE any Samsung program runs. The programs only ever see the RAM copy, and their /dev has no EFS/CPEFS node.
//  - nv_data.bin must exist with the stock size, otherwise stop: cbd would silently create a blank one.
//  - When one program ends, all are stopped and the modem is switched off. Only when rild ended by itself all of it is started again, at most 3 times.
//  - No file contents are ever printed.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/capability.h>
#include <linux/fs.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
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
#include <grp.h>

// bionic's static libc.a wants this from a Rust library; only iswspace() uses it
int __icu4x_bionic_is_white_space(unsigned c) { return c == 32 || (c >= 9 && c <= 13); }

#define NV_SIZE 0x100000 /* stock boot log: NV m_off 0x4a00000 size 0x100000 */
#define COPY_MAX (48 << 20)
#define IOCTL_MODEM_OFF _IO('o', 0x20)
enum { RADIO = 1001, SYSTEM = 1000 };

static const char *root = "/vendor/ril32";
static int testing, klog = -1;
static long long copied;

static void say(const char *f, ...) {
    char b[512]; int n = snprintf(b, sizeof b, "<5>j3ril: ");
    va_list a; va_start(a, f); int m = vsnprintf(b + n, sizeof b - n - 1, f, a); va_end(a);
    n += m < 0 ? 0 : m; if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n++] = '\n'; if (klog >= 0) (void)!write(klog, b, n);
    (void)!write(1, b + 3, n - 3);
}
__attribute__((noreturn)) static void die(const char *f, ...) {
    char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    say("STOP: %s", b); __system_property_set("vendor.j3.ril.state", "refused"); exit(1);
}
static char *P(const char *rel) { static char b[8][512]; static int i; i = (i + 1) & 7; snprintf(b[i], 512, "%s%s", root, rel); return b[i]; }
static int rd(const char *p, char *b, int n) {
    int f = open(p, O_RDONLY | O_CLOEXEC); if (f < 0) return -1;
    int r = 0, k; while (r < n - 1 && (k = read(f, b + r, n - 1 - r)) > 0) r += k;
    close(f); b[r] = 0; return r;
}
static void mnt(const char *src, const char *dst, const char *type, unsigned long fl, const char *o) {
    if (mount(src, dst, type, fl, o)) die("mount %s: %s", dst, strerror(errno));
}

// ---- partitions, found by their GPT name in sysfs; exactly one of each
struct part { const char *name; char dev[32]; int maj, min; };
static void find(struct part *p) {
    DIR *d = opendir("/sys/class/block"); struct dirent *e; char f[300], b[1024], k[64]; int n = 0;
    if (!d) die("no /sys/class/block");
    snprintf(k, sizeof k, "\nPARTNAME=%s\n", p->name);
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(f, sizeof f, "/sys/class/block/%s/uevent", e->d_name);
        int r = rd(f, b, sizeof b - 1); if (r <= 0) continue;
        if (b[r - 1] != '\n') strcat(b, "\n");
        if (!strstr(b, k)) continue;
        n++; snprintf(p->dev, sizeof p->dev, "%s", e->d_name);
        if (sscanf(b, "MAJOR=%d\nMINOR=%d", &p->maj, &p->min) != 2) die("%s: no device number", p->name);
    }
    closedir(d);
    if (n != 1) die("%d partitions named %s", n, p->name);
}
// opens read-only, sets the read-only flag and checks it in two ways
static void guard(struct part *p, const char *node) {
    char f[128], b[16]; int on = 1, ro = 0, fd;
    unlink(node); if (mknod(node, S_IFBLK | 0400, makedev(p->maj, p->min))) die("mknod %s: %s", p->name, strerror(errno));
    if ((fd = open(node, O_RDONLY | O_CLOEXEC)) < 0) die("open %s: %s", p->name, strerror(errno));
    if (ioctl(fd, BLKROSET, &on)) die("%s: can't set read-only: %s", p->name, strerror(errno));
    if (ioctl(fd, BLKROGET, &ro) || !ro) die("%s is not read-only", p->name);
    close(fd); snprintf(f, sizeof f, "/sys/class/block/%s/ro", p->dev);
    if (rd(f, b, sizeof b) <= 0 || b[0] != '1') die("%s: sysfs says writable", p->name);
}

// ---- copy a small tree to RAM: folders and regular files only, owners and modes kept
static int copy(int s, int d, int depth) {
    DIR *D = fdopendir(s); struct dirent *e; struct stat st; char b[65536]; int files = 0;
    if (!D || depth > 12) die("copy: folder");
    while ((e = readdir(D))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "lost+found")) continue;
        if (fstatat(dirfd(D), e->d_name, &st, AT_SYMLINK_NOFOLLOW)) die("copy: stat: %s", strerror(errno));
        if (S_ISDIR(st.st_mode)) {
            int a = openat(dirfd(D), e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC), c;
            if (a < 0 || (mkdirat(d, e->d_name, 0700) && errno != EEXIST) || (c = openat(d, e->d_name, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) die("copy: folder: %s", strerror(errno));
            files += copy(a, c, depth + 1);
            if (fchown(c, st.st_uid, st.st_gid) || fchmod(c, st.st_mode & 0777)) die("copy: folder rights");
            close(c);
        } else if (S_ISREG(st.st_mode)) {
            if ((copied += st.st_size) > COPY_MAX) die("copy: more than %d MiB", COPY_MAX >> 20);
            int a = openat(dirfd(D), e->d_name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC), c = openat(d, e->d_name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
            if (a < 0 || c < 0) die("copy: file: %s", strerror(errno));
            long long t = 0; int r; while ((r = read(a, b, sizeof b)) > 0) { if (write(c, b, r) != r) die("copy: write: %s", strerror(errno)); t += r; }
            if (r < 0 || t != st.st_size) die("copy: read error, the original is damaged or in use");
            if (fchown(c, st.st_uid, st.st_gid) || fchmod(c, st.st_mode & 0777)) die("copy: file rights");
            close(a); close(c); files++;
        }
    }
    closedir(D); return files;
}
static void to_ram(struct part *p, const char *node, const char *src, const char *dst) {
    unsigned char sb[1024]; int fd = open(node, O_RDONLY | O_CLOEXEC);
    if (fd < 0 || pread(fd, sb, sizeof sb, 1024) != sizeof sb) die("%s: can't read", p->name);
    close(fd); if (sb[56] != 0x53 || sb[57] != 0xEF) die("%s: not ext4", p->name);
    if (sb[96] & 4) say("%s: the journal has changes that are not replayed (read-only); the copy can be slightly old", p->name);
    mnt(node, src, "ext4", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME, "noload");
    int s = open(src, O_RDONLY | O_DIRECTORY | O_CLOEXEC), d = open(dst, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (s < 0 || d < 0) die("%s: open", p->name);
    int n = copy(s, d, 0); close(d);
    if (umount2(src, 0)) die("%s: umount: %s", p->name, strerror(errno));
    say("%s: %d files copied to RAM, partition unmounted", p->name, n);
}
static void check_nv(void) {
    struct stat st; char *f = P("/efs/nv_data.bin"); unsigned char b[4096]; int fd, r, blank = 1;
    if (stat(f, &st)) die("EFS has no nv_data.bin; cbd would create a blank one");
    if (st.st_size != NV_SIZE) die("nv_data.bin has %lld bytes, expected %d", (long long)st.st_size, NV_SIZE);
    fd = open(f, O_RDONLY | O_CLOEXEC);
    while ((r = read(fd, b, sizeof b)) > 0) for (int i = 0; i < r && blank; i++) if (b[i] != 0 && b[i] != 0xff) blank = 0;
    close(fd); if (blank && !testing) die("nv_data.bin is blank");
    say("nv_data.bin: size ok%s", blank ? " (blank test file)" : "");
}

// Samsung's rild writes ro.multisim.simslotcount to EFS. Only a clear 2 counts as two slots.
static int slots(const char *file) {
    char b[4096], *q; int r = rd(file, b + 1, sizeof b - 1); if (r <= 0) return 1; b[0] = '\n';
    q = strstr(b, "\nro.multisim.simslotcount=2"); return q && !strchr("0123456789", q[27] ? q[27] : ' ') ? 2 : 1;
}

// ---- private /dev: only what the two programs need
static void node(const char *rel, int type, int mode, int maj, int min, int uid, int gid) {
    char *p = P(rel); if (mknod(p, type | mode, makedev(maj, min)) || chown(p, uid, gid) || chmod(p, mode)) die("mknod %s: %s", rel, strerror(errno));
}
static int bindf(const char *src, const char *rel, int dir) {
    char r[512], *p = P(rel); if (!realpath(src, r)) return 0;
    if (dir) mkdir(p, 0755); else { int f = open(p, O_CREAT | O_WRONLY | O_CLOEXEC, 0644); if (f >= 0) close(f); }
    mnt(r, p, 0, MS_BIND, 0); return 1;
}
static int make_dev(struct part *radio) {
    char f[300], b[64]; int maj, min, n = 0; struct dirent *e; DIR *d;
    mnt("tmpfs", P("/dev"), "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=0755,size=1m");
    node("/dev/null", S_IFCHR, 0666, 1, 3, 0, 0); node("/dev/zero", S_IFCHR, 0666, 1, 5, 0, 0); node("/dev/kmsg", S_IFCHR, 0622, 1, 11, 0, 0);
    node("/dev/random", S_IFCHR, 0666, 1, 8, 0, 0); node("/dev/urandom", S_IFCHR, 0666, 1, 9, 0, 0); node("/dev/tun", S_IFCHR, 0660, 10, 200, SYSTEM, RADIO);
    if ((d = opendir("/sys/class/misc"))) {
        while ((e = readdir(d))) if (!strncmp(e->d_name, "umts_", 5) || !strcmp(e->d_name, "multipdp")) {
            snprintf(f, sizeof f, "/sys/class/misc/%s/dev", e->d_name);
            if (rd(f, b, sizeof b) <= 0 || sscanf(b, "%d:%d", &maj, &min) != 2) continue;
            snprintf(f, sizeof f, "/dev/%s", e->d_name); node(f, S_IFCHR, 0660, maj, min, SYSTEM, RADIO); n++;
        }
        closedir(d);
    }
    mkdir(P("/dev/block"), 0755); mkdir(P("/dev/block/platform"), 0755); mkdir(P("/dev/block/platform/13540000.dwmmc0"), 0755); mkdir(P("/dev/block/platform/13540000.dwmmc0/by-name"), 0755);
    node("/dev/block/platform/13540000.dwmmc0/by-name/RADIO", S_IFBLK, 0440, radio->maj, radio->min, 0, RADIO);
    if (symlink("/dev/block/platform/13540000.dwmmc0/by-name/RADIO", P("/dev/mbin0"))) die("mbin0");
    mkdir(P("/dev/socket"), 0755);
    for (const char *const *s = (const char *const[]){"binder", "hwbinder", "vndbinder", 0}; *s; s++) { char a[40], c[40]; snprintf(a, 40, "/dev/%s", *s); snprintf(c, 40, "/dev/%s", *s); if (!bindf(a, c, 0)) say("no %s", a); }
    if (!bindf("/dev/__properties__", "/dev/__properties__", 1)) say("no system properties");
    if (!bindf("/dev/socket/property_service", "/dev/socket/property_service", 0)) say("no property service");
    if (!bindf("/dev/socket/logdw", "/dev/socket/logdw", 0)) say("no log socket");
    return n;
}

// ---- programs
static void caps(unsigned long long c) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct d[2] = {{(unsigned)c, (unsigned)c, (unsigned)c}, {(unsigned)(c >> 32), (unsigned)(c >> 32), (unsigned)(c >> 32)}};
    if (syscall(SYS_capset, &h, d)) die("capset: %s", strerror(errno));
    for (int i = 0; i < 64; i++) if (c >> i & 1) prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, i, 0, 0);
}
static pid_t run(char *const *av, int uid, const gid_t *g, int ng, unsigned long long c, int sock) {
    pid_t p = fork(); if (p < 0) die("fork"); if (p) return p;
    static char se[64]; char *ev[12]; int n = 0;
    ev[n++] = "PATH=/vendor/bin:/system/bin"; ev[n++] = "ANDROID_ROOT=/system"; ev[n++] = "ANDROID_DATA=/data"; ev[n++] = "ANDROID_STORAGE=/storage"; ev[n++] = "TMPDIR=/data";
    if (testing) ev[n++] = "LD_DEBUG=0";
    if (sock >= 0) { snprintf(se, sizeof se, "ANDROID_SOCKET_sap_uim_socket1=%d", sock); ev[n++] = se; }
    ev[n] = 0;
    setsid(); prctl(PR_SET_PDEATHSIG, SIGKILL); signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL);
    if (chroot(root) || chdir("/")) die("chroot: %s", strerror(errno));
    if (setgroups(ng - 1, g + 1) || setresgid(g[0], g[0], g[0])) die("groups");
    if (uid) { prctl(PR_SET_KEEPCAPS, 1); if (setresuid(uid, uid, uid)) die("setuid"); caps(c); prctl(PR_SET_PDEATHSIG, SIGKILL); }
    execve(av[0], av, ev); die("%s: %s", av[0], strerror(errno)); return 0;
}
// every process inside our private root (cbd -d goes into the background, so its pid is not the one we started); returns how many named "name"
static int inside(const char *name, int sig) {
    char me[512], f[64], l[512], c[64]; struct dirent *e; DIR *d = opendir("/proc"); int n = 0;
    if (!d || !realpath(root, me)) return 0;
    while ((e = readdir(d))) {
        int pid = atoi(e->d_name); if (pid <= 1 || pid == getpid()) continue;
        snprintf(f, sizeof f, "/proc/%d/root", pid); int k = readlink(f, l, sizeof l - 1); if (k <= 0) continue; l[k] = 0; if (strcmp(l, me)) continue;
        snprintf(f, sizeof f, "/proc/%d/stat", pid); if (rd(f, c, sizeof c) > 0 && strstr(c, ") Z")) continue;
        snprintf(f, sizeof f, "/proc/%d/comm", pid); if (rd(f, c, sizeof c) <= 0) continue; c[strcspn(c, "\n")] = 0;
        if (name && strcmp(c, name)) continue;
        n++; if (sig) kill(pid, sig);
    }
    closedir(d); return n;
}
static volatile sig_atomic_t quit; static void onsig(int s) { quit = s; }

// rild's note that the modem got its region setup. Without it rild takes every start for the first one: setup, then a "silent reset" (rild ends on purpose).
// Its /data is in RAM here, so the note is kept in KEEP on the real /data.
#define NOTE "/data/misc/radio/preconfiged"
#define KEEP "/data/vendor/j3ril"
static void copy_note(const char *from, const char *to, int uid) {
    char t[512]; int f = open(from, O_RDONLY | O_CLOEXEC | O_NOFOLLOW); if (f < 0) return; ssize_t k = read(f, t, sizeof t); close(f); if (k < 0) return;
    int g = open(to, O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600); if (g < 0) { say("%s: %s", to, strerror(errno)); return; }
    if (write(g, t, k) != k || fchown(g, uid, uid) || fsync(g)) say("%s not complete", to); close(g); say("region note: %zd bytes to %s", k, to);
}
#define AGAIN 77 // rild ended by itself: start all of it again
static int once(int ac, char **av);
int main(int ac, char **av) {
    // each run is a child with its own mounts and RAM copies; they go away with it
    for (int i = 0;; i++) {
        pid_t p = fork(); int st = 0; if (p < 0) return 1; if (!p) { prctl(PR_SET_PDEATHSIG, SIGTERM); return once(ac, av); }
        struct sigaction sa = {.sa_handler = onsig}; sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0);
        while (waitpid(p, &st, 0) < 0 && errno == EINTR) if (quit) kill(p, SIGTERM);
        int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 1; if (rc != AGAIN || quit) return rc == AGAIN ? 0 : rc;
        if (i == 3) { klog = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); say("ended 4 times, giving up"); return 1; }
        sleep(2); char v[PROP_VALUE_MAX] = ""; __system_property_get("vendor.j3.radio", v); if (!strcmp(v, "on")) __system_property_set("ctl.start", "j3radio");
    }
}
static int once(int ac, char **av) {
    struct part efs = {.name = "EFS"}, cpefs = {.name = "CPEFS"}, radio = {.name = "RADIO"}; char b[4096]; int o, all, only_check;
    klog = open("/dev/kmsg", O_WRONLY | O_CLOEXEC); setvbuf(stdout, 0, _IONBF, 0); umask(0);
    while ((o = getopt(ac, av, "r:t")) != -1) if (o == 'r') root = optarg; else if (o == 't') testing = 1; else return 2;
    if (optind + 1 != ac) { say("usage: j3ril [-r root] [-t] check|cbd|all"); return 2; }
    all = !strcmp(av[optind], "all"); only_check = !strcmp(av[optind], "check"); int count = !strcmp(av[optind], "slots"); if (!all && !only_check && !count && strcmp(av[optind], "cbd")) return 2;
    if (getuid()) die("must run as root");
    // 1. the kernel: modem switched on by hand for this boot, and the write guard compiled in
    if (rd("/proc/cmdline", b, sizeof b) <= 0 || !strstr(b, "j3_modem=1")) { if (!testing) die("this boot has no j3_modem=1"); say("test: no j3_modem=1"); }
    if (rd("/sys/module/j3_modem/parameters/efs_guard", b, sizeof b) <= 0 || b[0] != 'Y') die("this kernel has no EFS write guard");
    // 2. a mount namespace of our own; nothing below is visible to the rest of the system
    if (unshare(CLONE_NEWNS)) die("unshare: %s", strerror(errno));
    mnt("none", "/", 0, MS_REC | MS_PRIVATE, 0);
    // one per boot at a time; the lock is an abstract socket, so it goes away with the process
    struct sockaddr_un u = {.sun_family = AF_UNIX}; memcpy(u.sun_path, "\0j3ril", 6); int lk = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (bind(lk, (void *)&u, sizeof(sa_family_t) + 6)) die("already running");
    if (count) {
        find(&efs); mnt("tmpfs", P("/mnt"), "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=0700,size=1m"); mkdir(P("/mnt/e"), 0700); guard(&efs, P("/mnt/efs.dev"));
        mnt(P("/mnt/efs.dev"), P("/mnt/e"), "ext4", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME, "noload");
        int c = slots(P("/mnt/e/factory.prop")); umount2(P("/mnt/e"), 0); say("SIM slots: %d", c); return c;
    }
    find(&efs); find(&cpefs); find(&radio);
    mnt("tmpfs", P("/mnt"), "tmpfs", MS_NOSUID | MS_NOEXEC, "mode=0700,size=1m"); // private working folder
    mkdir(P("/mnt/e"), 0700); mkdir(P("/mnt/c"), 0700);
    guard(&efs, P("/mnt/efs.dev")); guard(&cpefs, P("/mnt/cpefs.dev")); guard(&radio, P("/mnt/radio.dev")); say("EFS, CPEFS and RADIO are read-only");
    // 3. RAM copies
    mnt("tmpfs", P("/efs"), "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0771,uid=1001,gid=1000,size=56m");
    mnt("tmpfs", P("/cpefs"), "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0771,uid=1001,gid=1000,size=56m");
    mnt("tmpfs", P("/data"), "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0771,uid=1000,gid=1000,size=48m");
    to_ram(&efs, P("/mnt/efs.dev"), P("/mnt/e"), P("/efs")); to_ram(&cpefs, P("/mnt/cpefs.dev"), P("/mnt/c"), P("/cpefs"));
    unlink(P("/mnt/efs.dev")); unlink(P("/mnt/cpefs.dev")); unlink(P("/mnt/radio.dev"));
    if (umount2(P("/mnt"), 0)) die("work folder still in use: %s", strerror(errno));
    int m = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC); FILE *mf = fdopen(m, "r"); while (fgets(b, sizeof b, mf)) if (strstr(b, "efs.dev")) die("EFS still mounted"); fclose(mf);
    check_nv(); // stock: radio owns factory.prop, 0600
    if (!access(P("/efs/factory.prop"), F_OK) && (chown(P("/efs/factory.prop"), RADIO, RADIO) || chmod(P("/efs/factory.prop"), 0600))) die("factory.prop");
    // 4. the rest of the private root
    for (const char *const *d = (const char *const[]){"/data/vendor", "/data/vendor/log", "/data/vendor/log/cbd", "/data/vendor/log/cbd/err", "/data/vendor/secradio", "/data/log", "/data/log/err", "/data/misc", "/data/misc/radio", 0}; *d; d++)
        if (mkdir(P(*d), 0770) || chown(P(*d), RADIO, RADIO)) die("%s: %s", *d, strerror(errno));
    chmod(P("/data/vendor"), 0771); chmod(P("/data/misc"), 0771); copy_note(KEEP "/preconfiged", P(NOTE), RADIO);
    int n = make_dev(&radio); mnt("proc", P("/proc"), "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, 0); mnt("/sys", P("/sys"), 0, MS_BIND | MS_REC, 0);
    say("%d modem devices", n); if (!n && !testing) die("the modem driver has no devices");
    if (only_check) { say("check ok, nothing started"); __system_property_set("vendor.j3.ril.state", "checked"); return 0; }
    // two SIM slots: only when the start script has declared both (vendor.j3.simcount) and the phone's own record says so
    __system_property_get("vendor.j3.simcount", b); int two = all && !strcmp(b, "2") && slots(P("/efs/factory.prop")) == 2;
    if (two) {
        int d = open("/sys/module/modem_ctrl_ss310ap/parameters/ds_detect", O_WRONLY | O_CLOEXEC); if (d < 0) d = open("/sys/module/j3_modem/parameters/ds_detect", O_WRONLY | O_CLOEXEC);
        if (d < 0 || write(d, "2", 1) != 1) { say("ds_detect: %s, only the first SIM", strerror(errno)); two = 0; } if (d >= 0) close(d);
        if (two) __system_property_set("ro.vendor.multisim.simslotcount", "2");
    }
    // 5. the programs, with the users and groups of the stock init files
    int s = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr_un a = {.sun_family = AF_UNIX}; // libril exits without this socket
    pid_t self = fork(); if (!self) { if (chroot(root)) _exit(1); strcpy(a.sun_path, "/dev/socket/sap_uim_socket1"); _exit(bind(s, (void *)&a, sizeof a) || chmod(a.sun_path, 0660) ? 1 : 0); }
    int st; waitpid(self, &st, 0); if (st) die("sap socket");
    prctl(PR_SET_CHILD_SUBREAPER, 1); // background processes of cbd become our children
    struct sigaction sa = {.sa_handler = onsig}; sigaction(SIGTERM, &sa, 0); sigaction(SIGINT, &sa, 0);
    __system_property_set("vendor.cbd.rfs_check_done", all ? "0" : "1"); __system_property_set("vendor.j3.ril.state", "starting");
    static char *const cbd[] = {"/vendor/bin/cbd", "-d", "-tss310", "-bm", "-mm", "-P", "platform/13540000.dwmmc0/by-name/RADIO", "-n", "/efs", 0};
    static char *const rild[] = {"/vendor/bin/hw/rild", "-l", "/vendor/lib/libsec-ril.so", "--", "-d", "/dev/umts_ipc0", 0};
    static char *const rild2[] = {"/vendor/bin/hw/rild", "-c", "2", "-l", "/vendor/lib/libsec-ril-dsds.so", 0}; // as in the stock init file
    static const gid_t gc[] = {RADIO, 2001, 3003, 9998, 1005, 1015, 1007, 1028, 2000, SYSTEM}, gr[] = {RADIO, 2001, 3003, 9998, 1005, 1028, 1015, 1007, 1016, SYSTEM, 3009, 3010};
    pid_t c = run(cbd, 0, gc, 10, 0, -1), r = -1; say("cbd started, pid %d", c);
    if (all) { r = run(rild, RADIO, gr, 12, 1ull << 36 | 1 << 12 | 1 << 13 | 1 << 21 | 1 << 0 | 1 << 25, s); say("rild started, pid %d", r); }
    if (two) say("second SIM: rild started, pid %d", run(rild2, RADIO, gr, 12, 1ull << 36 | 1 << 12 | 1 << 13 | 1 << 21 | 1 << 0 | 1 << 25, -1)); // if it ends, the first SIM goes on
    __system_property_set("vendor.j3.ril.state", "running"); close(s);
    int again = 0;
    while (!quit) {
        pid_t p = waitpid(-1, &st, 0); if (p < 0) { if (errno == EINTR) continue; break; }
        int bad = WIFSIGNALED(st) || WEXITSTATUS(st);
        if (p == c || p == r || bad) say("%s (pid %d) ended: %s %d", p == c ? "cbd" : p == r ? "rild" : "a program", p, WIFSIGNALED(st) ? "signal" : "exit", WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st));
        if (p == r || (p == c && bad)) { again = p == r; break; }
        usleep(200000); if (!inside("cbd", 0)) { say("no cbd left"); break; }
    }
    if (all && !testing) { mkdir(KEEP, 0700); copy_note(P(NOTE), KEEP "/preconfiged", 0); }
    inside(0, SIGTERM); sleep(1); inside(0, SIGKILL); usleep(200000); say("%d programs left", inside(0, 0));
    int boot = open(P("/dev/umts_boot0"), O_RDWR | O_CLOEXEC);
    if (boot >= 0) say("modem off: %s", ioctl(boot, IOCTL_MODEM_OFF) ? strerror(errno) : "ok");
    __system_property_set("vendor.j3.ril.state", "stopped"); say(again && !quit ? "stopped; starting again" : "stopped"); return again && !quit ? AGAIN : 0;
}
