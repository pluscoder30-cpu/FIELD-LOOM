/* LMTEST boot sector — GNU as, .code16. Loads the kernel (32 sectors
 * from LBA 1) to physical 0x10000 via BIOS int 13h EDD (AH=42h, the
 * path a real hard-disk bootloader takes on Bochs BIOS), then
 * far-jumps to it. The kernel performs protected/long-mode entry. */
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
	movb %dl, bootdrv
	movw $dap, %si
	movb bootdrv, %dl
	movb $0x42, %ah
	int $0x13
	jc disk_fail
	/* enter protected mode with this sector's own GDT, then jump
	 * flat to the kernel's 32-bit entry at physical 0x10000 */
	cli
	lgdt bgdt_ptr
	movl %cr0, %eax
	orl $1, %eax
	movl %eax, %cr0
	.byte 0x66, 0xea	/* jmp far ptr32:48 (hand-encoded: a
				 * 16-bit ljmp cannot name 0x10000) */
	.long 0x10000
	.word 0x08
disk_fail:
	movw $failmsg, %si
1:	lodsb
	testb %al, %al
	jz 2f
	movb $0x0e, %ah
	int $0x10
	jmp 1b
2:	hlt
	jmp 2b
failmsg: .asciz "LMTEST DISK FAIL\r\n"
bootdrv: .byte 0
	.org 0x90
dap:
	.byte 0x10		/* packet size */
	.byte 0
	.word 32		/* sectors to load */
	.word 0x0000		/* buffer offset */
	.word 0x1000		/* buffer segment */
	.long 1			/* LBA low */
	.long 0			/* LBA high */
bgdt:
	.quad 0
	.quad 0x00cf9a000000ffff	/* 32-bit code, flat */
	.quad 0x00cf92000000ffff	/* data, flat */
bgdt_ptr:
	.word bgdt_ptr - bgdt - 1
	.long bgdt			/* labels are already absolute (linked at 0x7c00) */
	.org 510
	.word 0xaa55
