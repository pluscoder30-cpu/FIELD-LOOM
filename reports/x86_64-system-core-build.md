# x86_64 SYSTEM core build — Stage 2 record (FIELD LOOM™ rebuild)

Running record for Stage 2. Selection is settled by
`reports/x86_64-system-core-research.md`: Bochs 3.1 as a THIRD core,
protocol id `"x86_64sys"`. The RISC-V core is untouched; blink stays
untouched as the x86_64 user-mode core; Mint itself is NOT touched
and NOT run here (it lives on the user's Windows machine).

## 1. Provenance — MEASURED on this machine

- Source: Bochs 3.1 release tarball, `bochs-3.1.tar.gz`
- URL: https://downloads.sourceforge.net/project/bochs/bochs/3.1/bochs-3.1.tar.gz
- Release date (upstream): 2026-08-23
- Archive size: 8,744,911 bytes
- Archive SHA-256 (computed locally after download):
  `14aaf78dbe1337987923fffc4e7a962ae56abcf9a87474ace39e593f9f84ee84`
  (cross-check: FreshPorts' distinfo for bochs 3.1 lists the same
  SHA-256 prefix/suffix and the same size.)
- Pristine tree: `pristine/bochs-3.1/` — extracted untouched,
  licence files intact (`COPYING` = LGPL-2.1 at the tree root;
  per-directory notices preserved).
- Converted tree: `field-vm/src/bochs/` — a copy of pristine with
  the conversion applied (see §5). Pristine is never edited.

## 2. Seam verification against the actual 3.1 tree

Research report §4 claims re-checked file by file. Result: the
funnel exists and is narrow, with **two corrections** to the
research report's wording:

| Research §4 claim | Actual 3.1 tree | Verdict |
|---|---|---|
| `BX_MEM_C::init_memory()` in `memory/misc_mem.cc` allocates one contiguous aligned host vector via `alloc_vector_aligned(host + BIOSROMSZ + EXROMSIZE + 4096, …)` | `BX_MEM_C::init_memory` (`memory/misc_mem.cc:54`) only delegates. The allocation is in **`BX_MEMORY_STUB_C::init_memory` (`memory/memory_stub.cc:126`)**: `vector = alloc_vector_aligned(host + BIOSROMSZ + EXROMSIZE + 4096, BX_MEM_VECTOR_ALIGN)`, then `rom = &vector[host]`, `bogus = &vector[host+BIOSROMSZ+EXROMSIZE]`, and a `blocks[]` array mapping guest blocks onto the vector. | **CORRECTED** — seam function is the stub's `init_memory`, same file family, same shape |
| All physical accesses funnel through `BX_MEM_C::readPhysicalPage` / `writePhysicalPage` (`memory/memory.cc`) | Confirmed at `memory/memory.cc:186` / `:41`: A20 mask, monitor/mwait check, per-megabyte `memory_handlers[]` walk, SMRAM routing, i440FX shadow/BIOS rules, then delegation to `BX_MEMORY_STUB_C::read/writePhysicalPage` (`memory/memory_stub.cc`) for plain RAM, which is where the vector is actually touched via `get_vector()`. | Holds |
| Fast path via `BX_MEM_C::getHostMemAddr` | Confirmed: declared `memory/memory-bochs.h:97`, defined `memory/misc_mem.cc:757` (`BX_MEM_C`) delegating to the stub; CPU-side wrapper `BX_CPU_C::getHostMemAddr` at `cpu/paging.cc:2493`, used by the TLB (`cpu/paging.cc:1491`) and instruction prefetch (`cpu/cpu.cc:713`). This is a genuine bypass of the page functions for plain RAM — named hazard for Stage B (see §5). | Holds, with the bypass named |
| Debugger accessors `dbg_fetch_mem` / `dbg_set_mem` route through the same machinery | Confirmed at `memory/misc_mem.cc:589` / `:691`. The converted build keeps the debugger **disabled** (`--disable-debugger`), so this entrance is out of the verified build, as the research report prescribed. | Holds |
| Instrumentation hooks `bx_instr_phy_access`, `bx_instr_inp`, `bx_instr_outp` | Confirmed in `instrument/stubs/instrument.h:63-68,124-129` (`bx_instr_inp`, `bx_instr_inp2`, `bx_instr_outp`, `bx_instr_phy_access` + the `BX_INSTR_*` macros); port-I/O call sites in `iodev/devices.cc:1135,1151`. | Holds |
| DMA: devices go through `BX_MEM_C`, do not hold raw RAM pointers | Audit of the devices enabled in this build (ATA/`harddrv.cc`, `pci_ide.cc`, floppy, DMA controller): device code reaches guest RAM through `BX_MEM(0)` / DEV DMA services, not through cached vector pointers; no `getHostMemAddr` call exists outside `cpu/` and `memory/`. **Audit scope stated exactly:** grep-level audit of the enabled device set in the pinned tree, not a proof over all Bochs devices (network/USB devices are not enabled in this build). | Holds for the enabled set, scope named |

## 3. LMTEST — the verification OS

Self-authored, licence-clean, in `workloads/sys/`:

- `boot.S` — 512-byte BIOS boot sector (GNU `as`, `.code16`):
  loads 32 sectors from LBA 1 to physical 0x10000 via BIOS
  int 13h EDD (AH=42h), far-jumps to the kernel. Boot signature
  0xAA55 verified at build time.
- `kernel.S` + `kernel.ld` — 32-bit entry builds identity page
  tables (2 MiB pages, first 8 MiB), sets PAE + EFER.LME + CR0.PG,
  far-jumps to 64-bit code, which initialises COM1 and emits the
  fixed transcript: banner, CPUID vendor + max leaf, long-mode
  confirmation, a RAM write/read-back FNV-1a-64 digest over
  physical 0x200000..0x200FFF (pattern byte i = (i·37+11) mod 256;
  digest independently computed in Python at authoring time:
  `228d5a18db560325`), a VGA text-memory string write at 0xB8000,
  and the `LMTEST PASS <digest>` halt signature, then halts.
- `lmtest.img` — bootable hard-disk image (16,515,072 bytes;
  32 cyl × 16 heads × 63 spt geometry), built with `dd`-equivalent
  Python assembly from `boot.bin` + `kernel.bin` (776 bytes).
- `bochsrc-stock.txt` / `bochsrc-sys.txt` — headless configs
  (nogui, 1 CPU, i440FX, bundled BIOS-bochs-latest + VGABIOS,
  COM1 → file).

## 4. Stock baseline — ESTABLISHED

Stock Bochs 3.1 built from `pristine/bochs-3.1/` headless
(`--enable-x86-64 --enable-pci --with-nogui --disable-debugger
--enable-cpu-level=6`, 1 CPU, i440FX, bundled BIOS-bochs-latest +
VGABIOS-lgpl-latest) and booted LMTEST **unmodified**.

- Transcript: `workloads/sys/baseline-lmtest-stock.txt`, **132 bytes**
- Transcript SHA-256: `27db5abfaf222a316a6f12f1fc7d2f6380703b718f876ce6d7b3c8f6695b5010`
- Content: `LMTEST BOOT` / `CPUID VENDOR=GenuineIntel MAX=0000000d` /
  `LONGMODE OK` / `RAMDIGEST=228d5a18db560325` / `VGA OK` /
  `LMTEST PASS 228d5a18db560325` (CRLF line endings)
- The RAM digest in the transcript equals the digest computed
  independently in Python from the pattern definition — the
  guest's write/read-back over physical 0x200000..0x200FFF is
  verified, not just printed.
- Two config facts found at first boot and corrected in both
  bochsrcs (recorded in §2's note): the pinned CPU model is
  `corei7_sandy_bridge_2600k`, and the VGABIOS path is
  `bios/VGABIOS-lgpl/VGABIOS-lgpl-latest.bin`.
- MEASURED (this machine, dedicated runs): stock wall time to the
  PASS signature **0.209 s**, max RSS **44,272 KB**.

## 5. Conversion — Stage A landed; Stage B attempted and NOT landed, with the reason

Converted tree: `field-vm/src/bochs/` (a copy of pristine; pristine
untouched — verified by `diff -qr`, whose complete output is the
conversion's whole diff):

- `memory/memory.cc` — 1 include + 4 `fieldvm_sys_mem_touch(...)`
  calls: at the entry of `BX_MEM_C::readPhysicalPage` /
  `writePhysicalPage`, and on the two memory-handler dispatch
  returns (read and write). Nothing else in the file changes;
  A20/SMRAM/shadow/PAM logic is upstream's, untouched.
- `memory/fieldvm_sys.h` — NEW: the glue header (counters, the
  counting rule, the sync-point contract).
- `instrument/fieldvm/` — NEW: `instrument.h` / `instrument.cc`
  adapted from upstream's own `instrument/stubs/` (plus its
  `Makefile.in`): the hooks `bx_instr_phy_access`,
  `bx_instr_inp` / `bx_instr_inp2` / `bx_instr_outp` feed the same
  counters; `bx_instr_init_env` installs the sync-point handler.
  All other stub hooks keep their upstream empty bodies.

**Stage A (landed — the minimum bar, met):** the Bochs vector is
the working cache (the D2 adapter-batching class, named as such).
The session runs the converted Bochs as a child; at the sync
point it stops the child with SIGTERM, the conversion's handler
dumps every non-rest guest page (via `dbg_fetch_mem`, 4 KiB
pages, RAM plus the VGA text region) and the transaction counters
to `$FIELDVM_SYS_DUMP.{txt,bin}`, and the session
(`field-vm/src/syscore/sys_session.c`) lands the pages in the
field store under `sys/page/<page-hex>`, lands the disk image
(`sys/image`) and the dispatch record (`sys/dispatch`), and holds
only the page directory of field addresses. Counting rule (no
double count): CPU accesses are counted by `bx_instr_phy_access`;
the page-function touch counts only non-CPU (device/DMA)
accesses, plus every handler dispatch as an MMIO transaction.

**Stage B (attempted by analysis, NOT landed — stated plainly):**
per-4 KiB-page `fm_resolve` inside `readPhysicalPage` /
`writePhysicalPage` cannot be the whole funnel in this tree,
because the CPU's fast path does not enter those functions for
plain RAM: the TLB fills through `BX_CPU_C::getHostMemAddr`
(`cpu/paging.cc:1491,2493`) and instruction prefetch takes a host
pointer directly (`cpu/cpu.cc:713`). A Stage B that only patched
the page functions would leave the hot path on the vector while
claiming it had been removed — that claim would be false, so
Stage B is not shipped. Removing the fast path (forcing every
access through the page functions) is a larger, guest-visible
performance change that was not verified in this stage; it is
recorded here as the honest next step, not silently skipped.

**Zero-states:** the session's machine step starts at 1; phases
and coherence come from the same direct forms as the other cores
and never take a true zero (see §6). Guest pages that are all
zero bytes are not landed per page — they are the resting
waveform, represented by absence from the directory, and reads
against them return the resting payload's bytes.

**DMA audit result:** for the devices enabled in this build
(ATA/`harddrv.cc`, `pci_ide.cc`, floppy, DMA controller), device
code reaches guest RAM through `BX_MEM(0)` / DEV DMA services —
which pass through the page functions above (cpu == NULL, counted
by the touch hook) — and no `getHostMemAddr` call exists outside
`cpu/` and `memory/`. Scope stated exactly: grep-level audit of
the enabled device set in the pinned tree, not a proof over all
Bochs devices; network/USB devices are not enabled in this build.

## 6. Integration

- **Protocol:** `boot` accepts `"core": "x86_64sys"` alongside
  `riscv32` and `x86_64`; unknown cores remain a structured
  `bad_request` naming all three. The system core's boot command
  takes the disk image **path** (`"image"`). One resident session
  per core; the most recently booted core owns
  state/run/read/write/sync/stats/gpus.
- **Session layer:** `field-vm/src/syscore/sys_session.{c,h}` —
  in a subdir like `src/blink/` because it is a Linux-only
  component (fork/exec child process) in this build; the C99
  core files keep the no-POSIX-outside-the-shim property the
  battery greps for. The session carries machine state under
  Eq 1 + the Eq 2 gate at **0.5618** in the same anchored
  direct form as the other cores (no iteration), routed through
  the same four field Omega GPUs (`fgpu_context_init(..., "sys")`),
  with dispatch counts by constitution kind.
- **Snapshots:** core-tagged `FVSYS1` (directory + dynamics,
  addressing-only restore into the same session); snapshot slots
  gained core tag 2, and cross-core restore is refused by name
  for all three cores (the refusal messages name `x86_64sys`
  correctly in both directions).
- **Read/write:** guest **physical** addresses over the landed
  page directory; unlanded pages read as the resting payload.
- **Diagnose:** an added stage in the `cores` report —
  `x86_64sys` probes a supplied bootable disk image (MBR
  signature) in a throwaway store: boot LMTEST headlessly, check
  the transcript's RAMDIGEST equals its LMTEST PASS digest. For
  such an image the three RISC-V guest stages report `skip` /
  `WRONG_CORE_IMAGE`, by name, as they do for an x86_64 ELF.
- **Makefile:** `make build` builds everything (field-vm binary
  incl. the new session, plus the converted Bochs at
  `build/bochs-sys/bochs`, configured once into
  `build/bochs-sys-build/` with the fieldvm instrumentation);
  `make bochs-stock` builds the pristine baseline binary at
  `build/bochs-stock/bochs`, and `make battery` depends on it.
  The battery's clean-copy build check now builds under `build/`
  instead of `/tmp` (this machine's /tmp is a 512 MB tmpfs and
  the C++ objects do not fit) and its timeout is 1800 s — the
  assertion (clean copy builds; fresh binary reproduces W1) is
  unchanged.
- **Docs:** README gained a "Third core — x86_64 SYSTEM" section;
  INTEGRATION.md's core-selection note now names the `x86_64sys`
  attach point for Mint-class images.

## 7. Verification + measurements

- **Transcript identity:** the converted core's COM1 transcript
  for LMTEST is **BYTE-IDENTICAL** to the stock baseline
  (132/132 bytes, same SHA-256), verified three ways: direct
  binary-vs-binary runs, through the agent protocol, and in the
  battery.
- **Battery: 50/50 → 55/55, all passing** (three full runs during
  this stage; the final run at the shipped state: **55/55 in
  139.1 s**). The five added checks:
  `sys-stock-vs-converted-transcript` (byte identity, both
  binaries, against the recorded baseline),
  `sys-agent-transcript-and-pages` (agent boot/run; ≥100
  `sys/page/*` entries landed — measured 121),
  `sys-constitution-dispatch-mmio` (handler MMIO 21,123;
  port_inp 505,468; port_outp 13,555; dispatch across all three
  kinds; `sys/dispatch` payload in the store),
  `sys-snapshot-restore` (FVSYS1, 121 pages round-trip),
  `diag-sys-core-probe` (probed, halted, digest_match true).
  All 50 pre-existing checks pass unmodified in assertion (two
  harness adjustments, both recorded in §6: the clean-build
  check's workdir/timeout).
- **MEASURED (this machine, LMTEST boot to the PASS signature):**
  dedicated runs — stock wall **0.209 s**, max RSS **44,272 KB**;
  converted wall **0.467 s**, max RSS **44,052 KB**. The battery's
  parallel run measured stock 0.69 s / converted 1.31 s wall under
  load (its RSS figure is the cumulative-children max, 67,232 KB,
  and is not comparable to the dedicated pair — the dedicated
  pair is the reported one). The converted core is slower per
  boot (instrumentation counting + the sync-point dump scan);
  its RSS is at stock's level because Stage A's working cache
  **is** the vector — the footprint win of the other cores does
  not apply to Stage A, and this report does not claim it.
- **Hook-observed counters, stated as what they are:** the
  phy_reads/phy_writes figures (146 / 133 on LMTEST) count what
  the hooks actually see — CPU accesses that notify, plus
  non-CPU page-function accesses. Most CPU accesses ride the
  TLB host-pointer fast path and are not individually counted;
  the counters are a dispatch record, not a total access census.

## 8. Residuals and honest limits

- **Speed:** Bochs is a pure interpreter; the converted build adds
  instrumentation counting and a full-RAM dump scan at the sync
  point. LMTEST boots in well under a second here; a heavy OS
  boot will be minutes-class (research report §9.1 stands).
- **C++ containment:** the system core is a C++ component run as a
  child process behind the C99 session layer — the bochscpu
  C-ABI library embedding was not used; the boundary is the
  dump-file sync point, which is exactly Stage A's shape.
- **Windows build state: unverified.** Nothing in this stage was
  built or run on Windows. Bochs upstream ships MSVC sources and
  the vendored tree carries them, but the fieldvm instrumentation
  and the session's fork/exec child model are Linux-only in this
  build; `sys_session` would need a Windows process driver before
  any Windows claim could be made. No such claim is made.
- **Stage B** remains open for the reason in §5 (the
  `getHostMemAddr`/TLB fast path), and the phy-access counters
  are hook-observed, not exhaustive (see §7).
- **Page-count variance:** the dump lands 121–153 non-rest pages
  across runs (BIOS timing paths touch different pages); the
  transcript — the measurable endpoint — is byte-identical every
  run, and the battery asserts a ≥100-page floor, not an exact
  count.
- **One CPU, i440FX only** (Bochs' only PCI chipset), debugger
  disabled, AVX-gated CPU models unavailable in this configure
  (the pinned model is Sandy Bridge class).

## Verified scope (exact words, used everywhere)

The converted core boots a real x86_64 OS image (LMTEST, authored
for this verification) BIOS → boot sector → long-mode kernel → its
measurable transcript endpoint, byte-identical to stock Bochs.
Mint's own image is on the user's machine and was NOT run here;
the machine now boots OS images of Mint's class, and
INTEGRATION.md's attach points are where Mint meets it.

Seam/config note (found at first stock boot, corrected in both
bochsrcs): the default CPU model in this configure is
core2_penryn_t9600 (32-bit class for our purposes), and the
Haswell model is gated behind BX_SUPPORT_AVX, which this build
does not enable. The configs therefore pin
`model=corei7_sandy_bridge_2600k` (x86_64, in the non-AVX cpudb
list). The VGABIOS image path in 3.1 is
`bios/VGABIOS-lgpl/VGABIOS-lgpl-latest.bin` (a directory + .bin,
not the flat name the research report assumed).

## 9. Stage 5 — the combine (2026-12-08)

The ranked combine list of `reports/x86_64-system-core-research.md`
§6, merged into this tree under the same disciplines (field layer
v2 byte-identical and untouched — battery md5 checks pass; payloads
in the field store, the session holds addressing only; constitution
dispatch; Eq 1 / Eq 2 gate at 0.5618; no true zeros; every merged
project keeps its upstream licence + provenance in the tree).

### 9.1 The combined core has a name: PHI SHUTTLE™

The combined x86_64 system core (the stage-2 Bochs conversion +
the firmware options of §9.2 + the Zydis tooling of §9.3) is named
**PHI SHUTTLE™**. On a loom, the shuttle is the one part that
passes through the shed on every pass, carrying the weft thread
across the warp and back — nothing is woven without it crossing.
This core is that part of FIELD LOOM™: every boot passes through
it, and it is what carries the guest across — firmware, disk image
and guest pages are carried from the field store into execution
and carried back to the store at every sync point; it is the
crossing point between the field and a running machine. The name
follows the same register as PHI AEGIS™ (the shield) and FIELD
LOOM™ (the system): PHI + the working part's plain name. It names
the **combination only** — Bochs, SeaBIOS and Zydis keep their own
names and attribution everywhere they appear. The protocol id
stays `"x86_64sys"`; the name appears in the README's third-core
heading, INTEGRATION.md's attach-point note, and the session
header comment.

### 9.2 Rank 1 — SeaBIOS + SeaVGABIOS (LGPL-3): MERGED, verified

- **Obtained:** prebuilt ROMs from the Debian `seabios` binary
  package, version **1.16.3-2**, downloaded from the Debian pool
  (https://deb.debian.org/debian/pool/main/s/seabios/seabios_1.16.3-2_all.deb;
  package SHA-256 `2b590534250b940f43222eeab9a8f57f337a9d9a73fc412a43ab8cd07a7e56f6`).
  Vendored byte-unchanged at `field-vm/src/bochs/firmware/`:
  `bios-256k.bin` (262,144 B, SHA-256
  `fc6d2ea888862e6b26d53fb877ab712324726eb8f44eb6baf076c64a31f1c3fb`)
  and `vgabios-stdvga.bin` (SeaVGABIOS, 39,424 B, SHA-256
  `88277c3ebff60fe83696d99d44b7eee4426112ee1763c87347c30a5b75781932`),
  with `PROVENANCE.md` and the package's copyright file
  (`debian-copyright.txt`, LGPL-3) beside them.
- **Wiring:** the `x86_64sys` boot command accepts
  `"firmware": "bochs-bios"` (default — Bochs' own BIOS, the
  baseline firmware) or `"firmware": "seabios"`; anything else is
  a structured `bad_request`. The session resolves the ROM paths
  from the selection (`FIELDVM_SYS_FIRMWARE_DIR` overrides the
  SeaBIOS directory, default `field-vm/src/bochs/firmware`), the
  bochsrc is generated with them, and the boot response / state
  carries `"firmware"`.
- **The strip:** at boot, both ROM payloads are landed in the
  field store (`sys/firmware/bios`, `sys/firmware/vgabios`) like
  the disk image (`sys/image`) — firmware as field payload,
  executed by the field-addressed machine; the session holds the
  field addresses only, and each landing is dispatched across the
  constitution like every other payload.
- **Verification:** LMTEST boots under SeaBIOS on the converted
  core through the agent protocol and its COM1 transcript is
  **BYTE-IDENTICAL** to the stock-Bochs-BIOS baseline
  (`workloads/sys/baseline-lmtest-stock.txt`, 132 B) — battery
  check `sys-seabios-transcript-identity`. LMTEST's boot sector
  loads via int 13h EDD (AH=42h), so SeaBIOS's EDD path is
  exercised by that boot; no LMTEST or config change was needed.

### 9.3 Rank 3 — Zydis (MIT): MERGED, wired as the `disasm` command

- **Obtained:** zyantific/zydis release **v4.1.1**. The release
  publishes no amalgamated asset, so the amalgamated distribution
  was generated from the pinned v4.1.1 source (zycore submodule at
  `0b2432ced0884fd152b471d97ecf0258ff4d859f`) with upstream's own
  `assets/amalgamate.py` — the documented production method — and
  vendored unmodified at `field-vm/src/zydis/`: `Zydis.c`
  (11,919,597 B, SHA-256 `3c9e238e27f56f26d100a9715c064356ec4fbb9c598f58fce50ef77a2527e180`),
  `Zydis.h` (409,550 B, SHA-256 `26920ccfc15f17f3d86c2c5072df4b202eaa4273c34bd6c9f638beb1a1bcb983`),
  `LICENSE` (MIT, byte-identical) and `PROVENANCE.md`.
- **Wiring (a real capability, not decoration):** a new agent
  protocol command, `disasm`, implemented in
  `field-vm/src/disasm.{c,h}` (the only Zydis call site). Two
  forms: `{"cmd":"disasm","data_hex":"...","address":A,
  "mode":16|32|64}` decodes explicit bytes (no boot needed), and
  `{"cmd":"disasm","addr":A,"len":N}` reads N bytes from the
  **live x86_64 (blink) session's** guest memory at VA A and
  decodes them there. The response lists each instruction's
  address, length, bytes, mnemonic and Intel-syntax text. Zydis
  is compiled once into the agent binary and called only from
  this command — it is in no core's execution hot path.
- **Used in anger (battery check `disasm-known-instructions`):**
  the LMTEST boot sector's first 16 bytes at 0x7C00 in mode 16
  decode to `cli` / `xor ax, ax` / `mov ds, ax` / `mov es, ax` /
  `mov ss, ax` / `mov sp, 0x7C00` / `sti` (asserted: first
  mnemonic `cli`, `xor ax, ax`, `mov sp, 0x7C00`); the blink
  workload path — bytes read from a live X1 session at its entry
  RIP (0x401000) — decodes to `endbr64` / `mov eax, 0x19` /
  `xor edx, edx` (asserted: `endbr64`, `mov eax, 0x19`), matching
  the entry code of `workloads/x64/x1-freestanding.elf`.

### 9.4 Rank 2 — bochscpu shim pattern: design reference only

No code was copied from bochscpu (its licence was not verified in
the research pass, and none was verified here either). The stage-2
build already followed the pattern's shape in its own way (the
core behind a boundary — there, the child-process + dump-file sync
point). This is stated plainly so the record shows the pattern was
used as a reference and the code was not taken.

### 9.5 Rank 4 — Limine (BSD-2-Clause): EVALUATED, NOT MERGED

Evaluated in this stage; **not merged**, for reasons verified in
this environment, not assumed:

1. **It needs a new test kernel, not a variant of LMTEST.**
   LMTEST is a flat binary entered at 0x10000 in 32-bit protected
   mode by its own BIOS boot sector. Limine's protocol loads
   ELF64 kernels and enters them in long mode under its own
   paging (HHDM); a Limine-booted test kernel is a new kernel —
   new linker layout, Limine request structures, HHDM-based
   access for the RAM digest and VGA writes — not a merge of the
   existing one.
2. **No FAT image tooling exists in this environment.**
   A Limine BIOS boot image needs a FAT partition image plus
   `limine bios-install`. `mtools` and `dosfstools` are absent
   here and apt carries no candidate for either (this machine's
   apt has no package sources configured — the same absence the
   stage-1 research recorded for other tooling).
3. **What did verify cheaply is recorded:** the v12.11.3 binary
   release downloads from the Limine project
   (https://github.com/Limine-Bootloader/Limine/releases/download/v12.11.3/limine-binary.tar.gz,
   SHA-256 `1bd3116e73f58024abd4b288e6045aa5b2b74a3be5326820c7b06a0a9a6d30e6`),
   `limine-bios.sys` (355,628 B) is in it, its licence file is
   BSD-2-Clause, and its host install tool compiles from the
   bundled `limine.c` with the system gcc and runs. The path is
   open when a Limine-protocol test kernel is authored; nothing
   of Limine is vendored, because nothing of it is merged.

### 9.6 Repair — reused field stores faulted the system core (stage 4 finding, fixed)

- **Defect (reproduced before fixing):** two consecutive
  `x86_64sys` boots against ONE field store (separate daemons):
  the first reached the LMTEST PASS transcript; the second
  faulted with an empty transcript, and the staging Bochs log
  showed `>>PANIC<< Identify: Sector Size of 0 is in error`.
  Root cause: Bochs creates a lock file beside the staged disk
  image (`<store>.sys-stage/lmtest.img.lock`); the converted
  child, stopped by SIGTERM at the sync point, exits through its
  dump handler without removing it, so the staging directory a
  reused store carries into the next boot holds a stale lock,
  and Bochs' ATA identify path panics on it.
- **Fix (`field-vm/src/syscore/sys_session.c`):** the staging
  area is cleaned per boot (`sys_clean_staging`: the stale lock
  plus the previous run's serial/dump/log artefacts are removed
  before the image is staged); the lock is additionally cleared
  before each run and removed after the child is reaped, so the
  staging directory is left clean. A lock found at those points
  can only be stale — the session is the staging directory's only
  driver and no child is running then — and every stale lock
  removed at boot/run is logged to stderr with the reason
  (`[field-vm x86_64sys] removed stale Bochs staging lock ...`).
- **Battery check `sys-double-boot-same-store`:** two consecutive
  `x86_64sys` boots against ONE store, in separate daemons, both
  reach the byte-identical LMTEST PASS transcript, and no lock
  file remains in the staging directory afterwards. The GUI's
  fresh-store-per-session pattern stays as its documented
  behaviour; it is no longer a workaround for a defect.

### 9.7 Verification at the stage-5 state

- **Battery: 54/54 → 57/57, all passing** (final run at the
  shipped state: **57/57 in 138.9 s**). The three added checks:
  `sys-seabios-transcript-identity` (§9.2),
  `sys-double-boot-same-store` (§9.6),
  `disasm-known-instructions` (§9.3). All pre-existing checks
  pass; one harness adjustment, recorded here: the
  clean-copy-build check now gives its build a `TMPDIR` on the
  workspace disk — gcc's temp files default to this machine's
  512 MB /tmp tmpfs, which the parallel battery's stores plus
  the stage-5 compile load (Zydis + three more sys stores)
  filled mid-build (`error writing to /tmp/cc*.s: No space left
  on device`); the check's assertion (clean copy builds; the
  fresh binary reproduces W1) is unchanged, and this is the same
  /tmp class the stage-2 record adjusted this check for before.
- **`make build` from clean** verified at this state (the
  battery's clean-copy build check builds the whole tree —
  including Zydis and the converted Bochs — from a fresh copy
  and reproduces the W1 baseline with the fresh binary).
- **Licences added this stage:** SeaBIOS/SeaVGABIOS (LGPL-3,
  `field-vm/src/bochs/firmware/`), Zydis (MIT,
  `field-vm/src/zydis/`). Limine: not merged, nothing vendored.
  bochscpu: no code copied (§9.4).

### 9.8 Residuals added by this stage

- The SeaBIOS axis is verified with LMTEST only (the same
  verified-scope shape as the Bochs-BIOS axis): one authored
  long-mode test kernel, byte-identical transcript under both
  firmwares. No other guest has been booted under SeaBIOS here.
- The diagnose `x86_64sys` probe still probes with the default
  (Bochs) firmware; a SeaBIOS probe variant is not wired.
- Zydis adds ~12 MB of vendored source and one C11 translation
  unit to the agent binary's build; it is diagnose-only by
  construction (single call site, `field-vm/src/disasm.c`).
- The Limine production-bootloader test remains open for the
  reasons in §9.5; the stage-2 residuals (Stage B funnel, speed,
  Windows unverified, one CPU / i440FX) stand unchanged.

## 10. The silicon strip, completed — the Bochs core's guest RAM resident in the field store (2026-12-10)

On 2026-12-10 the licensor ruled the Stage A state of this core
fixed: "you got to fix that in the field loom with the guest
core." The finding it answers is the silicon-strip audit's L-S4
(the loom/obscura code review of the same day): the Bochs system
core still allocated guest RAM as one flat host array
(`memory/memory_stub.cc`, the `init_memory` vector), with pages
landing in the field store only at sync points
(`syscore/sys_session.c`). Stage A was a partial strip, disclosed
as such in the README. This section is the record of its
completion. The model followed is the RISC-V core's: payloads in
the store, the process holding addressing only.

### 10.1 What was converted, file by file

- **`field-vm/src/field_memory.{c,h}`** — one adapter function
  added: `fm_store_reload`, which re-reads a store's registry
  from disk into the SAME handle (entries freed in place,
  `landing_step` / `payload_end` re-derived). The registry parse
  was factored into a static helper both open and reload use.
  The reload exists because of §10.3's ordering law: a second
  process's landings are on disk, and a handle whose registry
  predates them must re-read before it lands anything of its
  own, or its next landing appends past a stale `payload_end`
  and overwrites the other process's payloads. (The GPU context
  holds the handle by pointer; reload preserves the pointer.)
- **`field-vm/src/bochs/memory/fieldvm_sys.h`** — rewritten: the
  original constitution-dispatch surface (counters,
  `fieldvm_sys_mem_touch`) kept, and the field-residence glue
  API declared beside it: `fieldvm_sys_field_mode`,
  `fieldvm_sys_mem_open` / `fieldvm_sys_mem_close`,
  `fieldvm_sys_block_fill`, `fieldvm_sys_block_land`,
  `fieldvm_sys_page_land`, `fieldvm_sys_write_manifest`.
- **`field-vm/src/bochs/instrument/fieldvm/instrument.cc`** —
  rewritten: the glue implemented. The child process now links
  the field layer and opens the store itself. Store directory
  resolution: `FIELDVM_SYS_STORE` (the session passes its own
  store directory), else `$FIELDVM_SYS_DUMP.store` beside the
  sync-point dump, else `./field-vm-store`. The glue keeps a
  per-process page directory (addressing only) of the pages
  THIS process has landed — it starts empty on every process,
  so a run is a cold boot exactly as under Stage A — and a seed
  directory (the store's latest address per `sys/page/*` name
  at open) consulted ONLY by the landing dedup, never by a
  block fill: an unchanged page is confirmed against the seed,
  not re-landed, which is the cross-run content dedup the
  session's landing always did, kept. Page landing follows the
  standing discipline: an all-zero page is the resting waveform
  and is never landed; a page whose bytes already stand at its
  current address is confirmed, not re-landed. The SIGTERM sync
  handler's field form is §10.3. The legacy Stage A dump body
  is kept in the handler as the non-field branch only (the stub
  panics before a run can reach the handler without the store;
  the branch keeps the handler total). All upstream
  `bx_instr_*` hooks are preserved; two hook signatures the
  rewrite initially carried wrong were restored to the pristine
  stubs' exact forms during the build (`bx_instr_prefetch_hint`,
  `bx_instr_far_branch`) — the build's link errors named them,
  and the pristine declarations settled them.
