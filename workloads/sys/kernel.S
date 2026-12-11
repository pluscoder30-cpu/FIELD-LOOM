/* LMTEST kernel — loaded at physical 0x10000, entered in 32-bit
 * protected mode (the boot sector performed the PM transition).
 * Builds identity page tables (2 MiB pages, first 8 MiB), enables
 * PAE + EFER.LME + paging, far-jumps into 64-bit code.
 */
	.code32
	.text
	.globl _kstart
_kstart:
	/* COM1 init first, then marker 'K' */
	movw $0x3f9, %dx
	xorb %al, %al
	outb %al, %dx
	movw $0x3fb, %dx
	movb $0x80, %al
	outb %al, %dx
	movw $0x3f8, %dx
	movb $0x01, %al
	outb %al, %dx
	movw $0x3f9, %dx
	xorb %al, %al
	outb %al, %dx
	movw $0x3fb, %dx
	movb $0x03, %al
	outb %al, %dx
	movw $0x10, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movl $0x2f000, %esp
	/* PML4 at 0x21000 -> PDPT at 0x22000 ; PDPT[0] -> PD at 0x23000 */
	movl $0x22003, 0x21000
	movl $0x23003, 0x22000
	/* PD: 4 entries of 2MiB pages, flags 0x83 (present+rw+PS) */
	movl $0x000083, 0x23000
	movl $0x200083, 0x23008
	movl $0x400083, 0x23010
	movl $0x600083, 0x23018
	/* GDT for long mode */
	lgdt gdt_ptr
	/* PAE */
	movl %cr4, %eax
	orl $0x20, %eax
	movl %eax, %cr4
	/* PML4 */
	movl $0x21000, %eax
	movl %eax, %cr3
	/* EFER.LME via MSR 0xC0000080 */
	movl $0xc0000080, %ecx
	rdmsr
	orl $0x100, %eax
	wrmsr
	/* paging on */
	movl %cr0, %eax
	orl $0x80000001, %eax
	movl %eax, %cr0
	/* far jump to 64-bit code segment (selector 0x08) */
	ljmp $0x08, $long_entry

	.code64
long_entry:
	movw $0x10, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movq $0x2f000, %rsp
	/* init COM1: 115200 8n1, no FIFO polling issues */
	movw $0x3f9, %dx
	xorb %al, %al
	outb %al, %dx
	movw $0x3fb, %dx
	movb $0x80, %al
	outb %al, %dx
	movw $0x3f8, %dx
	movb $0x01, %al
	outb %al, %dx
	movw $0x3f9, %dx
	xorb %al, %al
	outb %al, %dx
	movw $0x3fb, %dx
	movb $0x03, %al
	outb %al, %dx

	leaq msg_boot(%rip), %rsi
	call puts
	/* CPUID vendor + max leaf */
	xorl %eax, %eax
	cpuid
	movl %ebx, vendor
	movl %edx, vendor+4
	movl %ecx, vendor+8
	movl %eax, maxleaf
	leaq msg_vendor(%rip), %rsi
	call puts
	leaq vendor(%rip), %rsi
	movl $12, %ecx
1:	lodsb
	call putc
	loop 1b
	leaq msg_max(%rip), %rsi
	call puts
	movl maxleaf(%rip), %eax
	call puthex32
	call putnl
	leaq msg_long(%rip), %rsi
	call puts
	/* RAM pattern write to 0x200000..0x200FFF: byte i = (i*37+11)&0xff */
	movq $0x200000, %rdi
	xorl %ecx, %ecx
2:	movl %ecx, %eax
	imull $37, %eax
	addl $11, %eax
	movb %al, (%rdi,%rcx)
	incq %rcx
	cmpq $4096, %rcx
	jne 2b
	/* FNV-1a 64 read-back digest */
	movq $0xcbf29ce484222325, %rax	/* offset basis */
	movq $0x100000001b3, %r8	/* prime */
	movq $0x200000, %rsi
	xorl %ecx, %ecx
3:	movzbq (%rsi,%rcx), %rdx
	xorq %rdx, %rax
	imulq %r8, %rax
	incq %rcx
	cmpq $4096, %rcx
	jne 3b
	movq %rax, digest
	leaq msg_digest(%rip), %rsi
	call puts
	movq digest(%rip), %rax
	call puthex64
	call putnl
	/* VGA text memory write at 0xB8000 */
	movq $0xb8000, %rdi
	leaq vgastr(%rip), %rsi
	xorl %ecx, %ecx
4:	movb (%rsi,%rcx), %al
	testb %al, %al
	jz 5f
	movb %al, (%rdi)
	movb $0x07, 1(%rdi)
	addq $2, %rdi
	incq %rcx
	jmp 4b
5:	leaq msg_vga(%rip), %rsi
	call puts
	leaq msg_pass(%rip), %rsi
	call puts
	movq digest(%rip), %rax
	call puthex64
	call putnl
halt_loop:
	hlt
	jmp halt_loop

/* serial helpers (COM1 0x3F8, poll LSR THRE) */
putc:				/* al = byte */
	pushq %rax
	pushq %rdx
	movb %al, %r8b
1:	movw $0x3fd, %dx
	inb %dx, %al
	testb $0x20, %al
	jz 1b
	movw $0x3f8, %dx
	movb %r8b, %al
	outb %al, %dx
	popq %rdx
	popq %rax
	ret
puts:				/* rsi = zstring */
	pushq %rax
	pushq %rsi
1:	movb (%rsi), %al
	testb %al, %al
	jz 2f
	call putc
	incq %rsi
	jmp 1b
2:	popq %rsi
	popq %rax
	ret
putnl:
	pushq %rax
	movb $13, %al
	call putc
	movb $10, %al
	call putc
	popq %rax
	ret
puthex32:			/* eax */
	pushq %rbx
	pushq %rcx
	movl %eax, %ebx
	movl $28, %ecx
	jmp hex_loop
puthex64:			/* rax */
	pushq %rbx
	pushq %rcx
	movq %rax, %rbx
	movl $60, %ecx
hex_loop:
	movq %rbx, %rax
	shrq %cl, %rax
	andq $0xf, %rax
	leaq hexdig(%rip), %rdx
	movb (%rdx,%rax), %al
	call putc
	subl $4, %ecx
	jns hex_loop
	popq %rcx
	popq %rbx
	ret

	.data
msg_boot:	.asciz "LMTEST BOOT\r\n"
msg_vendor:	.asciz "CPUID VENDOR="
msg_max:	.asciz " MAX="
msg_long:	.asciz "LONGMODE OK\r\n"
msg_digest:	.asciz "RAMDIGEST="
msg_vga:	.asciz "VGA OK\r\n"
msg_pass:	.asciz "LMTEST PASS "
vgastr:		.asciz "LMTEST VGA OK"
hexdig:		.ascii "0123456789abcdef"
vendor:		.space 12
		.byte 0
maxleaf:	.long 0
digest:		.quad 0
gdt:
	.quad 0
	.quad 0x00209a0000000000	/* 64-bit code: L=1, P=1, type A */
	.quad 0x00cf92000000ffff	/* data */
gdt_ptr:
	.word gdt_ptr - gdt - 1
	.long gdt
