// abxtext <file.xml>...: Android's binary XML ("ABX") -> plain XML in place, same owner, mode and label. Android reads both.
// Why: TWRP reads /data/system/storage.xml at its start and never gets past a binary one (endless loop, /tmp fills up). Run by init at shutdown.
// Anything unexpected: the file stays as it is.
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#define MAX (1 << 20)
static uint8_t in[MAX]; static size_t n, p; static int bad;
static char *out; static size_t on, oc;
static struct { const uint8_t *s; int l; } pool[4096]; static int np;
static uint64_t be(int k) { uint64_t v = 0; if (p + k > n) { bad = 1; return 0; } while (k--) v = v << 8 | in[p++]; return v; }
static void put(const void *s, size_t l) { if (on + l + 1 > oc) { oc = (on + l + 1) * 2; char *q = realloc(out, oc); if (!q) { bad = 1; return; } out = q; } memcpy(out + on, s, l); on += l; out[on] = 0; }
static void ps(const char *s) { put(s, strlen(s)); }
static void esc(const uint8_t *s, int l) { for (int i = 0; i < l; i++) switch (s[i]) {
	case '<': ps("&lt;"); break; case '>': ps("&gt;"); break; case '&': ps("&amp;"); break; case '"': ps("&quot;"); break;
	default: if (s[i] < 32) { char b[8]; snprintf(b, sizeof b, "&#%d;", s[i]); ps(b); } else { if (s[i] == 0xC0 || s[i] == 0xED) bad = 1; /* Java's own way to write 0 and emoji */ put(s + i, 1); } } }
static const uint8_t *str(int *l) { int k = be(2); if (p + k > n) { bad = 1; k = 0; } const uint8_t *s = in + p; p += k; *l = k; return s; }
static const uint8_t *istr(int *l) { int i = be(2); if (i == 0xffff) { const uint8_t *s = str(l); if (np < 4096) { pool[np].s = s; pool[np++].l = *l; } else bad = 1; return s; }
	if (i >= np) { bad = 1; *l = 0; return in; } *l = pool[i].l; return pool[i].s; }
static void value(int t) { char b[40]; int l; const uint8_t *s; switch (t) {
	case 1: break; case 2: s = str(&l); esc(s, l); break; case 3: s = istr(&l); esc(s, l); break;
	case 4: l = be(2); if (p + l > n) { bad = 1; break; } while (l--) { snprintf(b, 3, "%02x", in[p++]); ps(b); } break;
	case 6: snprintf(b, sizeof b, "%" PRId32, (int32_t)be(4)); ps(b); break; case 7: snprintf(b, sizeof b, "%" PRIx32, (uint32_t)be(4)); ps(b); break;
	case 8: snprintf(b, sizeof b, "%" PRId64, (int64_t)be(8)); ps(b); break; case 9: snprintf(b, sizeof b, "%" PRIx64, be(8)); ps(b); break;
	case 12: ps("true"); break; case 13: ps("false"); break; default: bad = 1; } }
static int one(const char *f) {
	struct stat st; char t[512], lab[256]; int fd = open(f, O_RDONLY | O_CLOEXEC | O_NOFOLLOW), l, open_ = 0, depth = 0, end = 0; const uint8_t *s;
	if (fd < 0) return 0; ssize_t k = read(fd, in, MAX), r; if (fstat(fd, &st) || k < 5 || k == MAX) { close(fd); return 0; }
	ssize_t ll = fgetxattr(fd, "security.selinux", lab, sizeof lab); close(fd); if (memcmp(in, "ABX", 4)) return 0;
	n = k; p = 4; on = np = bad = 0; ps("<?xml version='1.0' encoding='UTF-8' standalone='yes' ?>\n");
	while (p < n && !bad && !end) { int c = in[p++], e = c & 15, ty = c >> 4;
		if (e == 15) { if (!open_) { bad = 1; break; } s = istr(&l); size_t a = on; ps(" "); put(s, l); ps("=\""); value(ty); ps("\""); if (ty == 1) on = a; continue; }
		if (open_ && e != 3) { ps(">"); open_ = 0; }
		if (e == 0) continue; if (e == 1) { end = 1; break; }
		if (e == 2) { if (ty != 3) { bad = 1; break; } s = istr(&l); if (depth) ps("\n"); ps("<"); put(s, l); open_ = 1; depth++; }
		else if (e == 3) { if (ty != 3) { bad = 1; break; } s = istr(&l); if (open_) ps(" />"); else { ps("</"); put(s, l); ps(">"); } open_ = 0; depth--; }
		else if (e == 4) value(ty); else if (e == 7) { size_t a = on; value(ty); on = a; } else bad = 1; }
	if (bad || depth || !end) { fprintf(stderr, "%s: left as it is\n", f); return 1; }
	ps("\n"); snprintf(t, sizeof t, "%s.o9new", f); unlink(t); if ((fd = open(t, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600)) < 0) return 1;
	r = write(fd, out, on); if (r != (ssize_t)on || fchown(fd, st.st_uid, st.st_gid) || fchmod(fd, st.st_mode & 0777) || (ll > 0 && fsetxattr(fd, "security.selinux", lab, ll, 0)) || fsync(fd)) { close(fd); unlink(t); return 1; }
	close(fd); if (rename(t, f)) { unlink(t); return 1; } return 0;
}
int main(int ac, char **av) { int r = 0; for (int i = 1; i < ac; i++) r |= one(av[i]); return r; }