- **`field-vm/src/bochs/memory/memory-bochs.h`** — the stub
  gained its field members (`fieldvm_mode`, `fieldvm_cap_blocks`,
  `fieldvm_victim`, the parallel raw-base array `fieldvm_raw`)
  and the `fieldvm_land_resident` / `fieldvm_free_blocks`
  declarations.
- **`field-vm/src/bochs/memory/memory_stub.cc`** — the strip
  itself. `init_memory` no longer allocates the RAM vector: it
  engages the field store first (and panics by name if the
  store cannot be opened — the converted core does not run
  guest RAM without it, and does not fall back to a vector),
  then allocates ONLY the ROM/bogus tail (`rom` / `bogus` over
  a BIOSROMSZ + EXROMSIZE + 4096 allocation, as before).
  `allocate_block` no longer slices the vector and no longer
  swaps to upstream's host overflow file: a block is an
  individually allocated aligned buffer filled from the store
  (`fieldvm_sys_block_fill`); at the working-set bound the
  longest-waiting resident block no CPU holds in a TLB buffer
  (upstream's own swap-out safety check,
  `check_addr_in_tlb_buffers`) is evicted — its changed pages
  land in the store first, then its buffer is freed. The
  working set is bounded at 8 MiB of resolved payload (the cap
  in blocks, clamped to [64, num_blocks]) — the same shape as
  the RISC-V core's bounded resolution cache. If every
  resident block is TLB-held, the set grows past its bound
  rather than faulting the machine; the store is the residence
  either way, and eviction resumes at the next allocation.
  `cleanup_memory` lands and closes like a sync point.
  `get_vector`, `alloc_vector_aligned` (still used for the
  tail), and `read_block` are unchanged.
