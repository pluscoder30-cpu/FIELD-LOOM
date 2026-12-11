/* SYSBOOT kernel — loaded at physical 0x10000 by the loader,
 * entered in 32-bit protected mode. The 32-bit entry reads the
 * E820 table the loader left at 0x5000, computes the top of
 * usable RAM, builds identity page tables (2 MiB pages) up to
 * that top, and enters long mode. The 64-bit code then does the
 * work a booted OS kernel does first, none of which LMTEST does:
 *
 *   - enumerates bus 0 over the PCI configuration mechanism
 *     (ports 0xCF8/0xCFC) and prints every device found
 *   - talks to the ATA disk directly (PIO): IDENTIFY — model
 *     string and LBA28 sector count — then reads 2048 sectors
 *     of the boot partition back through the controller and
 *     FNV-1a digests them
 *   - reads the RTC through the CMOS ports (UIP-safe double
 *     read, BCD conversion per register B) and prints the clock
 *   - pattern-tests the top page of usable RAM (per E820) and
 *     digests it
 *   - writes VGA text memory, prints SYSBOOT PASS <diskdigest>
 *     and halts
 */
	.code32
	.text
	.globl _skstart
_skstart:
	movw $0x10, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movl $0x2f000, %esp
	/* ---- ramtop = max(base+len) over the E820 type-1 entries ---- */
	movl $0, ramtop_lo
	movl $0, ramtop_hi
	movl 0x5000, %ecx	/* entry count (loader's cell) */
	movl $0x5004, %esi
	testl %ecx, %ecx
	jz tables
e820_scan:
	cmpl $1, 16(%esi)
	jne e820_next
	movl 0(%esi), %eax	/* base lo */
	movl 8(%esi), %edx	/* len lo */
	addl %edx, %eax		/* end lo */
	movl 4(%esi), %edx	/* base hi */
	adcl 12(%esi), %edx	/* end hi */
	cmpl ramtop_hi, %edx
	ja e820_take
	jb e820_next
	cmpl ramtop_lo, %eax
	jbe e820_next
e820_take:
	movl %eax, ramtop_lo
	movl %edx, ramtop_hi
e820_next:
	addl $24, %esi
	loop e820_scan
tables:
	/* PML4 at 0x21000 -> PDPT at 0x22000 -> PD at 0x23000 */
	movl $0x22003, 0x21000
	movl $0x23003, 0x22000
	/* PD: ceil(ramtop / 2 MiB) entries of 2 MiB pages (min 4,
	 * the LMTEST span; cap 512 = the PD page = 1 GiB) */
	movl ramtop_lo, %eax
	movl ramtop_hi, %edx
	addl $0x1fffff, %eax
	adcl $0, %edx
	movl %eax, %ebx
	shrl $21, %ebx
	movl %edx, %eax
	shll $11, %eax
	orl %eax, %ebx
	cmpl $4, %ebx
	jae 1f
	movl $4, %ebx
1:	cmpl $512, %ebx
	jbe 2f
	movl $512, %ebx
2:	movl $0x23000, %edi
	xorl %ecx, %ecx
3:	movl %ecx, %eax
	shll $21, %eax
	orl $0x83, %eax		/* present + rw + PS */
	movl %eax, (%edi,%ecx,8)
	movl $0, 4(%edi,%ecx,8)
	incl %ecx
	cmpl %ebx, %ecx
	jne 3b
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
	ljmp $0x08, $long_entry

	.code64
long_entry:
	movw $0x10, %ax
	movw %ax, %ds
	movw %ax, %es
	movw %ax, %ss
	movq $0x2f000, %rsp
	/* COM1 init: 115200 8n1 */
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
	movq $28, %rcx
	call puthexw
	call putnl
	leaq msg_long(%rip), %rsi
	call puts

	/* ================= PCI enumeration, bus 0 =================
	 * Every device, and every function of a multifunction
	 * device (header-type bit 7) — the PIIX3 carries its IDE
	 * controller at 01.1, invisible to a function-0-only scan. */
	xorl %ebx, %ebx		/* device number */
pci_dev_loop:
	movl %ebx, %eax
	shll $11, %eax
	orl $0x80000000, %eax
	movw $0xcf8, %dx
	outl %eax, %dx
	movw $0xcfc, %dx
	inl %dx, %eax
	movl %eax, %edi		/* fn 0: vendor (lo) | device (hi) */
	cmpw $0xffff, %ax
	je pci_next_dev
	movl %ebx, %eax
	shll $11, %eax
	orl $0x8000000c, %eax	/* register 0x0C: header type */
	movw $0xcf8, %dx
	outl %eax, %dx
	movw $0xcfc, %dx
	inl %dx, %eax
	shrl $16, %eax
	movb %al, hdrtype(%rip)
	xorl %r15d, %r15d	/* function number */
pci_fn_loop:
	cmpl $0, %r15d
	je pci_fn_have		/* fn 0's id is already in edi */
	movl %ebx, %eax
	shll $11, %eax
	movl %r15d, %ecx
	shll $8, %ecx
	orl %ecx, %eax
	orl $0x80000000, %eax
	movw $0xcf8, %dx
	outl %eax, %dx
	movw $0xcfc, %dx
	inl %dx, %eax
	movl %eax, %edi
	cmpw $0xffff, %ax
	je pci_fn_next
pci_fn_have:
	call pci_print_one
pci_fn_next:
	testb $0x80, hdrtype(%rip)
	jz pci_next_dev		/* single-function device */
	incl %r15d
	cmpl $8, %r15d
	jne pci_fn_loop
pci_next_dev:
	incl %ebx
	cmpl $32, %ebx
	jne pci_dev_loop

	/* ================= ATA IDENTIFY ================= */
	movw $0x1f6, %dx
	movb $0xe0, %al		/* master, LBA mode */
	outb %al, %dx
	movw $0x1f7, %dx
ata_w1:
	inb %dx, %al
	testb $0x80, %al		/* BSY */
	jnz ata_w1
	movb $0xec, %al		/* IDENTIFY DEVICE */
	outb %al, %dx
ata_w2:
	inb %dx, %al
	testb $0x01, %al		/* ERR */
	jnz ata_fail
	testb $0x80, %al
	jnz ata_w2
	testb $0x08, %al		/* DRQ */
	jz ata_w2
	leaq idbuf(%rip), %rdi
	movw $0x1f0, %dx
	movl $256, %ecx
ata_rd:
	inw %dx, %ax
	movw %ax, (%rdi)
	addq $2, %rdi
	loop ata_rd
	/* model string: IDENTIFY words 27..46 (bytes 54..93),
	 * byte-swapped within each word, space-trimmed. (Words
	 * 10..19 are the serial number and 23..26 the firmware
	 * revision — the model's neighbours, not the model.) */
	leaq msg_model(%rip), %rsi
	call puts
	leaq idbuf(%rip), %r9
	xorl %ecx, %ecx		/* i */
	xorl %ebx, %ebx		/* last content index + 1 */
model_scan:
	cmpl $40, %ecx
	jae model_print
	movl %ecx, %eax
	xorl $1, %eax
	movzbq 54(%r9,%rax), %rax
	cmpb $0x20, %al
	jbe model_next
	leal 1(%rcx), %ebx
model_next:
	incl %ecx
	jmp model_scan
model_print:
	xorl %ecx, %ecx
model_out:
	cmpl %ebx, %ecx
	jae model_done
	movl %ecx, %eax
	xorl $1, %eax
	movb 54(%r9,%rax), %al
	call putc
	incl %ecx
	jmp model_out
model_done:
	call putnl
	/* LBA28 sector count: words 60 (lo) and 61 (hi) */
	leaq msg_sectors(%rip), %rsi
	call puts
	movzwl 120(%r9), %eax
	movzwl 122(%r9), %edx
	shll $16, %edx
	orl %edx, %eax
	movq $28, %rcx
	call puthexw
	call putnl

	/* ============ ATA read: digest the partition head ============ */
	movl 0x0504, %r12d	/* partition start LBA (MBR's cell) */
	movl %r12d, %r13d
	addl $2048, %r13d	/* read 2048 sectors (1 MiB) */
	movq $0xcbf29ce484222325, %rbp	/* FNV-1a offset basis */
	movq $0x100000001b3, %r8	/* FNV prime */
ata_next_sector:
	movw $0x1f7, %dx
