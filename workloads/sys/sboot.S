/* SYSBOOT stage 1 — the MBR. A real hard-disk boot chain's first
 * hop, doing what real MBR code does (and what LMTEST's single
 * boot sector does not):
 *
 *   - initialised by the BIOS at physical 0x7C00 (DL = boot drive)
 *   - initialises COM1 itself and signs on
 *   - RELOCATES itself to 0x0600 (linked at 0x0600; the first
 *     instructions use immediates only, no absolute references,
 *     until the far jump into the relocated copy)
 *   - parses the partition table, finds the bootable (0x80)
 *     partition, records its start LBA at physical 0x0504 and
 *     the boot drive at 0x0500 for the later stages
 *   - loads the partition's boot sector (VBR) to 0x7C00 via BIOS
 *     int 13h EDD (AH=42h) and jumps to it
 *
 * Scratch cells (fixed physical addresses, below the relocated
 * MBR): 0x0500 boot drive byte, 0x0504 partition start LBA
 * (dword), 0x0508 partition sector count (dword). */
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
	movb %dl, 0x0500	/* boot drive, fixed cell (no labels yet) */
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
	/* relocate: copy this sector 0x7C00 -> 0x0600 */
	movw $0x7c00, %si
	movw $0x0600, %di
	movw $256, %cx
	rep movsw
	/* far jump into the relocated copy (hand-encoded ptr16:16;
	 * labels are 0x0600-based, i.e. already the runtime
	 * addresses of the copy) */
	.byte 0xea
	.word relocated
	.word 0x0000
relocated:
	movw $msg_mbr, %si
	call puts16
	/* geometry for the CHS fallback (int 13h AH=08): heads at
	 * 0x0526, sectors/track at 0x0524. Real boot chains carry
	 * this fallback — under El Torito CD emulation both BIOSes
	 * here refuse EDD reads on the emulated drive, and CHS is
	 * the road that remains (measured 2026-12-09). */
	movb 0x0500, %dl
	movb $0x08, %ah
	int $0x13
	jc geom_default
	movzbw %dh, %ax
	incw %ax
	movw %ax, 0x0526	/* heads = max head + 1 */
	movb %cl, %al
	andb $0x3f, %al
	movzbw %al, %ax
	movw %ax, 0x0524	/* sectors per track */
	jmp geom_done
geom_default:
	movw $16, 0x0526
	movw $63, 0x0524
geom_done:
	/* scan the partition table for a bootable entry */
	movw $ptab, %si
	movw $4, %cx
scan:
	cmpb $0x80, (%si)
	je found
	addw $16, %si
	loop scan
	movw $msg_nopart, %si
	call puts16
1:	hlt
	jmp 1b
found:
	movl 8(%si), %eax	/* partition start LBA */
	movl %eax, 0x0504
	movl 12(%si), %eax	/* partition sector count */
	movl %eax, 0x0508
	/* build the DAP in scratch memory at 0x0510 (the sector
	 * itself has no room: code + messages + the table fill it) */
	movb $0x10, 0x0510
	movb $0, 0x0511
	movw $1, 0x0512		/* 1 sector */
	movw $0x7c00, 0x0514	/* buffer offset */
	movw $0, 0x0516		/* buffer segment */
	movl 0x0504, %eax
	movl %eax, 0x0518	/* LBA low */
	movl $0, 0x051c		/* LBA high */
	/* load the VBR (1 sector at the partition start) to 0x7C00 */
	movw $0x0510, %si
	movb 0x0500, %dl
	movb $0x42, %ah
	int $0x13
	jnc vbr_loaded
	/* EDD refused (the El Torito emulation case): CHS road */
	movl 0x0504, %eax
	movl %eax, 0x0520	/* current LBA cell */
	movw $0x7c00, %bx	/* ES=0: buffer 0x0000:0x7C00 */
	call read1
	jc disk_fail
vbr_loaded:
	.byte 0xea		/* far jump to the VBR */
	.word 0x7c00
	.word 0x0000
disk_fail:
	movw $msg_fail, %si
	call puts16
1:	hlt
	jmp 1b

/* read1: read ONE sector by CHS (int 13h AH=02). LBA in the
 * cell at 0x0520 (dword); geometry in the cells at 0x0524
 * (sectors/track) and 0x0526 (heads); drive at 0x0500; buffer
 * ES:BX (caller-set). Carry set on failure. */
read1:
	pushw %bx
	movl 0x0520, %eax
	movzwl 0x0524, %ecx
	movzwl 0x0526, %edx
	imull %edx, %ecx	/* ecx = heads * spt */
	xorl %edx, %edx
	divl %ecx		/* eax = cylinder, edx = remainder */
	pushl %eax		/* save cylinder */
	movl %edx, %eax
	movzwl 0x0524, %ecx
	xorl %edx, %edx
	divl %ecx		/* eax = head, edx = sector - 1 */
	movb %al, %dh		/* DH = head */
	incl %edx		/* edx = sector */
	popl %ecx		/* cylinder */
	movb %cl, %ch		/* CH = cylinder low byte */
	shrl $2, %ecx
	andb $0xc0, %cl
	orb %dl, %cl		/* CL = sector | cylinder high bits */
	movb 0x0500, %dl	/* DL = drive */
	popw %bx
	movw $0x0201, %ax	/* AH=02, AL=1 sector */
	int $0x13
	ret

/* serial helpers (COM1 0x3F8, poll LSR THRE) */
putc16:				/* al = byte; preserves ax/dx */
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
puts16:				/* si = zstring */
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

msg_mbr:	.asciz "SYSBOOT MBR\r\n"
msg_nopart:	.asciz "SYSBOOT NOPART\r\n"
msg_fail:	.asciz "SYSBOOT MBR DISKFAIL\r\n"

	.org 0x1be
ptab:
	.space 64, 0		/* partition table — written by the
				 * image builder (build-sysboot.py) */
	.org 510
	.word 0xaa55
