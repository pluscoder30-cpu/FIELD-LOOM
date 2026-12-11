#!/usr/bin/env python3
"""Minimal two-pass RV32IMA assembler for the field-vm test workload (W1).

Written because this machine has no RISC-V cross-compiler: the workload
binary must be identical bytes for the baseline (stock C emulator) and
the converted build, so it is assembled here from source, deterministically.
Supports the instruction forms W1 uses, labels, and a few pseudo-ops.
"""
import re
import struct
import sys

REGS = {f"x{i}": i for i in range(32)}
REGS.update({
    "zero": 0, "ra": 1, "sp": 2, "gp": 3, "tp": 4,
    "t0": 5, "t1": 6, "t2": 7, "s0": 8, "fp": 8, "s1": 9,
    "a0": 10, "a1": 11, "a2": 12, "a3": 13, "a4": 14, "a5": 15, "a6": 16, "a7": 17,
    "s2": 18, "s3": 19, "s4": 20, "s5": 21, "s6": 22, "s7": 23,
    "s8": 24, "s9": 25, "s10": 26, "s11": 27, "t3": 28, "t4": 29, "t5": 30, "t6": 31,
})
CSRS = {"mscratch": 0x340, "mtvec": 0x305, "mie": 0x304, "mip": 0x344,
        "mepc": 0x341, "mstatus": 0x300, "mcause": 0x342, "mtval": 0x343,
        "cycle": 0xC00, "mvendorid": 0xF11, "misa": 0x301}


def r_ins(op, f3, f7, rd, rs1, rs2):
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op