1:	inb %dx, %al
	andb $0xc0, %al
	cmpb $0x40, %al		/* BSY clear, DRDY set */
	jne 1b
	movw $0x1f2, %dx
	movb $1, %al
	outb %al, %dx		/* sector count 1 */
	movl %r12d, %eax
	movw $0x1f3, %dx
	outb %al, %dx		/* LBA 7:0 */
	shrl $8, %eax
	movw $0x1f4, %dx
	outb %al, %dx		/* LBA 15:8 */
	shrl $8, %eax
	movw $0x1f5, %dx
	outb %al, %dx		/* LBA 23:16 */
	shrl $8, %eax
	andb $0x0f, %al
	orb $0xe0, %al
	movw $0x1f6, %dx
	outb %al, %dx		/* drive/head: LBA 27:24 */
	movb $0x20, %al		/* READ SECTORS */
	movw $0x1f7, %dx
	outb %al, %dx
2:	inb %dx, %al
	testb $0x01, %al		/* ERR */
	jnz ata_fail
	testb $0x80, %al
	jnz 2b
	testb $0x08, %al		/* DRQ */
	jz 2b
	movq $0x40000, %rdi	/* scratch buffer */
	movw $0x1f0, %dx
	movl $256, %ecx
3:	inw %dx, %ax
	movw %ax, (%rdi)
	addq $2, %rdi
	loop 3b
	movq $0x40000, %rsi
	xorl %ecx, %ecx
4:	movzbq (%rsi,%rcx), %rdx
	xorq %rdx, %rbp
	imulq %r8, %rbp
	incq %rcx
	cmpq $512, %rcx
	jne 4b
	incl %r12d
	cmpl %r13d, %r12d
	jne ata_next_sector
	movq %rbp, digest(%rip)
	leaq msg_diskdigest(%rip), %rsi
	call puts
	movq digest(%rip), %rax
	movq $60, %rcx
	call puthexw
	call putnl

	/* ============ top-of-RAM pattern test ============ */
	leaq msg_ramtop(%rip), %rsi
	call puts
	movl ramtop_lo(%rip), %eax
	movq $28, %rcx
	call puthexw
	call putnl
	movq ramtop(%rip), %rdi	/* top page = ramtop - 0x1000 */
	subq $0x1000, %rdi
	movq %rdi, toppage(%rip)
	xorl %ecx, %ecx
5:	movl %ecx, %eax
	imull $37, %eax
	addl $11, %eax
	movb %al, (%rdi,%rcx)
	incq %rcx
	cmpq $4096, %rcx
	jne 5b
	movq $0xcbf29ce484222325, %rax
	movq $0x100000001b3, %r8
	movq toppage(%rip), %rsi
	xorl %ecx, %ecx
6:	movzbq (%rsi,%rcx), %rdx
	xorq %rdx, %rax
	imulq %r8, %rax
	incq %rcx
	cmpq $4096, %rcx
	jne 6b
	movq %rax, topdigest(%rip)
	leaq msg_toppage(%rip), %rsi
	call puts
	movq topdigest(%rip), %rax
	movq $60, %rcx
	call puthexw
	leaq msg_at(%rip), %rsi
	call puts
	movl toppage(%rip), %eax
	movq $28, %rcx
	call puthexw
	call putnl

	/* ================= RTC via CMOS ================= */
	/* wait for update-in-progress to clear (bounded) */
	movl $1000000, %ecx
rtc_uip:
	movb $0x0a, %al
	movw $0x70, %dx
	outb %al, %dx
	movw $0x71, %dx
	inb %dx, %al
	testb $0x80, %al
	jz rtc_read
	loop rtc_uip
rtc_read:
	leaq rtbuf(%rip), %rdi
	call read_rtc_set
	leaq rtbuf2(%rip), %rdi
	call read_rtc_set
	/* if the two reads straddle a second tick, read again */
	leaq rtbuf(%rip), %rsi
	leaq rtbuf2(%rip), %rdi
	movl $7, %ecx
	repz cmpsb
	je rtc_stable
	leaq rtbuf2(%rip), %rsi
	leaq rtbuf(%rip), %rdi
	movl $7, %ecx
	rep movsb
	jmp rtc_read
