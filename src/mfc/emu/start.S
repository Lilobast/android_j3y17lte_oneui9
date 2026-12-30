	.section .text.boot,"ax"
	.globl _start
_start:	mrs x0, CurrentEL
	cmp x0, #4
	b.ne .			/* QEMU virt starts at EL1 */
	ldr x0, =stack_top
	mov sp, x0
	ldr x0, =vectors
	msr vbar_el1, x0
	/* both table roots: entry 0 = 0x00000000 device, entry 1 = 0x40000000 normal memory. Through TTBR1 entry 1 is 0xffffff8040000000 */
	ldr x1, =pgd
	ldr x2, =0x0060000000000401	/* block, AF, attr 0, XN */
	str x2, [x1]
	ldr x2, =0x0000000040000705	/* block, AF, inner shareable, attr 1 */
	str x2, [x1, #8]
	msr ttbr0_el1, x1
	msr ttbr1_el1, x1
	ldr x2, =0xff00
	msr mair_el1, x2
	ldr x2, =0x0000000200000000 | (25 << 0) | (25 << 16) | (2 << 30) | (1 << 8) | (1 << 10) | (3 << 12) | (1 << 24) | (1 << 26) | (3 << 28)
	msr tcr_el1, x2
	tlbi vmalle1
	dsb sy
	isb
	mrs x2, sctlr_el1
	orr x2, x2, #1
	orr x2, x2, #4
	orr x2, x2, #0x1000
	msr sctlr_el1, x2
	isb
	bl main
	b .
fault:	mrs x0, esr_el1
	mrs x1, elr_el1
	mrs x2, far_el1
	mov x3, x30
	bl on_fault
	b .
	.balign 2048
vectors:
	.rept 16
	b fault
	.balign 128
	.endr
	.section .rodata
	.globl blob, blob_end, strm, strm_end
	.balign 16
blob:	.incbin "mfc_fw.bin"
blob_end:
	.balign 16
strm:	.incbin "small.h264"
strm_end:
	.bss
	.balign 4096
pgd:	.skip 4096
	.balign 16
	.skip 65536
stack_top:
