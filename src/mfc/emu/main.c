// Runs mfc_fw.bin (Exynos 7570 MFC firmware, plain arm64 code) in QEMU with the calls and registers of s5p_mfc_hrvc.c.
// There is no MFC here: its registers are plain memory, so this shows the start, the commands and the header, not decoding.
typedef unsigned int u32; typedef unsigned long u64; typedef unsigned char u8;
extern u8 blob[], blob_end[], strm[], strm_end[];
#define VA 0xffffff8040000000UL
#define K(p) ((u64)(p) - 0x40000000UL + VA)		/* identity address -> the kernel-like address */
static u8 shared[65536] __attribute__((aligned(65536))), sfr[65536] __attribute__((aligned(65536)));
static u8 ctx[4 << 20] __attribute__((aligned(4096))), cpb[1 << 20] __attribute__((aligned(4096)));
static u32 before[16384];
static void pc(char c) { *(volatile u32 *)0x09000000UL = c; }
static void ps(const char *s) { while (*s) pc(*s++); }
static void px(u64 v) { int i = 60; while (i > 4 && !(v >> i)) i -= 4; for (; i >= 0; i -= 4) pc("0123456789abcdef"[v >> i & 15]); }
static void off(void) { register u64 a asm("x0") = 0x84000008; asm volatile("hvc #0" :: "r"(a)); for (;;); }
void on_fault(u64 esr, u64 elr, u64 far, u64 lr) { ps("\nFAULT esr "); px(esr); ps(" pc "); px(elr); ps(" address "); px(far); ps(" lr "); px(lr); ps("\n"); off(); }
#define S(o) (*(volatile u32 *)(shared + (o)))
static void copy(u8 *d, const u8 *s, u64 n) { while (n--) *d++ = *s++; }
static u64 ticks(void) { u64 v; asm volatile("isb; mrs %0, cntvct_el0" : "=r"(v)); return v; }
static void call(const char *n, u32 mode)
{
	u32 *r = (u32 *)sfr; int shown = 0; u64 t;
	for (int i = 0; i < 16384; i++) before[i] = r[i];
	ps(n); ps(": "); t = ticks();
	((u32 (*)(u32, u64, u64))VA)(mode, mode & 1 ? 0 : K(shared), mode & 1 ? 0 : K(sfr));
	t = ticks() - t;
	ps("answer "); px(S(0x5c)); ps(" error "); px(S(0x74)); ps(" ticks "); px(t); ps(" | hw writes");
	for (int i = 0; i < 16384; i++) if (r[i] != before[i] && shown++ < 24) { pc(' '); px(i * 4); pc('='); px(r[i]); }
	if (shown > 24) { ps(" ... total "); px(shown); }
	pc('\n');
}
static void cmd(const char *n, u32 c) { S(0x5c) = 0; S(0x58) = c; call(n, 0x8200F811); }
static void show(const char *n, u32 o) { ps("  "); ps(n); pc('='); px(S(o)); }
int main(void)
{
	u64 n = blob_end - blob, hdr = 0;
	copy((u8 *)0x40000000UL, blob, n);
	for (u64 i = n; i < 0x110000; i++) ((volatile u8 *)0x40000000UL)[i] = 0;
	asm volatile("dsb sy; ic iallu; dsb sy; isb");
	call("INIT", 0x8200F810);
	S(0x60) = (VA + 0x100000) >> 32; S(0x14) = (u32)(VA + 0x100000); S(0x18) = 30 << 10;
	cmd("SYS_INIT", 1); show("firmware", 0); show("mfc version", 0x28); pc('\n');
	S(0x0c) = 0; S(0x60) = K(ctx) >> 32; S(0x14) = (u32)K(ctx); S(0x18) = 2 << 20; S(0xb0) = 0;
	cmd("OPEN h264", 2); show("instance", 0x70); pc('\n');
	/* header: up to the first slice */
	for (u64 i = 0; i + 4 < (u64)(strm_end - strm); i++) if (!strm[i] && !strm[i + 1] && strm[i + 2] == 1 && ((strm[i + 3] & 31) == 5 || (strm[i + 3] & 31) == 1)) { hdr = i; break; }
	copy(cpb, strm, hdr); ps("header bytes "); px(hdr); pc('\n');
	S(0x5d0) = hdr; S(0x5b0) = (u32)(u64)cpb; S(0x5b4) = sizeof cpb; S(0x5c0) = 0; S(0x5f4) = K(cpb) >> 32; S(0x5f8) = (u32)K(cpb);
	S(0x3c) = 200000000; S(0xc8) = 0x8020000; S(0xb4) = 0x8400; S(0x154) = 0; S(0x20) = 0; S(0xc4) = 0; S(0x08) = S(0x70);
	cmd("SEQ_HEADER", 3);
	for (int i = 0; i < 6 && S(0x5c) == 31; i++) { S(0x58) = 32; call("HW INT", 0x8200F811); }
	show("width", 0x600); show("height", 0x604); show("status", 0x608); show("min dpb", 0xf0); show("min luma", 0xf4); show("min chroma", 0xf8); show("num mv", 0x100); show("scratch", 0x108); show("consumed", 0x664); pc('\n');
	off();
	return 0;
}