rtc_stable:
	/* register B: bit 2 = binary mode, bit 1 = 24-hour mode */
	movb $0x0b, %al
	movw $0x70, %dx
	outb %al, %dx
	movw $0x71, %dx
	inb %dx, %al
	movb %al, rtc_b(%rip)
	/* hour PM handling in 12-hour mode, before conversion */
	xorl %ebx, %ebx		/* pm flag */
	testb $0x02, %al
	jnz rtc_conv
	movb rtbuf+2(%rip), %al
	movb %al, %bl
	andb $0x80, %bl		/* PM bit */
	andb $0x7f, %al
	movb %al, rtbuf+2(%rip)
rtc_conv:
	movb rtc_b(%rip), %al
	testb $0x04, %al	/* binary mode: no BCD conversion */
	jnz rtc_fixup
	leaq rtbuf(%rip), %rsi
	xorl %ecx, %ecx
bcd_loop:
	movzbq (%rsi,%rcx), %rax
	movq %rax, %rdx
	shrq $4, %rdx
	imulq $10, %rdx
	andq $0x0f, %rax
	addq %rdx, %rax
	movb %al, (%rsi,%rcx)
	incq %rcx
	cmpq $7, %rcx
	jne bcd_loop
	/* 12-hour fixups on the converted hour */
rtc_fixup:
	movb rtc_b(%rip), %al
	testb $0x02, %al
	jnz rtc_century
	movb rtbuf+2(%rip), %al
	testb %bl, %bl
	jz rtc_am
	cmpb $12, %al
	je rtc_century
	addb $12, %al
	movb %al, rtbuf+2(%rip)
	jmp rtc_century
rtc_am:
	cmpb $12, %al
	jne rtc_century
	movb $0, rtbuf+2(%rip)
rtc_century:
	cmpb $0, rtbuf+6(%rip)
	jne rtc_print
	movb $20, rtbuf+6(%rip)	/* a zero century reads as 20 */
rtc_print:
	leaq msg_rtc(%rip), %rsi
	call puts
	movb rtbuf+6(%rip), %al	/* century */
	call putdec2
	movb rtbuf+5(%rip), %al	/* year */
	call putdec2
	movb $'-', %al
	call putc
	movb rtbuf+4(%rip), %al	/* month */
	call putdec2
	movb $'-', %al
	call putc
	movb rtbuf+3(%rip), %al	/* day */
	call putdec2
	movb $' ', %al
	call putc
	movb rtbuf+2(%rip), %al	/* hour */
	call putdec2
	movb $':', %al
	call putc
	movb rtbuf+1(%rip), %al	/* minute */
	call putdec2
	movb $':', %al
	call putc
	movb rtbuf+0(%rip), %al	/* second */
	call putdec2
	call putnl

	/* ================= VGA + PASS ================= */
	movq $0xb8000, %rdi
	leaq vgastr(%rip), %rsi
	xorl %ecx, %ecx
7:	movb (%rsi,%rcx), %al
	testb %al, %al
	jz 8f
	movb %al, (%rdi)
	movb $0x07, 1(%rdi)
	addq $2, %rdi
	incq %rcx
	jmp 7b
8:	leaq msg_vga(%rip), %rsi
	call puts
	leaq msg_pass(%rip), %rsi
	call puts
	movq digest(%rip), %rax
	movq $60, %rcx
	call puthexw
	call putnl
halt_loop:
	hlt
	jmp halt_loop

ata_fail:
	leaq msg_atafail(%rip), %rsi
	call puts
	jmp halt_loop

/* print one PCI device line: edi = id dword, ebx = device,
 * r15d = function. "PCI <dev>.<fn> <vendor>:<device> C<class>" */
pci_print_one:
	pushq %rbx
	pushq %r15
	leaq msg_pci(%rip), %rsi
	call puts
	movl %ebx, %eax
	movq $4, %rcx
	call puthexw		/* device, 2 digits */
	movb $'.', %al
	call putc
	movl %r15d, %eax
	movq $0, %rcx
	call puthexw		/* function, 1 digit */
	movb $' ', %al
	call putc
	movl %edi, %eax
	movq $12, %rcx
	call puthexw		/* vendor */
	movb $':', %al
	call putc
	movl %edi, %eax
	shrl $16, %eax
	movq $12, %rcx
	call puthexw		/* device id */
	movb $' ', %al
	call putc
	movb $'C', %al
	call putc
	movl %ebx, %eax
	shll $11, %eax
	movl %r15d, %ecx
	shll $8, %ecx
	orl %ecx, %eax
	orl $0x80000008, %eax	/* register 0x08: class code */
	movw $0xcf8, %dx
	outl %eax, %dx
	movw $0xcfc, %dx
	inl %dx, %eax
	shrl $24, %eax		/* base class */
	movq $4, %rcx
	call puthexw
	call putnl
	popq %r15
	popq %rbx
	ret