def i_ins(op, f3, rd, rs1, imm):
    return ((imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op


def s_ins(op, f3, rs1, rs2, imm):
    return (((imm >> 5) & 0x7F) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | ((imm & 0x1F) << 7) | op


def b_ins(op, f3, rs1, rs2, imm):
    return (((imm >> 12) & 1) << 31) | (((imm >> 5) & 0x3F) << 25) | (rs2 << 20) | (rs1 << 15) | \
        (f3 << 12) | (((imm >> 1) & 0xF) << 8) | (((imm >> 11) & 1) << 7) | op


def u_ins(op, rd, imm20):
    return ((imm20 & 0xFFFFF) << 12) | (rd << 7) | op


def j_ins(op, rd, imm):
    return (((imm >> 20) & 1) << 31) | (((imm >> 1) & 0x3FF) << 21) | (((imm >> 11) & 1) << 20) | \
        (((imm >> 12) & 0xFF) << 12) | (rd << 7) | op


class Asm:
    def __init__(self):
        self.labels = {}
        self.items = []  # (addr, kind, payload)

    def parse_int(self, tok):
        tok = tok.strip()
        if tok in self.labels:
            return self.labels[tok]
        return int(tok, 0)

    def assemble(self, text):
        # pass 1: labels + sizes
        addr = 0
        lines = []
        for raw in text.splitlines():
            line = raw.split("#")[0].strip()
            if not line:
                continue
            while ":" in line:
                lab, line = line.split(":", 1)
                self.labels[lab.strip()] = addr
                line = line.strip()
                if not line:
                    break
            if not line:
                continue
            lines.append((addr, line))
            if line.startswith(".asciz"):
                addr += len(self.parse_asciz(line)) + 1
            elif line.startswith(".word"):
                addr += 4 * len(line[5:].split(","))
            elif line.startswith(".byte"):
                vals = [v for v in line[5:].split(",") if v.strip()]
                addr += len(vals)
            elif line.startswith(".space"):
                addr += int(line[6:].strip(), 0)
            elif line.startswith(".align"):
                n = int(line[6:].strip(), 0)
                addr = (addr + (1 << n) - 1) & ~((1 << n) - 1)
            elif line.split()[0] in ("li", "la"):
                addr += 8  # two-instruction pseudo-ops
            else:
                addr += 4
        # pass 2: encode
        out = bytearray()
        for addr, line in lines:
            if line.startswith(".align"):
                n = int(line[6:].strip(), 0)
                target = (addr + (1 << n) - 1) & ~((1 << n) - 1)
                out.extend(b"\x00" * (target - len(out)))
                continue
            if len(out) < addr:
                out.extend(b"\x00" * (addr - len(out)))
            out.extend(self.encode(addr, line))
        return bytes(out)

    def parse_asciz(self, line):
        m = re.search(r'"((?:[^"\\]|\\.)*)"', line)
        s = m.group(1)
        return s.encode("utf-8").decode("unicode_escape").encode("latin1")

    def encode(self, addr, line):
        if line.startswith(".asciz"):
            return self.parse_asciz(line) + b"\x00"
        parts = line.replace(",", " ").split()
        mn, args = parts[0], parts[1:]
        R = lambda t: REGS[t]
        if mn.startswith(".word"):
            return b"".join(struct.pack("<I", self.parse_int(v) & 0xFFFFFFFF) for v in args)
        if mn.startswith(".byte"):
            return bytes(self.parse_int(v) & 0xFF for v in args)
        if mn.startswith(".space"):
            return b"\x00" * int(args[0], 0)
        if mn == "nop":
            return struct.pack("<I", i_ins(0x13, 0, 0, 0, 0))
        if mn == "mv":
            return struct.pack("<I", i_ins(0x13, 0, R(args[0]), R(args[1]), 0))
        if mn == "ret":
            return struct.pack("<I", i_ins(0x67, 0, 0, 1, 0))
        if mn == "j":
            return struct.pack("<I", j_ins(0x6F, 0, self.parse_int(args[0]) - addr))
        if mn == "li":
            rd, val = R(args[0]), self.parse_int(args[1])
            val &= 0xFFFFFFFF
            if val & 0x80000000:
                val -= 0x100000000
            hi = (val + 0x800) >> 12
            lo = val - (hi << 12)
            return struct.pack("<I", u_ins(0x37, rd, hi)) + struct.pack("<I", i_ins(0x13, 0, rd, rd, lo))
        if mn == "la":
            # only used with pc-relative within this small image: auipc+addi
            rd, target = R(args[0]), self.parse_int(args[1])
            rel = target - addr
            hi = (rel + 0x800) >> 12
            lo = rel - (hi << 12)
            return struct.pack("<I", u_ins(0x17, rd, hi)) + struct.pack("<I", i_ins(0x13, 0, rd, rd, lo))
        if mn in ("lui",):
            return struct.pack("<I", u_ins(0x37, R(args[0]), self.parse_int(args[1])))
        if mn in ("auipc",):
            return struct.pack("<I", u_ins(0x17, R(args[0]), self.parse_int(args[1])))
        if mn == "jal":
            if len(args) == 1:
                return struct.pack("<I", j_ins(0x6F, 1, self.parse_int(args[0]) - addr))
            return struct.pack("<I", j_ins(0x6F, R(args[0]), self.parse_int(args[1]) - addr))
        if mn == "jalr":
            m = re.match(r"(-?\w+)\((\w+)\)", args[1])
            return struct.pack("<I", i_ins(0x67, 0, R(args[0]), R(m.group(2)), int(m.group(1), 0)))
        if mn in ("beq", "bne", "blt", "bge", "bltu", "bgeu"):
            f3 = {"beq": 0, "bne": 1, "blt": 4, "bge": 5, "bltu": 6, "bgeu": 7}[mn]
            return struct.pack("<I", b_ins(0x63, f3, R(args[0]), R(args[1]), self.parse_int(args[2]) - addr))
        if mn in ("lb", "lh", "lw", "lbu", "lhu"):
            f3 = {"lb": 0, "lh": 1, "lw": 2, "lbu": 4, "lhu": 5}[mn]
            m = re.match(r"(-?\w+)\((\w+)\)", args[1])
            return struct.pack("<I", i_ins(0x03, f3, R(args[0]), R(m.group(2)), int(m.group(1), 0)))
        if mn in ("sb", "sh", "sw"):
            f3 = {"sb": 0, "sh": 1, "sw": 2}[mn]
            m = re.match(r"(-?\w+)\((\w+)\)", args[1])
            return struct.pack("<I", s_ins(0x23, f3, R(m.group(2)), R(args[0]), int(m.group(1), 0)))
        if mn in ("addi", "slti", "sltiu", "xori", "ori", "andi"):
            f3 = {"addi": 0, "slti": 2, "sltiu": 3, "xori": 4, "ori": 6, "andi": 7}[mn]
            return struct.pack("<I", i_ins(0x13, f3, R(args[0]), R(args[1]), self.parse_int(args[2])))
        if mn in ("slli", "srli", "srai"):
            f3 = {"slli": 1, "srli": 5, "srai": 5}[mn]
            f7 = 0x20 if mn == "srai" else 0
            return struct.pack("<I", r_ins(0x13, f3, f7, R(args[0]), R(args[1]), self.parse_int(args[2]) & 0x1F))
        if mn in ("add", "sub", "sll", "slt", "sltu", "xor", "srl", "sra", "or", "and",
                   "mul", "mulh", "mulhsu", "mulhu", "div", "divu", "rem", "remu"):
            if mn in ("mul", "mulh", "mulhsu", "mulhu", "div", "divu", "rem", "remu"):
                f3 = {"mul": 0, "mulh": 1, "mulhsu": 2, "mulhu": 3, "div": 4, "divu": 5, "rem": 6, "remu": 7}[mn]
                return struct.pack("<I", r_ins(0x33, f3, 1, R(args[0]), R(args[1]), R(args[2])))
            f3 = {"add": 0, "sub": 0, "sll": 1, "slt": 2, "sltu": 3, "xor": 4, "srl": 5, "sra": 5, "or": 6, "and": 7}[mn]
            f7 = 0x20 if mn in ("sub", "sra") else 0
            return struct.pack("<I", r_ins(0x33, f3, f7, R(args[0]), R(args[1]), R(args[2])))
        if mn == "fence":
            return struct.pack("<I", i_ins(0x0F, 0, 0, 0, 0))
        if mn == "ecall":
            return struct.pack("<I", i_ins(0x73, 0, 0, 0, 0))
        if mn == "ebreak":
            return struct.pack("<I", i_ins(0x73, 0, 0, 0, 1))
        if mn == "mret":
            return struct.pack("<I", i_ins(0x73, 0, 0, 0, 0x302))
        if mn == "wfi":
            return struct.pack("<I", i_ins(0x73, 0, 0, 0, 0x105))
        if mn in ("csrrw", "csrrs", "csrrc"):
            f3 = {"csrrw": 1, "csrrs": 2, "csrrc": 3}[mn]
            csr = CSRS[args[1]] if args[1] in CSRS else int(args[1], 0)
            return struct.pack("<I", i_ins(0x73, f3, R(args[0]), R(args[2]), csr))
        if mn in ("csrrwi", "csrrsi", "csrrci"):
            f3 = {"csrrwi": 5, "csrrsi": 6, "csrrci": 7}[mn]
            csr = CSRS[args[1]] if args[1] in CSRS else int(args[1], 0)
            return struct.pack("<I", i_ins(0x73, f3, R(args[0]), int(args[2], 0), csr))
        if mn in ("csrr",):
            csr = CSRS[args[1]] if args[1] in CSRS else int(args[1], 0)
            return struct.pack("<I", i_ins(0x73, 2, R(args[0]), 0, csr))
        if mn in ("csrw",):
            csr = CSRS[args[0]] if args[0] in CSRS else int(args[0], 0)
            return struct.pack("<I", i_ins(0x73, 1, 0, R(args[1]), csr))
        if mn in ("lr.w", "sc.w"):
            f7 = 0x08 if mn == "lr.w" else 0x0C
            m = re.match(r"(-?\w+)\((\w+)\)", args[1]) if mn == "lr.w" else re.match(r"(-?\w+)\((\w+)\)", args[2])
            if mn == "lr.w":
                return struct.pack("<I", r_ins(0x2F, 2, f7, R(args[0]), R(m.group(2)), 0))
            return struct.pack("<I", r_ins(0x2F, 2, f7, R(args[0]), R(m.group(2)), R(args[1])))
        if mn in ("amoadd.w", "amoswap.w", "amoxor.w", "amoand.w", "amoor.w",
                   "amomin.w", "amomax.w", "amominu.w", "amomaxu.w"):
            irmid = {"amoadd.w": 0, "amoswap.w": 1, "amoxor.w": 4, "amoand.w": 12,
                     "amoor.w": 8, "amomin.w": 16, "amomax.w": 20, "amominu.w": 24, "amomaxu.w": 28}[mn]
            f7 = irmid << 2  # core decodes irmid = (ir >> 27) & 0x1f; aq/rl = 0
            m = re.match(r"(-?\w+)\((\w+)\)", args[2])
            return struct.pack("<I", r_ins(0x2F, 2, f7, R(args[0]), R(m.group(2)), R(args[1])))
        raise ValueError(f"unknown mnemonic: {mn} ({line})")


def main():
    src, dst = sys.argv[1], sys.argv[2]
    with open(src) as fh:
        text = fh.read()
    image = Asm().assemble(text)
    with open(dst, "wb") as fh:
        fh.write(image)
    print(f"{dst}: {len(image)} bytes")


if __name__ == "__main__":
    main()
