/* SYSBOOT stage 2 — the VBR (partition boot sector). Loaded by
 * the MBR to 0x7C00 from the bootable partition's first sector.
 * Signs on, then loads the third stage (the 16-bit loader,
 * 8 sectors at partition LBA+1) to physical 0x8000 via int 13h
 * EDD and jumps to it. The partition start LBA and boot drive
 * are read from the MBR's scratch cells (0x0504 / 0x0500). */
	.code16
	.text
	.globl _start
_start:
	cli
	xorw %ax, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movw $0x7c00, %sp
	sti
	movb %dl, 0x0500
	movw $msg_vbr, %si
	call puts16
	/* build the DAP in scratch memory at 0x0510: 8 sectors
	 * from partition start + 1 to physical 0x8000 */
	movb $0x10, 0x0510
	movb $0, 0x0511
	movw $8, 0x0512
	movw $0, 0x0514		/* buffer offset */
	movw $0x0800, 0x0516	/* buffer segment -> 0x8000 */
	movl 0x0504, %eax
	incl %eax
	movl %eax, 0x0518
	movl $0, 0x051c
	movw $0x0510, %si
	movb 0x0500, %dl
	movb $0x42, %ah
	int $0x13
	jnc ldr_loaded
	/* EDD refused (El Torito emulation): CHS road, one sector
	 * at a time (a multi-sector CHS read may not cross a track
	 * boundary; the loop is the portable form). Geometry cells
	 * were filled by the MBR (0x0524 / 0x0526). */
	movl 0x0504, %eax
	incl %eax
	movl %eax, 0x0520	/* current LBA */
	movw $0x0800, %ax
	movw %ax, %es		/* buffer 0x0800:0x0000 */
	xorw %bx, %bx
	movw $8, %cx
1:	pushw %cx
	call read1
	jc disk_fail
	addw $512, %bx
	movl 0x0520, %eax
	incl %eax
	movl %eax, 0x0520
	popw %cx
	loop 1b
	xorw %ax, %ax
	movw %ax, %es		/* ES back to 0 for the loader */
ldr_loaded:
	.byte 0xea		/* far jump to the loader at 0x8000 */
	.word 0x8000
	.word 0x0000
disk_fail:
	movw $msg_fail, %si
	call puts16
1:	hlt
	jmp 1b

/* read1: one sector by CHS — see sboot.S for the contract.
 * (Each stage carries its own copy; the stages are separate
 * binaries loaded by separate hands.) */
read1:
	pushw %bx
	movl 0x0520, %eax
	movzwl 0x0524, %ecx
	movzwl 0x0526, %edx
	imull %edx, %ecx
	xorl %edx, %edx
	divl %ecx
	pushl %eax
	movl %edx, %eax
	movzwl 0x0524, %ecx
	xorl %edx, %edx
	divl %ecx
	movb %al, %dh
	incl %edx
	popl %ecx
	movb %cl, %ch
	shrl $2, %ecx
	andb $0xc0, %cl
	orb %dl, %cl
	movb 0x0500, %dl
	popw %bx
	movw $0x0201, %ax
	int $0x13
	ret

putc16:
	pushw %ax
	pushw %dx
	movb %al, %ah
1:	movw $0x3fd, %dx
	inb %dx, %al
	testb $0x20, %al
	jz 1b
	movw $0x3f8, %dx
	movb %ah, %al
	outb %al, %dx
	popw %dx
	popw %ax
	ret
puts16:
	pushw %ax
	pushw %si
1:	lodsb
	testb %al, %al
	jz 2f
	call putc16
	jmp 1b
2:	popw %si
	popw %ax
	ret

msg_vbr:	.asciz "SYSBOOT VBR\r\n"
msg_fail:	.asciz "SYSBOOT VBR DISKFAIL\r\n"

	.org 510
	.word 0xaa55