/* read one RTC register set (7 regs from rtc_regs) into RDI */
read_rtc_set:
	pushq %rbx
	pushq %rcx
	leaq rtc_regs(%rip), %rbx
	xorl %ecx, %ecx
1:	movb (%rbx,%rcx), %al
	movw $0x70, %dx
	outb %al, %dx
	movw $0x71, %dx
	inb %dx, %al
	movb %al, (%rdi,%rcx)
	incq %rcx
	cmpq $7, %rcx
	jne 1b
	popq %rcx
	popq %rbx
	ret

/* serial helpers (COM1 0x3F8, poll LSR THRE) */
putc:				/* al = byte */
	pushq %rax
	pushq %rdx
	pushq %r8
	movb %al, %r8b
1:	movw $0x3fd, %dx
	inb %dx, %al
	testb $0x20, %al
	jz 1b
	movw $0x3f8, %dx
	movb %r8b, %al
	outb %al, %dx
	popq %r8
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
puthexw:			/* rax = value, rcx = top shift
				 * (60/28/12/4 -> 16/8/4/2 digits) */
	pushq %rbx
	pushq %rcx
	pushq %rdx
	movq %rax, %rbx
1:	movq %rbx, %rax
	shrq %cl, %rax
	andq $0xf, %rax
	leaq hexdig(%rip), %rdx
	movb (%rdx,%rax), %al
	call putc
	subq $4, %rcx
	jns 1b
	popq %rdx
	popq %rcx
	popq %rbx
	ret
putdec2:			/* al = binary 0..99 -> two digits */
	pushq %rax
	pushq %rcx
	pushq %rdx
	andq $0xff, %rax
	xorq %rdx, %rdx
	movq $10, %rcx
	divq %rcx		/* rax = tens, rdx = ones */
	pushq %rdx
	addb $'0', %al
	call putc
	popq %rax
	addb $'0', %al
	call putc
	popq %rdx
	popq %rcx
	popq %rax
	ret

	.data
msg_boot:	.asciz "SYSBOOT BOOT\r\n"
msg_vendor:	.asciz "CPUID VENDOR="
msg_max:	.asciz " MAX="
msg_long:	.asciz "LONGMODE OK\r\n"
msg_pci:	.asciz "PCI "
msg_model:	.asciz "ATA MODEL="
msg_sectors:	.asciz "ATA SECTORS="
msg_diskdigest:	.asciz "DISKDIGEST="
msg_ramtop:	.asciz "RAMTOP="
msg_toppage:	.asciz "TOPPAGE="
msg_at:		.asciz " AT="
msg_rtc:	.asciz "RTC "
msg_vga:	.asciz "VGA OK\r\n"
msg_pass:	.asciz "SYSBOOT PASS "
msg_atafail:	.asciz "SYSBOOT ATAFAIL\r\n"
vgastr:		.asciz "SYSBOOT VGA OK"
hexdig:		.ascii "0123456789abcdef"
rtc_regs:	.byte 0x00, 0x02, 0x04, 0x07, 0x08, 0x09, 0x32
		/*        sec   min   hour  day   mon   year  century */
vendor:		.space 12
		.byte 0
maxleaf:	.long 0
		.align 8
ramtop:
ramtop_lo:	.long 0
ramtop_hi:	.long 0
digest:		.quad 0
topdigest:	.quad 0
toppage:	.quad 0
rtc_b:		.byte 0
hdrtype:	.byte 0
rtbuf:		.space 8
rtbuf2:		.space 8
idbuf:		.space 512
gdt:
	.quad 0
	.quad 0x00209a0000000000	/* 64-bit code: L=1, P=1, type A */
	.quad 0x00cf92000000ffff	/* data */
gdt_ptr:
	.word gdt_ptr - gdt - 1
	.long gdt
