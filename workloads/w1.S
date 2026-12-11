# W1 — deterministic RV32IMA guest workload for mini-rv32ima equivalence.
# Exercises: ALU/M-extension arithmetic (incl. div-by-zero), control flow,
# subroutines, all load/store widths and signs, RV32A atomics, CSR access,
# ecall traps through a guest handler, the CLINT timer interrupt through
# WFI, and syscon power-off. All output goes to the UART at 0x10000000.
# Deterministic under the emulator's locked time base (-l): the timer is
# driven by the cycle count in both the stock and converted builds.

_start:
    li sp, 0x80100000
    la t0, trap_handler
    csrw mtvec, t0

    la a0, s_w1
    jal ra, puts

    # --- Test 1: M-extension arithmetic ---
    li t0, 123456789
    li t1, 987654321
    mul t2, t0, t1
    la a0, s_mul
    jal ra, puts
    mv a0, t2
    jal ra, phex
    mulh t2, t0, t1
    la a0, s_mulh
    jal ra, puts
    mv a0, t2
    jal ra, phex
    div t2, t0, t1
    la a0, s_div
    jal ra, puts
    mv a0, t2
    jal ra, phex
    rem t2, t0, t1
    la a0, s_rem
    jal ra, puts
    mv a0, t2
    jal ra, phex
    divu t2, t0, zero
    la a0, s_div0
    jal ra, puts
    mv a0, t2
    jal ra, phex
    remu t2, t0, zero
    la a0, s_rem0
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 2: fib(25) via subroutine ---
    li a0, 25
    jal ra, fib
    mv t2, a0
    la a0, s_fib
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 3: loads/stores, all widths and signs ---
    la t0, buf
    li t1, 0xDEADBEEF
    sw t1, 0(t0)
    li t1, 0x80
    sb t1, 4(t0)
    li t1, 0x8001
    sh t1, 6(t0)
    lb t2, 4(t0)
    la a0, s_lb
    jal ra, puts
    mv a0, t2
    jal ra, phex
    lbu t2, 4(t0)
    la a0, s_lbu
    jal ra, puts
    mv a0, t2
    jal ra, phex
    lh t2, 6(t0)
    la a0, s_lh
    jal ra, puts
    mv a0, t2
    jal ra, phex
    lhu t2, 6(t0)
    la a0, s_lhu
    jal ra, puts
    mv a0, t2
    jal ra, phex
    lw t2, 0(t0)
    la a0, s_lw
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 4: atomics ---
    la t0, ctr
    sw zero, 0(t0)
    li t1, 100
atomic_loop:
    lr.w t2, 0(t0)
    addi t2, t2, 1
    sc.w t3, t2, 0(t0)
    bne t3, zero, atomic_loop
    addi t1, t1, -1
    bne t1, zero, atomic_loop
    li t1, 7
    amoadd.w t2, t1, 0(t0)
    li t1, 0x1234
    amoswap.w t2, t1, 0(t0)
    la a0, s_amo
    jal ra, puts
    mv a0, t2
    jal ra, phex
    lw t2, 0(t0)
    la a0, s_ctr
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 5: CSRs ---
    csrr t2, misa
    la a0, s_misa
    jal ra, puts
    mv a0, t2
    jal ra, phex
    li t1, 0xCAFEBABE
    csrw mscratch, t1
    csrr t2, mscratch
    la a0, s_scr
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 6: ecall x3 through the guest trap handler ---
    ecall
    ecall
    ecall
    la t0, ecalls
    lw t2, 0(t0)
    la a0, s_ecall
    jal ra, puts
    mv a0, t2
    jal ra, phex

    # --- Test 7: CLINT timer interrupt through WFI ---
    li t0, 0x1100bff8
    lw t1, 0(t0)          # mtime low
    lw t2, 4(t0)          # mtime high
    li t0, 0x11004000
    addi t1, t1, 3000
    sw t1, 0(t0)          # timermatch low
    sw t2, 4(t0)          # timermatch high
    li t1, 0x80
    csrrs zero, mie, t1   # MTIE on
    li t1, 0x8
    csrrs zero, mstatus, t1  # MIE on
    wfi
    la t0, fired
    lw t2, 0(t0)
    la a0, s_tf
    jal ra, puts
    mv a0, t2
    jal ra, phex

    la a0, s_done
    jal ra, puts
    li t0, 0x11100000
    li t1, 0x5555
    sw t1, 0(t0)          # syscon power-off
    j _start              # never reached