- **`field-vm/src/bochs/memory/misc_mem.cc`** — the blk-param
  save/restore handlers are guarded by `fieldvm_sys_field_mode()`:
  their vector-relative offset arithmetic is upstream's
  stock-mode surface and has no meaning when there is no
  vector (see §10.5).
- **`field-vm/src/bochs/instrument/fieldvm/Makefile.in`** — the
  instrument library now also compiles `field_memory.c`,
  `fjson.c`, and `sha256.c` from `field-vm/src/` (explicit
  rules, the C compiler, the build's own flags): the link route
  by which the child carries the field layer.
- **`Makefile`** (package root) — the `bochs-sys` rule's
  prerequisites now name every converted source, and the rule
  refreshes an existing build directory's generated instrument
  Makefile via `config.status` when it predates the field
  objects. A fresh build needs no step by hand.
- **`field-vm/src/syscore/sys_session.c`** — the child branch
  of `sys_session_run` now also sets `FIELDVM_SYS_STORE` to the
  session's own store directory. `sys_session_sync` speaks two
  manifest forms: a manifest whose first line is
  `field_store 1` is adopted (§10.3); the legacy Stage A form
  (page payloads in `dump.bin`) is ingested by `sys_land_page`
  exactly as before. New helper `sys_adopt_page`: the session's
  directory takes the store's latest address for a page's name,
  with dispatch accounting mirroring `sys_land_page`'s — an
  adopted address equal to the one already held is a
  confirmation (coherence only); a new or changed address is a
  landing this run (dispatch counted).
- **`field-vm/src/syscore/sys_session.h`** — the header's Stage A
  paragraph now states the completed state and points here.

### 10.2 The residence, before and after

Before: guest RAM's residence was a flat host array of
host + BIOSROMSZ + EXROMSIZE + 4096 bytes allocated in
`init_memory`; blocks were slices of it; the field store held
copies of pages landed at sync points. After: guest RAM's
residence is the field store. The child holds (a) the ROM/bogus
tail only, (b) a bounded working set of individually resolved
block buffers — at most 8 MiB of guest payload in flight — and
(c) addressing: the per-page directory of field addresses.
Everything outside the working set, and every page at the sync
point, rests in the store under `sys/page/<page-hex>`.

Measured on this machine (dedicated runs of the LMTEST
workload, the same harness before and after; wall clock is
timekeeping only and is not evidence about anything):

| | stock Bochs | converted, Stage A (before) | converted, strip complete (after) |
|---|---|---|---|
| VmSize peak | 119,220 KB | 119,232 KB | **87,024 KB** |
| VmRSS sampled peak (run phase) | 44,320 KB | 44,444 KB | 44,700 KB |
| maxrss (children, incl. sync point) | 44,284 KB | 44,284 KB | 57,504 KB |

The VmSize drop is 32,208 KB at 32 MiB of guest RAM — the flat
vector's reservation is gone from the process. Run-phase RSS is
at parity with stock, as it was under Stage A. The maxrss rise
against Stage A is the sync point's own transient, named here
rather than smoothed: the §10.3 sweep walks the whole guest
address space through the accessor at the sync point, churning
the bounded working set and landing as it goes; the peak lands
inside that sweep. The battery's own controlled pair on the
passing run (§10.4) reads max RSS (cumulative children) 67,248 KB
for BOTH stock and converted, wall 1.71 s / 3.80 s.

### 10.3 The sync point, in its new form

The session stops the child with SIGTERM, as before. The
handler now: (1) sweeps the guest address space through the
core's own accessor (`dbg_fetch_mem` — the same read the Stage
A dump made of its vector) and lands every non-rest page into
the store through the glue, content-compared, so pages already
home are confirmed and pages the resident set alone would not
have covered are landed (see §10.4's coverage finding); (2)
lands the VGA text region (0xa0000–0xbffff) the same way, each
landed page counted as an MMIO transaction as before; (3)
writes the manifest — first line `field_store 1`, one
`page <n>` line per non-rest page (ascending), then the
counters — and NO `dump.bin`: no page bytes travel in the dump
any more, they are already home; (4) flushes and closes the
store, so the registry on disk is complete before the session
reads it. The session, on seeing the marker, FIRST reloads its
own store handle from disk (`fm_store_reload` — the ordering
law of §10.1), then adopts each listed page's latest address,
then lands its `sys/dispatch` record, flushes, and reanchors,
as before. The 356-unit constitution dispatch, the Eq 1 / Eq 2
gate behaviour, and the no-true-zero discipline are untouched
and are exercised by the same battery checks as before.

### 10.4 Verification

- **Build:** `make build` clean on the final tree (the two
  hook-signature corrections of §10.1 were the only build
  failures met, both named by the compiler/linker and settled
  against the pristine stubs).
- **SYSBOOT:** `checks/check_sysboot.py` **7/7** on the final
  binary — stock boots SYSBOOT to PASS; the converted
  transcript is byte-identical to stock (RTC line masked, its
  format and the host date validated); the agent boots it
  under both firmwares; at 128 MiB RAMTOP moves to 0x7ff0000
  with PASS reached.
- **House battery, in full: 57/57** (315.2 s, archived
  `checks/results-archive/battery-results-20261210T225231.json`).
  The Bochs-path legs on the passing run: LMTEST stock vs
  converted vs baseline **byte-identical** (132 B);
  `sys-agent-transcript-and-pages` — transcript identical,
  **135 `sys/page/*` entries in the store, session directory
  121 pages**; constitution dispatch — mmio 21,123,
  port_inp 505,468, port_outp 13,555, dispatch by kind
  {field_gpu: 2, field_core: 27, field_aux: 96}, the
  `sys/dispatch` payload landed; snapshot/restore FVSYS1 at
  121 pages, restore ok; the diagnose probe halted with
  digest_match; SeaBIOS transcript byte-identical to the
  stock-Bochs-BIOS baseline; double boot against one store,
  both transcripts PASS, no staging locks left.
- **The two earlier battery runs of this round, in the open.**
  The first full run read **56/57**: `sys-agent-transcript-and-pages`
  failed at 80 store entries / 73 session pages against its
  ≥100 bar. The cause was in this conversion, and it is the
  coverage finding of this section: the handler's first field
  form landed only the RESIDENT blocks' pages, but Stage A's
  dump had swept the whole address space through
  `dbg_fetch_mem` — pages the core serves outside the resident
  block set (the shadow areas among them) were Stage A
  coverage and the resident-only form missed them. The fix is
  the §10.3 sweep, which restored the coverage on the same
  read path Stage A used: 135 entries / 121 pages. The second
  run read **54/57** with three I/O-shaped failures
  (`io_error: could not read disk image file (or firmware ROM)`,
  empty transcripts): /tmp had filled during the parallel run
  — leaked temp stores from this round's earlier runs,
  including one battery run stopped mid-flight by this lane —
  the §38 fragility, environmental, not a conversion defect.
  The leaked stores were removed (496 MB free of the 512 MB
  tmpfs) and the re-run above is the 57/57 of record.

### 10.5 Residuals and honest limits, named

- **Bochs' own blk-param save/restore does not operate in
  field mode.** `memory_param_save_handler` returns -1 for a
  blk param and `memory_param_restore_handler` leaves the
  block to resolve from the store, because both handlers speak
  in offsets into a RAM vector that no longer exists. The
  core's state mechanism in field mode is the field directory
  itself — the session's FVSYS1 snapshot (verified at 121
  pages in §10.4). `ramfile_save_handler` is untouched. A
  Bochs-native save/restore driven from inside the emulator
  (debugger / config-param surface) is therefore not the
  field-mode road, and is not claimed.
