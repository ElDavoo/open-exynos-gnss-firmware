/* SPDX-License-Identifier: MIT */
	.syntax unified
	.thumb
	.section .start, "ax"
	.globl _start, entry
	.thumb_func
_start:	bl	setup
	ldr	r0, =ORIGINAL
	bx	r0
	.thumb_func
entry:	mrs	r1, msp				/* the frame: on the stack in use */
	mov	r0, lr
	lsls	r0, r0, #29
	bpl	1f
	mrs	r1, psp
1:	push	{r4-r7, lr}
	mov	r4, r8
	mov	r5, r9
	mov	r6, r10
	mov	r7, r11
	push	{r4-r7}
	mov	r0, sp
	bl	fault
	cmp	r0, #0
	beq	2f
	add	sp, #16				/* r8-r11 are never changed */
	pop	{r4-r7, pc}
2:	add	sp, #16
	pop	{r4-r7}
	pop	{r0}
	mov	lr, r0
	ldr	r0, =0x259			/* a real fault: as the ROM would */
	bx	r0
	.ltorg
	.section .vec, "aw", %nobits
	.balign 256
	.globl vectors
vectors: .space 192
