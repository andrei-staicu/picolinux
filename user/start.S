	.syntax unified
	.thumb
	.section .text.start,"ax",%progbits
	.word 0				@ address 0 is never relocated
	.global _start
	.thumb_func
_start:	ldr r0, [sp]			@ the flat loader pushes argc, argv, envp
	ldr r1, [sp, #4]
	ldr r2, [sp, #8]
	mov r3, sp			@ 64-bit numbers want a stack at a multiple of 8
	bic r3, r3, #7
	mov sp, r3
	bl  cmain
	movs r7, #1
	svc 0

	.global sys
	.thumb_func
sys:	push {r4-r7, lr}
	mov r7, r0
	mov r0, r1
	mov r1, r2
	mov r2, r3
	ldr r3, [sp, #20]
	ldr r4, [sp, #24]
	ldr r5, [sp, #28]
	svc 0
	pop {r4-r7, pc}

	.global vfork
	.thumb_func
vfork:	mov r3, r7			@ child shares our stack: no pushes
	movs r7, #190
	svc 0
	mov r7, r3
	bx lr