- **A page landed at eviction and later zeroed in the same run
  keeps its landed payload in the directory** until a later
  landing replaces it: the resting waveform is represented by
  absence only for pages never landed. This is the same rest
  convention Stage A carried (its directory behaved the same
  way at the session layer); the guest-visible bytes are
  unaffected — a re-touched block fills from the directory and
  the guest's own writes are what it reads.
- **The working set can grow past its 8 MiB bound** when every
  resident block is TLB-held at an allocation (the set grows
  rather than faulting the machine; §10.1). The bound is a
  working-set discipline, not a hard ceiling; the residence —
  the store — is unchanged either way.
- **The sync-point sweep costs the transient of §10.2** and
  walks the address space byte-wise through the accessor, as
  Stage A's dump did. It is a sync-point cost, not a run cost.
- Stage B's original question is settled by construction, not
  by the page-function funnel §5 rejected: the strip sits at
  the block layer, BELOW the CPU's getHostMemAddr/TLB fast
  path — every host pointer the fast path can hand out is a
  store-backed block buffer, so no RAM access bypasses the
  residence. The §8 residuals otherwise stand (speed, Windows
  unverified for this core, one CPU / i440FX).

### 10.6 For the staging pass — the new true state, in one paragraph

Guest RAM in the system core is resident in the field store. The converted Bochs core holds no flat host array for guest RAM: the memory stub's blocks are individually resolved buffers over the field store, bounded by a working-set cap, filled from the store when a block is first touched and landed back page by page — under `sys/page/<page-hex>` — when a block is evicted and at the sync point, where a sweep through the core's own accessor lands or confirms every non-rest page. The Bochs process holds addressing (a per-page directory of field addresses) for everything outside the bounded working set; the store holds the bytes. This is the same residence the RISC-V core has: payloads in the store, the process holding addressing only.
