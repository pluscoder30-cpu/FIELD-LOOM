    .code16
    .globl _start
_start:
    xor %ax, %ax
    mov %ax, %ds
    mov $0x3f9, %dx
    mov $0x00, %al
    out %al, %dx
    mov $0x3fb, %dx
    mov $0x80, %al
    out %al, %dx
    mov $0x3f8, %dx
    mov $0x01, %al
    out %al, %dx
    mov $0x3f9, %dx
    mov $0x00, %al
    out %al, %dx
    mov $0x3fb, %dx
    mov $0x03, %al
    out %al, %dx
    mov $0x3fc, %dx
    mov $0x0b, %al
    out %al, %dx
    mov $0x3fa, %dx
    mov $0xc7, %al
    out %al, %dx
loop:
    mov $0x3fd, %dx
    in %dx, %al
    test $0x01, %al
    jz loop
    mov $0x3f8, %dx
    in %dx, %al
    mov %al, %bl
wait_thre:
    mov $0x3fd, %dx
    in %dx, %al
    test $0x20, %al
    jz wait_thre
    mov %bl, %al
    mov $0x3f8, %dx
    out %al, %dx
    jmp loop
    .fill 510 - (. - _start), 1, 0
    .word 0xaa55