# fib(a0 = n) -> a0 = fib(n), iterative; clobbers t0-t3, keeps ra in s0
fib:
    mv s0, ra
    li t0, 0
    li t1, 1
    mv t2, a0
fib_loop:
    beq t2, zero, fib_done
    add t3, t0, t1
    mv t0, t1
    mv t1, t3
    addi t2, t2, -1
    j fib_loop
fib_done:
    mv a0, t0
    mv ra, s0
    ret

# putc(a0 = byte): clobbers t4
putc:
    li t4, 0x10000000
    sb a0, 0(t4)
    ret

# puts(a0 = ptr): clobbers t4, t5; keeps ra in s1
puts:
    mv s1, ra
    mv t5, a0
puts_loop:
    lb t4, 0(t5)
    beq t4, zero, puts_done
    mv a0, t4
    jal ra, putc
    addi t5, t5, 1
    j puts_loop
puts_done:
    mv ra, s1
    ret

# phex(a0 = value): prints 8 hex digits + newline; clobbers t4, t5, t6, a1
phex:
    mv s1, ra
    mv t5, a0
    li t6, 28
phex_loop:
    srl t4, t5, t6
    andi t4, t4, 15
    li a1, 10
    blt t4, a1, phex_digit
    addi a0, t4, 87       # 'a' - 10
    j phex_out
phex_digit:
    addi a0, t4, 48       # '0'
phex_out:
    jal ra, putc
    addi t6, t6, -4
    bge t6, zero, phex_loop
    li a0, 10
    jal ra, putc
    mv ra, s1
    ret

# Trap handler: ecall (mcause 11) counts and advances mepc past the
# ecall; timer interrupt (mcause 0x80000007) records and pushes the
# match to the far future — for interrupts this core already sets mepc
# past the interrupted WFI, so mepc is NOT advanced again. Anything
# else advances mepc to skip the faulting instruction.
trap_handler:
    csrr t0, mcause
    li t1, 11
    beq t0, t1, th_ecall
    li t1, 0x80000007
    beq t0, t1, th_timer
    j th_skip
th_ecall:
    la t0, ecalls
    lw t1, 0(t0)
    addi t1, t1, 1
    sw t1, 0(t0)
th_skip:
    csrr t0, mepc
    addi t0, t0, 4
    csrw mepc, t0
    mret
th_timer:
    la t0, fired
    li t1, 1
    sw t1, 0(t0)
    li t0, 0x11004000
    li t1, 0xffffffff
    sw t1, 0(t0)
    sw t1, 4(t0)
    mret

s_w1:    .asciz "W1-TEST\n"
s_mul:   .asciz "MUL="
s_mulh:  .asciz "MULH="
s_div:   .asciz "DIV="
s_rem:   .asciz "REM="
s_div0:  .asciz "DIV0="
s_rem0:  .asciz "REM0="
s_fib:   .asciz "FIB="
s_lb:    .asciz "LB="
s_lbu:   .asciz "LBU="
s_lh:    .asciz "LH="
s_lhu:   .asciz "LHU="
s_lw:    .asciz "LW="
s_amo:   .asciz "AMOOLD="
s_ctr:   .asciz "CTR="
s_misa:  .asciz "MISA="
s_scr:   .asciz "SCR="
s_ecall: .asciz "ECALLS="
s_tf:    .asciz "TFIRED="
s_done:  .asciz "DONE\n"

    .align 2
buf:     .space 64
ctr:     .word 0
ecalls:  .word 0
fired:   .word 0
