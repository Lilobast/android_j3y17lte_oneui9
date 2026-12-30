// o9hot (emulator only, root): which file pages do these processes really use?
// o9hot mark             all pages "not used" from now on
// o9hot read <pid>...    prints "<path> <size> <pages used since mark>" (page list as a+n) for every file mapped by them, with the number of processes
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int idle, flags;
static int hot(uint64_t pfn) { uint64_t w; if (pread(idle, &w, 8, pfn / 64 * 8) != 8) return 0; return !(w >> (pfn % 64) & 1); }
struct file { char* path; long size, pages; unsigned char* n; struct file* next; } *all;
static struct file* get(const char* p) {
  for (struct file* f = all; f; f = f->next) if (!strcmp(f->path, p)) return f;
  struct stat st; if (stat(p, &st) || !S_ISREG(st.st_mode)) return NULL;
  struct file* f = calloc(1, sizeof *f); f->path = strdup(p); f->size = st.st_size; f->pages = (st.st_size + 4095) / 4096; f->n = calloc(f->pages + 1, 1); f->next = all; all = f; return f;
}
int main(int c, char** v) {
  idle = open("/sys/kernel/mm/page_idle/bitmap", O_RDWR); if (idle < 0) { perror("page_idle"); return 1; }
  if (c > 1 && !strcmp(v[1], "mark")) { uint64_t w = ~0ull; long n = 0; for (off_t o = 0; o < (off_t)(1 << 19) ; o += 8) if (pwrite(idle, &w, 8, o + (0x40000000ull >> 12) / 8) == 8) n++; printf("marked %ld words\n", n); return 0; }
  for (int i = 2; i < c; i++) {
    char b[600]; snprintf(b, sizeof b, "/proc/%s/maps", v[i]); FILE* m = fopen(b, "re"); if (!m) continue;
    snprintf(b, sizeof b, "/proc/%s/pagemap", v[i]); int pm = open(b, O_RDONLY);
    while (fgets(b, sizeof b, m)) {
      unsigned long s, e, off; char perm[8], path[512] = ""; if (sscanf(b, "%lx-%lx %7s %lx %*s %*s %511[^\n]", &s, &e, perm, &off, path) < 5 || path[0] != '/') continue;
      if (strncmp(path, "/system", 7) && strncmp(path, "/apex", 5) && strncmp(path, "/vendor", 7) && strncmp(path, "/data/dalvik", 12) && strncmp(path, "/product", 8)) continue;
      struct file* f = get(path); if (!f) continue;
      for (unsigned long a = s; a < e; a += 4096) { uint64_t x; if (pread(pm, &x, 8, a / 4096 * 8) != 8) break;
        if (!(x >> 63) || !(x >> 61 & 1)) continue;  // present and file page
        long pg = (a - s + off) / 4096; if (pg < f->pages && hot(x & ((1ull << 55) - 1)) && f->n[pg] < 255) f->n[pg]++; }
    }
    fclose(m); close(pm);
  }
  for (struct file* f = all; f; f = f->next) {
    long t = 0; for (long i = 0; i < f->pages; i++) t += f->n[i] > 0; if (!t) continue;
    printf("HOT %s %ld", f->path, f->size);
    for (long i = 0; i < f->pages;) { if (!f->n[i]) { i++; continue; } long j = i; int mx = 0; while (j < f->pages && f->n[j]) { if (f->n[j] > mx) mx = f->n[j]; j++; } printf(" %ld+%ld:%d", i, j - i, mx); i = j; }
    printf("\n");
  }
  printf("HOTEND\n");
}
