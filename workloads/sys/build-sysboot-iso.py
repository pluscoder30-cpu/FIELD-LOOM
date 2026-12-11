#!/usr/bin/env python3
"""build-sysboot-iso.py — wrap sysboot.img in a minimal ISO 9660
image with an El Torito boot catalog (hard-disk emulation), so
the SYSBOOT chain can be booted from CD-ROM — the ISO class the
agent manual documents. No external tooling: the ISO is laid
out sector by sector here (2048-byte sectors).

Layout:
  sectors 0..15   system area (zeros)
  sector 16       primary volume descriptor
  sector 17       boot record volume descriptor (El Torito)
  sector 18       volume descriptor set terminator
  sector 19       boot catalog (validation + initial entry,
                  media type 4 = hard-disk emulation, boot image
                  = SYSBOOT.IMG, whose own MBR chain takes over)
  sector 20       path table (little-endian)
  sector 21       path table (big-endian)
  sector 22       root directory (., .., BOOT.CAT;1, SYSBOOT.IMG;1)
  sectors 23..    SYSBOOT.IMG (the sysboot.img bytes, contiguous)

Deterministic for a given sysboot.img. Prints the size and
SHA-256.
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SECTOR = 2048
CAT_LBA = 19
PT_LBA_L = 20
PT_LBA_M = 21
ROOT_LBA = 22
IMG_LBA = 23
DATE7 = bytes([126, 12, 9, 0, 0, 0, 0])  # 2026-12-09


def both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def dir_record(extent, size, flags, name):
    nb = name if isinstance(name, bytes) else name.encode()
    ln = 33 + len(nb) + (0 if len(nb) % 2 == 1 else 1)
    rec = bytearray(ln)
    rec[0] = ln
    rec[2:10] = both32(extent)
    rec[10:18] = both32(size)
    rec[18:25] = DATE7
    rec[25] = flags
    rec[28:32] = both16(1)
    rec[32] = len(nb)
    rec[33:33 + len(nb)] = nb
    return bytes(rec)


def build():
    img = open(os.path.join(HERE, "sysboot.img"), "rb").read()
    img_sectors = (len(img) + SECTOR - 1) // SECTOR
    total = IMG_LBA + img_sectors

    pvd = bytearray(SECTOR)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[8:40] = b"FIELD LOOM".ljust(32, b" ")
    pvd[40:72] = b"SYSBOOT".ljust(32, b" ")
    pvd[80:88] = both32(total)
    pvd[96:100] = both16(1)
    pvd[100:104] = both16(1)
    pvd[128:132] = both16(SECTOR)
    pvd[132:140] = both32(10)
    pvd[140:144] = struct.pack("<I", PT_LBA_L)
    pvd[148:152] = struct.pack(">I", PT_LBA_M)
    root_rec = dir_record(ROOT_LBA, SECTOR, 2, b"\x00")
    pvd[156:156 + len(root_rec)] = root_rec

    brvd = bytearray(SECTOR)
    brvd[0] = 0
    brvd[1:6] = b"CD001"
    brvd[6] = 1
    brvd[7:39] = b"EL TORITO SPECIFICATION".ljust(32, b"\x00")
    brvd[71:75] = struct.pack("<I", CAT_LBA)

    term = bytearray(SECTOR)
    term[0] = 255
    term[1:6] = b"CD001"
    term[6] = 1

    catalog = bytearray(SECTOR)
    val = bytearray(32)
    val[0] = 1            # header id
    val[1] = 0            # platform: x86
    val[30] = 0x55
    val[31] = 0xAA
    checksum = (-(0x0001 + 0xAA55)) & 0xFFFF
    val[28:30] = struct.pack("<H", checksum)
    catalog[0:32] = val
    init = bytearray(32)
    init[0] = 0x88        # bootable
    init[1] = 4           # media: hard-disk emulation
    init[2:4] = struct.pack("<H", 0)      # load segment (0 = 0x7C0)
    init[4] = 0x83        # system type: the boot partition's type
    init[6:8] = struct.pack("<H", 1)      # sectors to load (the MBR)
    init[8:12] = struct.pack("<I", IMG_LBA)
    catalog[32:64] = init

    pt_l = bytearray(SECTOR)
    pt_l[0] = 1
    pt_l[2:6] = struct.pack("<I", ROOT_LBA)
    pt_l[6:8] = struct.pack("<H", 1)
    pt_m = bytearray(SECTOR)
    pt_m[0] = 1
    pt_m[2:6] = struct.pack(">I", ROOT_LBA)
    pt_m[6:8] = struct.pack(">H", 1)

    root = bytearray(SECTOR)
    off = 0
    for rec in (dir_record(ROOT_LBA, SECTOR, 2, b"\x00"),
                dir_record(ROOT_LBA, SECTOR, 2, b"\x01"),
                dir_record(CAT_LBA, SECTOR, 0, "BOOT.CAT;1"),
                dir_record(IMG_LBA, len(img), 0, "SYSBOOT.IMG;1")):
        root[off:off + len(rec)] = rec
        off += len(rec)

    iso = bytearray(total * SECTOR)
    iso[16 * SECTOR:17 * SECTOR] = pvd
    iso[17 * SECTOR:18 * SECTOR] = brvd
    iso[18 * SECTOR:19 * SECTOR] = term
    iso[CAT_LBA * SECTOR:(CAT_LBA + 1) * SECTOR] = catalog
    iso[PT_LBA_L * SECTOR:(PT_LBA_L + 1) * SECTOR] = pt_l
    iso[PT_LBA_M * SECTOR:(PT_LBA_M + 1) * SECTOR] = pt_m
    iso[ROOT_LBA * SECTOR:(ROOT_LBA + 1) * SECTOR] = root
    iso[IMG_LBA * SECTOR:IMG_LBA * SECTOR + len(img)] = img

    path = os.path.join(HERE, "sysboot.iso")
    with open(path, "wb") as f:
        f.write(iso)
    print(f"sysboot.iso {len(iso)} B ({total} sectors)  "
          f"sha256 {hashlib.sha256(iso).hexdigest()}")


if __name__ == "__main__":
    sys.exit(build())
