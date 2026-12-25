/* SPDX-License-Identifier: MIT */
	.syntax unified
	.thumb
	.section .start, "ax"
	.globl _start
	.thumb_func
_start:	bl	1f			/* the boot ROM jumps to the first word */
	.space	0x204 - 4		/* room for the settings of the vendor's image */
1:	ldr	r0, =__bss_start
	ldr	r1, =__bss_end
	movs	r2, #0
2:	cmp	r0, r1
	bhs	3f
	stmia	r0!, {r2}
	b	2b
3:	bl	main
4:	b	4b
	.ltorg
