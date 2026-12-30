// o9pin: keeps the interface's most used code in memory, so an animation never waits for the storage.
// Reads "<path> <file size> <page>+<count> <page>+<count> ..." lines (4 KB pages), locks these ranges and sleeps. Files whose size changed are skipped.
// usage: o9pin <list> <limit in MB>
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <unistd.h>
int main(int c, char** v) {
  if (c < 3) return 2;
  long limit = atol(v[2]) * 256, total = 0, files = 0, failed = 0;
  int k = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
  struct rlimit r = {RLIM_INFINITY, RLIM_INFINITY}; setrlimit(RLIMIT_MEMLOCK, &r);
  FILE* f = fopen(v[1], "re"); if (!f || limit <= 0) return 1;
  char* l = NULL; size_t n = 0;
  while (total < limit && getline(&l, &n, f) > 0) {
    char* s; char* p = strtok_r(l, " \n", &s); char* z = strtok_r(NULL, " \n", &s);
    if (!p || !z || *p != '/') continue;
    int d = open(p, O_RDONLY | O_CLOEXEC); struct stat st;
    if (d < 0) continue;
    if (fstat(d, &st) || st.st_size != atoll(z)) { close(d); failed++; continue; }
    long pages = (st.st_size + 4095) / 4096;
    char* m = mmap(NULL, pages * 4096, PROT_READ, MAP_SHARED, d, 0); close(d);
    if (m == MAP_FAILED) continue;
    madvise(m, pages * 4096, MADV_RANDOM);  // no read-ahead around the ranges
    files++;
    for (char* t; total < limit && (t = strtok_r(NULL, " \n", &s));) {
      long a = atol(t); char* q = strchr(t, '+'); long b = q ? atol(q + 1) : 1;
      if (a < 0 || b <= 0 || a + b > pages) continue;
      if (total + b > limit) b = limit - total;
      if (mlock(m + a * 4096, b * 4096) == 0) total += b; else failed++;
    }
  }
  fclose(f); free(l);
  if (k >= 0) dprintf(k, "oneui9: %ld KB of interface code kept in memory (%ld files, %ld skipped)\n", total * 4, files, failed), close(k);
  for (;;) pause();
}
