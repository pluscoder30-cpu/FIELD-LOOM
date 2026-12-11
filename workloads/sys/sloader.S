/* SYSBOOT stage 3 — the 16-bit loader. Loaded by the VBR to
 * physical 0x8000. Does the real-mode work a real boot chain
 * does before handing over:
 *
 *   - enumerates the BIOS E820 memory map (int 15h AX=E820)
 *     into the table at physical 0x5000 (count dword at 0x5000,
 *     24-byte entries from 0x5004) and prints it to COM1
 *   - loads the kernel (64 sectors at partition LBA+16) to
 *     physical 0x10000 via int 13h EDD
 *   - enters protected mode with its own GDT and far-jumps to
 *     the kernel's 32-bit entry at 0x10000
 */
	.code16
	.text
	.globl _start
_start:
	cli
	xorw %ax, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movw $0x8000, %sp
	sti
	movw $msg_ldr, %si
	call puts16
	/* ---- E820 enumeration ---- */
	movw $0, 0x5000		/* count (low word of the dword cell) */
	movw $0, 0x5002
	movw $0x5004, %di	/* ES=0: entries land at 0x5004 */
	xorl %ebx, %ebx
e820_loop:
	movl $0xe820, %eax
	movl $0x534d4150, %edx	/* 'SMAP' */
	movl $24, %ecx
	int $0x15
	jc e820_done
	movw 0x5000, %ax
	incw %ax
	movw %ax, 0x5000
	addw $24, %di
	testl %ebx, %ebx
	jnz e820_loop
e820_done:
	/* ---- print the map ---- */
	movw $msg_e820n, %si
	call puts16
	movw 0x5000, %ax
	call putdec16
	movw $msg_nl, %si
	call puts16
	movw $0x5004, %bp	/* SS=0, so BP addressing is physical */
	movw 0x5000, %cx
	testw %cx, %cx
	jz e820_printed
e820_print:
	pushw %cx
	movw $msg_e820, %si
	call puts16
	movw 2(%bp), %ax
	call puthex16
	movw 0(%bp), %ax
	call puthex16
	movb $' ', %al
	call putc16
	movw 10(%bp), %ax
	call puthex16
	movw 8(%bp), %ax
	call puthex16
	movb $' ', %al
	call putc16
	movb $'T', %al
	call putc16
	movb 16(%bp), %al
	andb $0x0f, %al
	movw $hexdig, %bx
	xlat
	call putc16
	movw $msg_nl, %si
	call puts16
	addw $24, %bp
	popw %cx
	loop e820_print
e820_printed:
	/* ---- load the kernel: 64 sectors at partition LBA+16 ---- */
	movb $0x10, 0x0510
	movb $0, 0x0511
	movw $64, 0x0512
	movw $0, 0x0514		/* buffer offset */
	movw $0x1000, 0x0516	/* buffer segment -> 0x10000 */
	movl 0x0504, %eax
	addl $16, %eax
	movl %eax, 0x0518
	movl $0, 0x051c
	movw $0x0510, %si
	movb 0x0500, %dl
	movb $0x42, %ah
	int $0x13
	jnc kern_loaded
	/* EDD refused (El Torito emulation): CHS road, sector by
	 * sector. Geometry cells were filled by the MBR. */
	movl 0x0504, %eax
	addl $16, %eax
	movl %eax, 0x0520	/* current LBA */
	movw $0x1000, %ax
	movw %ax, %es		/* buffer 0x1000:0x0000 */
	xorw %bx, %bx
	movw $64, %cx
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
	movw %ax, %es
kern_loaded:
	/* ---- enter protected mode, jump to the kernel ---- */
	cli
	lgdt gdt_ptr
	movl %cr0, %eax
	orl $1, %eax
	movl %eax, %cr0
	.byte 0x66, 0xea	/* jmp far ptr32 (hand-encoded, as in
				 * LMTEST's boot sector) */
	.long 0x10000
	.word 0x08
disk_fail:
	movw $msg_fail, %si
	call puts16
1:	hlt
	jmp 1b

/* read1: one sector by CHS — see sboot.S for the contract. */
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
puthex16:			/* AX as 4 hex digits */
	pushw %ax
	pushw %bx
	pushw %cx
	pushw %dx
	movw %ax, %dx
	movw $12, %bx
1:	movw %dx, %ax
	movw %bx, %cx
	shrw %cl, %ax
	andw $0x000f, %ax
	pushw %bx
	movw $hexdig, %bx
	xlat
	popw %bx
	call putc16
	subw $4, %bx
	jns 1b
	popw %dx
	popw %cx
	popw %bx
	popw %ax
	ret
putdec16:			/* AX as decimal */
	pushw %ax
	pushw %bx
	pushw %cx
	pushw %dx
	movw $10, %bx
	xorw %cx, %cx
1:	xorw %dx, %dx
	divw %bx
	pushw %dx
	incw %cx
	testw %ax, %ax
	jnz 1b
2:	popw %ax
	addb $'0', %al
	call putc16
	loop 2b
	popw %dx
	popw %cx
	popw %bx
	popw %ax
	ret

msg_ldr:	.asciz "SYSBOOT LDR\r\n"
msg_e820n:	.asciz "E820 N="
msg_e820:	.asciz "E820 "
msg_nl:		.asciz "\r\n"
msg_fail:	.asciz "SYSBOOT LDR DISKFAIL\r\n"
hexdig:		.ascii "0123456789abcdef"

gdt:
	.quad 0
	.quad 0x00cf9a000000ffff	/* 32-bit code, flat */
	.quad 0x00cf92000000ffff	/* data, flat */
gdt_ptr:
	.word gdt_ptr - gdt - 1
	.long gdt
