#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>
static void put(const char *f, const char *v) { int fd = open(f, O_WRONLY); if (fd < 0 || write(fd, v, strlen(v)) < 0) printf("cannot write %s\n", f); close(fd); }
static void run(const char *what, char *a[]) { int st; printf("==== %s\n", what); fflush(stdout); pid_t p = fork(); if (!p) { execv("/mfct", a); _exit(9); } waitpid(p, &st, 0); printf("==== exit %x\n", st); fflush(stdout); }
#define P "/sys/module/s5p_mfc/parameters/"
int main(void)
{
	mkdir("/dev", 0755); mkdir("/sys", 0755); mkdir("/proc", 0755); mount("d", "/dev", "devtmpfs", 0, 0); mount("s", "/sys", "sysfs", 0, 0); mount("p", "/proc", "proc", 0, 0);
	mknod("/dev/kmsg", S_IFCHR | 0600, makedev(1, 11)); mknod("/dev/video0", S_IFCHR | 0600, makedev(81, 0));
	int k = open("/dev/kmsg", O_WRONLY); dup2(k, 1); dup2(k, 2); setvbuf(stdout, 0, _IOLBF, 0); put("/proc/sys/kernel/printk_devkmsg", "on"); put("/proc/sys/kernel/printk", "8");
	char *op[] = { "mfct", "open", 0 }, *hd[] = { "mfct", "header", "/small.h264", 0 };
	run("switch off", op);
	put(P "hrvc", "1"); put(P "hrvc_fw", "/small.h264"); run("wrong file", op); put(P "hrvc_fw", "/vendor/firmware/mfc_fw.bin");
	for (int s = 0; s < 4; s++) { char v[2] = { '0' + s, 0 }; put(P "hrvc_stage", v); printf("stage %d\n", s); run("open", op); }
	run("open again", op); run("header", hd); run("open after a failure", op);
	char b[256]; FILE *f = fopen("/proc/vmallocinfo", "r"); while (f && fgets(b, sizeof b, f)) if (strstr(b, "ffffff8040")) printf("%s", b);
	puts("==== ALL DONE"); for (;;) sleep(10);
}
