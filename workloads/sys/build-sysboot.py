#!/usr/bin/env python3
"""build-sysboot.py — assemble SYSBOOT (the multi-stage boot-chain
guest) and lay out its disk image, deterministically.

Stages (GNU as/ld, the LMTEST toolchain pattern):
  sboot.S    -> sboot.bin     512 B, linked at 0x0600 (it is
                              loaded at 0x7C00 and relocates)
  svbr.S     -> svbr.bin      512 B, linked at 0x7C00
  sloader.S  -> sloader.bin   <= 8 sectors, linked at 0x8000
  skernel.S  -> skernel.bin   <= 64 sectors, linked at 0x10000
                              (skernel.ld)

Image (sysboot.img), 32 MiB, zero-filled except:
  LBA 0            the MBR, with the partition table written here
  partition 1      bootable (0x80), type 0x83, start LBA 2048,
                   size to the end of the image
  LBA 2048         the VBR
  LBA 2049         the loader (8 sectors reserved)
  LBA 2064         the kernel (64 sectors reserved)

Prints the stage sizes and the image SHA-256. Re-running it on
the same sources reproduces the same image byte for byte.
"""
import hashlib
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SECTOR = 512
IMG_SECTORS = 131072            # 32 MiB
PART_START = 2048
PART_SECTORS = IMG_SECTORS - PART_START
LOADER_SECTORS = 8
KERNEL_AT = PART_START + 16     # loader lives at +1..+8
KERNEL_SECTORS = 64


def assemble(src, obj):
    # plain `as` (the LMTEST pattern): the kernel mixes .code32
    # and .code64, whose references need the 64-bit object format;
    # the 16-bit stages assemble the same way.
    subprocess.run(["as", "-o", obj, src], check=True, cwd=HERE)


def link(obj, out, args):
    subprocess.run(["ld", "--oformat", "binary", "-o", out]
                   + args + [obj], check=True, cwd=HERE)


def build():
    assemble("sboot.S", "sboot.o")
    link("sboot.o", "sboot.bin", ["-Ttext", "0x600"])
    assemble("svbr.S", "svbr.o")
    link("svbr.o", "svbr.bin", ["-Ttext", "0x7c00"])
    assemble("sloader.S", "sloader.o")
    link("sloader.o", "sloader.bin", ["-Ttext", "0x8000"])
    assemble("skernel.S", "skernel.o")
    subprocess.run(["ld", "-T", "skernel.ld",
                    "-o", "skernel.bin", "skernel.o"], check=True, cwd=HERE)

    sboot = open(os.path.join(HERE, "sboot.bin"), "rb").read()
    svbr = open(os.path.join(HERE, "svbr.bin"), "rb").read()
    sloader = open(os.path.join(HERE, "sloader.bin"), "rb").read()
    skernel = open(os.path.join(HERE, "skernel.bin"), "rb").read()
    assert len(sboot) == 512, f"sboot.bin is {len(sboot)} bytes, must be 512"
    assert len(svbr) == 512, f"svbr.bin is {len(svbr)} bytes, must be 512"
    assert len(sloader) <= LOADER_SECTORS * SECTOR, \
        f"sloader.bin is {len(sloader)} bytes, over its {LOADER_SECTORS}-sector slot"
    assert len(skernel) <= KERNEL_SECTORS * SECTOR, \
        f"skernel.bin is {len(skernel)} bytes, over its {KERNEL_SECTORS}-sector slot"
    assert sboot[510:512] == b"\x55\xaa" and svbr[510:512] == b"\x55\xaa"

    img = bytearray(IMG_SECTORS * SECTOR)
    img[0:512] = sboot
    # partition table entry 1 at 0x1BE: bootable, type 0x83.
    # CHS fields carry the 16-head/63-spt translation of the LBA
    # range (start LBA 2048 -> cyl 2 head 0 sec 33; end LBA
    # 131071 -> cyl 130 head 0 sec 32), as a real partitioning
    # tool would write them.
    entry = struct.pack("<B3sB3sII",
                        0x80, bytes([0, 33, 2]), 0x83, bytes([0, 32, 130]),
                        PART_START, PART_SECTORS)
    img[0x1BE:0x1BE + 16] = entry
    img[PART_START * SECTOR: PART_START * SECTOR + 512] = svbr
    off = (PART_START + 1) * SECTOR
    img[off:off + len(sloader)] = sloader
    off = KERNEL_AT * SECTOR
    img[off:off + len(skernel)] = skernel

    path = os.path.join(HERE, "sysboot.img")
    with open(path, "wb") as f:
        f.write(img)
    print(f"sboot.bin   {len(sboot)} B")
    print(f"svbr.bin    {len(svbr)} B")
    print(f"sloader.bin {len(sloader)} B (slot {LOADER_SECTORS * SECTOR})")
    print(f"skernel.bin {len(skernel)} B (slot {KERNEL_SECTORS * SECTOR})")
    print(f"sysboot.img {len(img)} B  sha256 {hashlib.sha256(img).hexdigest()}")


if __name__ == "__main__":
    sys.exit(build())
