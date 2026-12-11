# Firmware provenance — SeaBIOS + SeaVGABIOS (stage 5 combine, rank 1)

Vendored 2026-12-08 for the FIELD LOOM™ x86_64 system core
(protocol id `x86_64sys`). These are **prebuilt ROM images**, loaded
by the core at runtime as firmware payloads — not linked code.

| File | What | Size | SHA-256 |
|---|---|---|---|
| `bios-256k.bin` | SeaBIOS 1.16.3, 256 KiB build (`bios-256k.bin`) | 262,144 B | `fc6d2ea888862e6b26d53fb877ab712324726eb8f44eb6baf076c64a31f1c3fb` |
| `vgabios-stdvga.bin` | SeaVGABIOS 1.16.3, standard-VGA build | 39,424 B | `88277c3ebff60fe83696d99d44b7eee4426112ee1763c87347c30a5b75781932` |

- **Source (distribution):** the Debian `seabios` binary package,
  version **1.16.3-2** (architecture `all`), downloaded from the
  Debian pool:
  https://deb.debian.org/debian/pool/main/s/seabios/seabios_1.16.3-2_all.deb
  Package SHA-256 (computed locally after download):
  `2b590534250b940f43222eeab9a8f57f337a9d9a73fc412a43ab8cd07a7e56f6`
  The two ROMs above are `/usr/share/seabios/bios-256k.bin` and
  `/usr/share/seabios/vgabios-stdvga.bin` extracted from that
  package, byte-unchanged.
- **Upstream:** SeaBIOS / SeaVGABIOS, https://www.seabios.org —
  an open-source 16-bit x86 BIOS and VGA BIOS (the firmware QEMU/KVM
  use by default).
- **Licence: LGPL-3** (GNU Lesser General Public License version 3),
  per the package's own copyright file, kept beside the ROMs as
  `debian-copyright.txt`. The ROMs are separate files loaded at
  runtime; nothing of SeaBIOS is linked into the VM.
- **The silicon strip applied here:** at `x86_64sys` boot with
  `"firmware": "seabios"`, both ROM payloads are landed in the
  field store (`sys/firmware/bios`, `sys/firmware/vgabios`) like
  the disk image (`sys/image`) — firmware as field payload,
  executed by the field-addressed machine; the session holds the
  field addresses, not the payloads.
- **Verification:** LMTEST boots under SeaBIOS on the converted
  core and its COM1 transcript is byte-identical to the
  stock-Bochs-BIOS baseline (`workloads/sys/baseline-lmtest-stock.txt`,
  132 B) — battery check `sys-seabios-transcript-identity`.
  SeaBIOS's int 13h EDD (AH=42h) path, which LMTEST's boot sector
  uses, is exercised by that boot.

The default firmware remains Bochs' own BIOS
(`pristine/bochs-3.1/bios/BIOS-bochs-latest` + VGABIOS-lgpl,
LGPL-2.1, inside the Bochs tree); SeaBIOS is the alternate axis,
selected per boot.
