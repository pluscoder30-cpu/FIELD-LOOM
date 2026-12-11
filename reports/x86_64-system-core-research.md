# x86_64 SYSTEM core research — Stage 1 for the FIELD LOOM™ VM rebuild

Date: 2026-12-08. Research only; no code was modified.
Builds on `reports/x86_64-core-evaluation.md` (the blink evaluation).
That evaluation picked blink for **user-mode ELF** execution and stated
its scope plainly: blink "does not boot an x86_64 operating system,
firmware, or a kernel image." This report researches the fix for
exactly that defect: a core that boots a real OS image the way a PC
does — BIOS → bootloader → kernel — because Mint (Chris's Field OS
build, on his Windows machine, not available here) is an OS image of
that class.

Local environment check (this machine, 2026-12-08): `gcc`/`g++` 13.3,
`make`, `cmake`, `git`, GNU `as`/`ld`/`objcopy`, `python3` 3.12 with
tkinter importable, `Xvfb` and `xvfb-run` present. **Absent:** `nasm`,
`iasl`, `xdotool`, ImageMagick (`import`/`convert`), `xwd`, `scrot`,
any packaged Bochs/QEMU/SeaBIOS. These absences matter in §5 and §7.

---

## 1. The decisive filter first

A core for Mint must do three things at once:

1. **Execute x86_64 long mode.** Mint is an x86_64 OS. Any core whose
   CPU ceiling is 32-bit is disqualified no matter how good its
   devices are.
2. **Be a system, not a CPU.** BIOS boot means: reset vector at
   0xFFFFFFF0, a BIOS ROM, chipset, 8259 PIC, 8254 PIT, CMOS/RTC,
   8042 keyboard controller, VGA, ATA and/or floppy the BIOS and the
   bootloader can actually drive.
3. **Have a RAM funnel.** The field conversion needs guest RAM
   accesses to pass through a narrow, enumerable set of functions
   that can be redirected to the field store — the same property
   blink's `FLAG_nolinear` page-table path and mini-rv32ima's bus
   gave the two existing cores.

Filter 1 alone eliminates most of the field, on the projects' own
words:

- **86Box** emulates CPUs "from Intel 8088 through the Pentium
  *Tillamook* MMX … and Pentium Pro/Pentium II" — no long mode.
- **PCem** (86Box's parent) tops out in the same Pentium II class.
- **DOSBox-X** states it as a non-goal: "DOSBox-X contains code only
  to emulate the 8086 through the Pentium III," and directs anyone
  needing more to "consider using a PC emulator like Bochs or QEMU."
- **v86** is "around Pentium 4 level" 32-bit; its README line is
  "64-bit kernels are not supported."
- **Fake86** is 8086/80186 real mode only.

That leaves exactly three long-mode-capable candidates standing:
**Bochs**, **QEMU**, and **Unicorn** (CPU-only). They are evaluated
in depth below; the eliminated candidates are still tabled in §2
because the task asked for them and because two of them (86Box,
DOSBox-X) remain useful as device-behaviour references.

---

## 2. Candidate table

Sizes are approximate and labelled with their source; "funnel" is
the verdict on redirecting RAM to an external store.

| Candidate | Boots real OS via BIOS? | Long mode? | Size / language | Licence | Guest RAM representation & funnel | Device model | Windows | Headless Linux build |
|---|---|---|---|---|---|---|---|---|
| **Bochs 3.1** (2026-08-23) | **Yes** — DOS, Linux, BSD, Windows guests are its normal use; ships its own BIOS, 3.1 adds OVMF/UEFI via a QEMU-compatible fw_cfg device | **Yes** — `--enable-x86-64`, 386→recent x86-64 CPUs | ~417k lines total, ~332k C/C++ (gitranks count, Oct 2026); Debian sloc: 270k C++ + 25k C; source tarball 8.7 MB. C++ | **LGPL-2.1** | One contiguous aligned host **vector** allocated by `BX_MEM_C::init_memory()`; **all physical accesses funnel through `BX_MEM_C::readPhysicalPage()` / `writePhysicalPage()`**, with a host-pointer fast path also issued by `BX_MEM_C` (`getHostMemAddr`). MMIO dispatched via registered per-megabyte memory handlers. **Funnel: YES — narrow and enumerable (§4).** | Full PC: i440FX chipset (the only PCI chipset), PIIX3-class southbridge, 8259 PIC, 8254 PIT, CMOS/RTC, DMA, VGA + Cirrus + Voodoo options, ATA hard disk/CD, floppy, 16550 serial, parallel, PS/2 keyboard/mouse, NE2000/e1000, USB. Devices are plugins; I/O and memory accesses are hookable via the instrumentation framework | Native Windows builds (MSVC source zip is a first-class release artifact); also win32 display library | **Yes** — autoconf; `display_library: nogui` is a built-in option ("nogui: no display at all"); also `term` and `rfb` |
| **QEMU** (system, TCG) | Yes — the reference standard | Yes | **~1.39M lines of code** (tokei count, Nov 2026); ~1.5 MLoC of mostly C per survey; Coverity analyses 3.3M lines | GPL-2.0 | The best funnel in the class in principle — the MemoryRegion/AddressSpace tree — but it is woven through QOM, the block layer, migration, and ~300 qdev devices; RAM is a host-backed MemoryRegion the TCG JIT translates against directly | Everything, including machines Mint will never meet | Yes (MSYS2/MinGW), heavy | Yes (Meson), heavy |
| **Unicorn 2.x** | **No** — CPU only. "There is no BIOS, no devices, no scheduler… a bare processor and a blank memory space" | Yes (UC_MODE_64) | QEMU-derived C; a stripped QEMU CPU core — still hundreds of thousands of lines for the x86 target | GPL-2.0 | Host-backed regions created by `uc_mem_map`; the JIT translates against host pointers. `UC_HOOK_MEM_*` hooks exist, but routing every access through a hook defeats the JIT and is a tracing facility, not a memory architecture. **Funnel: NO (not honestly).** | **None.** Everything in §3 would have to be built | Yes, MSVC bindings/builds | Yes (CMake) |
| **86Box 6.0** | Yes — its whole purpose; needs proprietary ROM dumps per machine | **No — Pentium II / Mendocino Celeron ceiling** | Source archive 17.2 MB; C/C++; PCem-derived, hundreds of thousands of lines | GPL-2.0-or-later | PCem heritage: flat host RAM array behind a `mem_mapping` layer; the CPU recompiler works through mappings, not a single funnel. **Funnel: weak** | Superb retro coverage (5150→PCI era, dozens of boards, Voodoo, sound) — all pre-64-bit | Yes, first-class | CMake; GUI-oriented (Qt), headless is not its shape |
| **PCem** | Yes | **No — Pentium II class ceiling** | Smaller than 86Box, same lineage, C/C++ | GPL-2.0 | As 86Box | As 86Box, smaller machine set | Yes | Yes, but dated |
| **DOSBox-X** | Partial — it carries its own DOS kernel; it *can* boot guest OS images from disk, but that is a side door, not the design | **No — Pentium III ceiling, stated non-goal** | Large C++ (DOSBox lineage plus a decade of additions) | GPL-2.0 | Flat host memory buffer + an emulated paging layer (`paging.cpp`); DOS-centric address assumptions throughout | Good DOS-era set (VGA, SB16, NE2000, IDE) aimed at DOS/Win9x | Yes | Yes (autotools/SDL) |
| **v86** (copy/v86) | Yes — boots Linux, Windows ≤2000, KolibriOS, etc. in a browser | **No — "64-bit kernels are not supported"** | JavaScript + Rust→WASM JIT; not a C codebase | BSD-2-Clause | JS-side buffers; no C funnel to convert | Complete little PC (VGA+Bochs VBE, IDE, floppy, NE2000, virtio) — as a *reference*, not a merge target | N/A (browser/Node) | N/A |
| **Fake86** | Yes (DOS-class) | No — 8086/80186, real mode only | Small portable C, one-author project | GPL (project terms) | Flat array | 8259/8253, CGA/VGA, floppy/HD at int 13h level | Yes | SDL 1.2 dependency |
| **blink** (incumbent) | **No — user-mode ELF only** (the defect being fixed) | Yes, user mode | ~101k lines C in the pristine tree here | BSD-style (upstream) | Software page tables under `FLAG_nolinear`; `AllocateAnonymousPage` seam — already converted | None (host syscall layer instead) | No — POSIX, Linux-only as vendored | Yes |

### Per-candidate notes

**Bochs — separability of CPU/memory from devices.** Bochs is one
C++ program, not a library, but its internal borders are the right
ones: `BX_CPU_C` (CPU), `BX_MEM_C` (memory), `bx_devices_c` (device
manager), and a simulator interface (`bx_simulator_interface_c`)
coordinating them, with devices as loadable plugins. That the CPU+MEM
core can be lifted out and driven from foreign code is not a hope —
it is demonstrated by **bochscpu** (yrp604), which wraps Bochs in
prebuilt static libraries behind a thin C-ABI shim layer
(`cpu-cabi.cc`, `mem-cabi.cc`, `instr-cabi.cc`) and drives
`BX_CPU_C`'s loop from Rust, receiving every event back through
Bochs' own instrumentation callbacks. The pattern to copy for
field-vm is exactly that shim shape: a small `extern "C"` bridge
file set, the core untouched behind it. Bochs also has a built-in
debugger, a disassembler (`bxdisasm`), and `bximage` for disk
images — tooling the project otherwise would have to source
separately.

**Bochs — device interception/recording.** Bochs ships an
instrumentation framework (`--enable-instrumentation=<dir>`,
`BX_INSTRUMENTATION`) with hooks for instruction decode/execute
(`bx_instr_before_execution` / `after_execution` / `opcode`),
linear and physical memory accesses (`bx_instr_lin_access`,
`bx_instr_phy_access`), port I/O (`bx_instr_inp` / `outp`),
interrupts, exceptions, branches, and reset. That is the
constitution-dispatch recording surface for the system core, already
built: device and memory transactions can be recorded without
forking device code.

**QEMU — verdict.** Unchanged from the prior evaluation, and the
numbers have only grown: ~1.39M code lines, its own Meson/QOM/QAPI
world, GPL-2. The conversion discipline that produced 46-line and
two-hunk diffs on the existing cores cannot be carried through it.
Rejected on size, combinability, and licence — not on capability.

**Unicorn — what BIOS boot would require building.** Everything in
this list, from zero, against a CPU core whose home ground is
user-mode code fragments: reset state and real-mode entry at the
reset vector; a BIOS (SeaBIOS expects to run on real hardware
behaviour — PCI configuration space, SMM, a working PIT to calibrate
against, CMOS, an EBDA); i440FX-class chipset and PCI config
mechanism; dual 8259 PIC; 8254 PIT; RTC/CMOS; 8237 DMA; 8042;
16550 UART; VGA with a VGA BIOS; ATA (PIO+DMA) and floppy
controllers; A20 gate handling; and the interrupt/timer plumbing
connecting all of them to the CPU. That is writing a PC emulator
*around* a CPU — a larger, riskier build than converting Bochs,
whose PC already exists and boots. Rejected.

**86Box / PCem / DOSBox-X — why they stay in the report.** Each is a
good emulator and each is disqualified by the same single fact: no
long mode. If Mint ever needed a 32-bit sibling core they would
re-enter the conversation (86Box's device fidelity is the best in
class); for this rebuild they are reference material for device
behaviour only. All three are also GPL, which §8 flags.

**Small system emulators — the honest negative result.** The search
for a genuinely small x86_64 *system* emulator in C came up empty.
The small end of the field caps out at 80186 real mode (Fake86),
Pentium-4-class 32-bit in JS/Rust (v86), or CPU-only libraries
(Unicorn). There is no mini-rv32ima-shaped x86_64 PC waiting on
GitHub. Bochs, at ~332k C/C++ lines with an 8.7 MB source tarball,
is the smallest complete long-mode PC that exists in the open.

---

## 3. SELECTION

**Primary core: Bochs 3.1** (`bochs-emu/Bochs`, pinned at the 3.1
release, 2026-08-23), configured for x86_64, i440FX, nogui — vendored
into `pristine/` untouched, converted in `field-vm/src/` under the
same discipline as the two existing cores.

Reasons, in the order they bite:

1. **It is the only candidate that passes all three filters** —
   long mode, a complete BIOS-boot PC, and a narrow RAM funnel —
   at a size this project can hold (~332k C/C++ lines vs QEMU's
   ~1.39M; the whole source tarball is 8.7 MB).
2. **Licence:** LGPL-2.1 — the only non-GPL licence among the
   full-system candidates. Every other system candidate (QEMU,
   86Box, PCem, DOSBox-X, Unicorn) is GPL-2, which would put the
   combined published work under copyleft terms that sit badly
   next to the project's custom Dual License (§8). LGPL keeps the
   core a separable, separately-licensed component — the pattern
   the tree already uses (`UPSTREAM-LICENSE` beside vendored code).
3. **The conversion seam is proven in the wild:** bochscpu already
   extracts Bochs' CPU+MEM as static libraries behind a C ABI. The
   field conversion follows a trodden path instead of inventing one.
4. **Instrumentation is built in** — memory, I/O, interrupt and
   execution hooks are the constitution-dispatch recording surface,
   no device forks needed.
5. **It boots the test matrix in §5 today**, including UEFI guests
   via OVMF in 3.1 if Mint's boot path ever needs it, and it runs
   headless (`nogui`) on Linux and natively on Windows (MSVC) —
   Mint lives on a Windows machine, and the converted machine must
   eventually build there.
6. **Its BIOS is its own** (BIOS-bochs), with SeaBIOS and OVMF as
   drop-in alternatives Bochs already knows how to load — firmware
   becomes a configuration choice, not a project.

**What happens to blink:** nothing destructive. Blink stays in the
tree, untouched, as the **x86_64 user-mode core** — its verified
payloads (X1 freestanding, X2 static glibc, byte-identical, exit 7)
remain true and remain its job. The new Bochs core registers as a
third core in the agent protocol (suggested id: `"x86_64sys"`),
owning the claim blink never made: *x86_64 OS boot*. The prior
evaluation's scope statement is superseded only where it says the
VM cannot boot an x86_64 OS; that sentence now has an owner.

**Cost admitted up front:** Bochs is C++. The existing converted
tree is portable C99 with one-command MinGW/MSVC lines. Adding
Bochs makes the system core a C++ component behind a C-ABI shim
(the bochscpu pattern), and the Windows one-command lines gain a
C++ translation-unit step for this core only. The RISC-V core and
the field layer stay pure C99. This is the price of the only
licence-clean long-mode PC; it is paid once, at the shim.

---

## 4. The conversion surface — where Bochs' RAM funnels

All references are to the Bochs memory subsystem (`bochs/memory/`),
as documented in the project's own source layout and the DeepWiki
source walk-throughs cited in §9.

**Where RAM lives today.** `BX_MEM_C::init_memory()`
(`memory/misc_mem.cc`) allocates **one contiguous, 4096-aligned
host vector** sized guest-RAM + BIOS ROM space + expansion ROM
space + padding:

```cpp
BX_MEM_THIS vector = alloc_vector_aligned(host + BIOSROMSZ + EXROMSIZE + 4096,
                                          BX_MEM_VECTOR_ALIGN);
```

ROM images are loaded into that same vector at fixed offsets
(`rom` / `bogus` pointers are set up in the same function). This
vector is the exact analogue of mini-rv32ima's flat RAM array —
the thing the field conversion removes.

**The funnel.** Every guest physical access passes through
`BX_MEM_C` in `memory/memory.cc`:

- `BX_MEM_C::writePhysicalPage(BX_CPU_C*, bx_phy_address, unsigned len, void*)`
  — applies the A20 mask, checks monitor/mwait triggers, walks the
  registered **memory handlers** for the target megabyte
  (`memory_handlers[a20addr >> 20]`), handles SMRAM routing and
  shadow-RAM/BIOS write rules under the i440FX memory-type
  registers, stamps the page for iCache invalidation, and only
  then touches the vector.
- The matching read path, `readPhysicalPage`, mirrors it.
- The CPU's fast path for plain RAM obtains a host pointer from
  `BX_MEM_C` (`getHostMemAddr`) and falls back to the page
  functions for anything that is not plain RAM; the debugger and
  GDB stub go through `dbg_fetch_mem` / `dbg_set_mem`, which since
  2020 route through the same handler machinery.

So the seam set is small and enumerable: **one allocation function,
two page functions, one fast-path pointer function, two debug
accessors** — all inside one class. That is the same architectural
shape as blink's `AllocateAnonymousPage` + page-table seam, one
level down (physical instead of virtual).

**How field addressing hooks in, in two stages** (mirroring how
the existing cores were converted — adapter first, honest funnel
second, each stage byte-compared against stock Bochs):

- **Stage A (adapter, gets boot first):** keep the vector as a
  *working cache*, exactly as the x64 session keeps blink's page
  frames between sync points (the named D2 adapter-batching class
  in the current README). At boot, the disk image, BIOS ROM and
  every guest page the guest touches are landed in the field store
  under field addresses (4 KiB pages, matching the x64 session's
  page size); at sync/snapshot points dirty vector pages are
  re-landed and clean pages can be evicted. Guest-visible behaviour
  is stock Bochs; the store is the canonical residence. This stage
  is a small diff: `init_memory`'s allocation, a page-touch hook
  in the two page functions, and the session glue.
- **Stage B (true funnel):** replace the vector with per-page
  resolution inside `readPhysicalPage` / `writePhysicalPage` /
  `getHostMemAddr`: the physical page number indexes the session's
  field directory (one 256-bit field address per 4 KiB page, the
  x64 session's model), `fm_resolve` returns the landed frame, and
  the access is served from it — the process holds addressing, the
  payload lives in the store, same as both existing cores. ROM
  regions resolve to read-only landed payloads; the handler/MMIO
  dispatch in the page functions is *already* Bochs' own, and each
  MMIO transaction additionally records its constitution unit via
  the instrumentation hooks (`bx_instr_phy_access`,
  `bx_instr_inp/outp`), the same way the RISC-V session records
  UART/CLINT/syscon transactions.

**Named hazards the conversion must audit in the pinned tree**
(stage 2 work, listed now so they are not surprises):

1. **iCache coherence.** Bochs caches decoded instructions per
   physical page and invalidates on write *stamps* maintained in
   the page functions. Field re-landing must preserve stamp
   semantics exactly, or the converted core runs stale guest code
   after a self-modifying write. Keeping all writes flowing
   through `writePhysicalPage` (never around it) preserves this.
2. **Direct vector indexing outside the funnel.** ROM loading,
   `dbg_*` accessors, and any device that caches a vector pointer
   at init must be enumerated in the pinned 3.1 tree; each is
   either routed through the seam or listed as a named divergence,
   per project discipline. DMA is the sensitive case: Bochs
   devices perform DMA through `BX_MEM_C` methods (they do not
   hold raw RAM pointers by design), but this must be *verified
   per device enabled in the build* (ATA DMA and the floppy/DMA
   controller first), not assumed.
3. **A20, SMRAM, shadow RAM.** The page functions' special-region
   logic (A20 wrap, 0xA0000–0xBFFFF SMRAM, 0xC0000–0xFFFFF shadow
   writes under i440FX PAM registers) must survive conversion
   untouched — SeaBIOS and option ROMs exercise all three during
   a normal boot.
4. **SMP.** Bochs multiprocessor simulation is documented as
   experimental. Configure **one CPU**; Mint's boot does not need
   SMP to be proven, and a second CPU doubles the funnel's
   concurrency surface for no stage-1 gain.

**Build shape for the conversion:** `./configure` with
`--enable-x86-64 --enable-pci --with-nogui
--enable-instrumentation=<field dir>` plus the debugger off for
the converted build (the debugger's `dbg_*` path is a second
funnel entrance; keep it out until Stage B accounts for it).
Autoconf is a new build-system guest in this tree — the vendored
build should freeze the configure output (`config.h`) the way
blink's vendored `config.h` is already frozen, so the field-vm
`Makefile` stays the one build entry.

---

## 5. Verification OS

The test OS has one job: prove BIOS → bootloader → **long mode** →
measurable output, deterministically, buildable in *this*
environment (gcc 13 + GNU as/ld; no nasm, no iasl).

### Primary: a self-authored long-mode test kernel ("LMTEST")

A ~300-line freestanding kernel written for this project:

- A 512-byte boot sector (GNU `as` or Python-generated bytes — no
  nasm required) loads the kernel via BIOS int 13h, exactly the
  path a real bootloader takes.
- The kernel sets up a GDT, enables PAE + long mode
  (EFER.LME, CR0.PG), builds identity page tables, enters 64-bit
  mode, and then emits a **fixed, checksummable transcript on
  COM1 (0x3F8)**: a magic line, the CPUID vendor/max-leaf, a
  computed constant (e.g. a fixed arithmetic chain whose result
  is known), a RAM-pattern write/read-back digest over a defined
  physical range, and a final `LMTEST PASS <digest>` line before
  halting. It also writes a known string into VGA text memory at
  0xB8000 so the framebuffer can be screenshot/dump-compared.
- Serial is the measurement channel on purpose: bytes on a wire
  are byte-comparable against stock Bochs, the same standard the
  existing battery applies to UART output on the RISC-V core.
  The digest over a RAM range doubles as the first field-store
  cross-check: the same digest must be reproducible by reading
  the landed pages back out of the store.

This is the only candidate that tests the *exact* capability Mint
needs (long-mode entry from a BIOS boot) with output an agent can
verify without eyes. It is also fully licence-clean (written here)
and has no download dependency.

### Fallback: KolibriOS floppy image

KolibriOS — a complete GUI OS on a single 1.44 MB floppy image,
GPL-2.0, needs an i586 and 12 MB RAM, boots in seconds, exercises
BIOS boot, floppy, VESA VGA, keyboard and mouse end-to-end. It is
the "a real third-party OS, not our own code, booted" witness —
the role the publisher's Linux image plays for the RISC-V core.
**Its limit is hard: KolibriOS is 32-bit only**, so it can witness
the machine but never long mode; it complements LMTEST, it cannot
replace it. Obtainable as a nightly floppy image from the project
(nightly builds are the distribution; latest stable is old).

### Also evaluated

- **xv6 (x86)**: MIT-licensed teaching OS, ~10k lines, boots from
  a BIOS boot sector into 32-bit protected mode, prints to serial
  and VGA, builds with gcc `-m32` + `ld -m elf_i386` (freestanding;
  no multilib headers needed). A good *second* fallback and a
  readable reference for what a minimal kernel expects from the
  machine — but also 32-bit only, and its public x86 tree is
  unmaintained upstream (the course moved to RISC-V). Ranked below
  KolibriOS as a witness because building it is one more variable
  than downloading a floppy image.
- **SeaBIOS as firmware**: not an OS, but the firmware question
  inside the test. Bochs' own BIOS is the stage-1 default (it is
  what stock Bochs is byte-compared with). SeaBIOS (LGPL-3, ships
  as 128K/256K ROM images, builds with gcc + python3 + **iasl —
  not installed here**, so use a prebuilt `bios-256k.bin` or
  install iasl in the build stage) becomes the alternate-firmware
  test in stage 5 (§6): if LMTEST and KolibriOS boot under both
  BIOSes, the machine — not one firmware's quirks — is what was
  proven.
- **A real 64-bit Linux** (e.g. a minimal bzImage): the strongest
  possible witness and the wrong stage-1 test — too many moving
  parts to localise a first-boot failure. It is the natural
  stage-4/5 graduation test once LMTEST passes.

**Recommendation:** LMTEST primary, KolibriOS fallback/witness,
SeaBIOS as the alternate-firmware axis, xv6 as reference reading.

---

## 6. COMBINE candidates (stage 5 merge list, ranked)

Ranked by value-per-conversion-cost. "Merge" means vendored into
this tree under the project's pristine/converted discipline.

| # | Candidate | Repo / source | Licence | Size | What it replaces / improves | Conversion cost |
|---|---|---|---|---|---|---|
| 1 | **SeaBIOS + SeaVGABIOS** | coreboot SeaBIOS (packaged configs: `config.seabios-128k` / `-256k`) | LGPL-3 | 128–256 KB ROM images; C source | Alternate firmware axis: proves the machine against the BIOS QEMU/KVM use, not only Bochs' own BIOS; SeaVGABIOS likewise for the VGA ROM. If Mint's boot assumes SeaBIOS-class behaviour (fw_cfg, boot menu, ACPI tables), this is the firmware it will meet | **Low** — a ROM image swap in bochsrc + a second boot-test row in the battery. Building from source needs `iasl` (absent here; install or use prebuilt ROMs) |
| 2 | **bochscpu's C-ABI shim pattern** | yrp604/bochscpu (`cabi/cpu-cabi.cc`, `mem-cabi.cc`, `instr-cabi.cc`) | Check before copying code (not stated in the material reviewed); the *pattern* needs no licence | ~4 shim files | The embedding shape for §3's C++ cost: how to drive `BX_CPU_C`/`BX_MEM_C` as static libraries behind `extern "C"` — directly reusable as the field session's bridge design | **Low as a design reference; medium if code is lifted** (licence check first, then adapt to the pinned Bochs 3.1 internals) |
| 3 | **Zydis (amalgamated)** | https://github.com/zyantific/zydis | **MIT** | Single header + single source (amalgamated distribution); no dependencies, no malloc, C11 | The disassembler for trace/diagnose output on the x86_64 cores — 64-bit-correct, actively maintained, and *not* LGPL, so trace tooling stays licence-light. (Bochs' bundled `bxdisasm` remains the in-core decoder view; Zydis serves the agent/diagnose side) | **Trivial** — drop in two files; CMake or direct compile; builds on Windows (MSVC) and Linux |
| 4 | **Limine bootloader** | https://github.com/Limine-Bootloader/Limine | **BSD-2-Clause** | Prebuilt binaries distributed; C + nasm to build | A real, modern bootloader (BIOS + UEFI, Multiboot 1/2, its own protocol, chainloading) for stage-5 disk-image tests: LMTEST grows from "boot sector loads kernel" to "a production bootloader loads a 64-bit kernel from a FAT disk image" — the shape Mint's own boot will resemble. Also the fallback bootloader if Mint's loader expectations are Limine-class | **Low** — use the binary release + `limine bios-install` on an image file; no source merge needed |
| 5 | **Header-only 16550 UART** (RISC-V-emulator-Devices) | Marc Ketel's device library (header-only C: `RiscvEmulatorDeviceUart16550.h` + CLINT + SYSCON headers) | Verify in repo before merge (not stated in the material reviewed) | Single headers | A clean-room-readable 16550 reference implementation — useful when Mint-facing device work needs a UART whose every register behaviour can be read in one sitting, and as the cross-check spec for Bochs' serial device recordings. (For the PC core itself, Bochs' own serial device stays; this is reference/sparring material, and its CLINT/SYSCON headers are kin to the RISC-V side) | **Low** (headers), value is reference-grade rather than a drop-in PC part — its map is MMIO/RISC-V-flavoured, Bochs' UART is port-I/O |
| 6 | **Bochs' own bundled tooling** (`bximage`, debugger, instrumentation examples) | Inside the Bochs tree | LGPL-2.1 (same as core) | Already vendored with #0 | `bximage` makes the ATA/floppy images the battery boots; the instrumentation `example0/1/2` dirs are working starting points for the constitution-recording hooks; the built-in debugger is the interactive fault-finder for first-boot hangs | **Zero merge cost** — arrives with the core; the work is wiring, not merging |
| 7 | **v86 device implementations (reference only)** | copy/v86 | BSD-2-Clause | JS/Rust | Readable, small, complete device models (IDE, VGA+VBE, floppy, NE2000) in a modern codebase — the best *reading* reference when a Bochs device behaves unexpectedly and a second opinion is needed | **Not mergeable** (language); value is diagnostic reading only |
| 8 | **DOSEMU2's 16550 (reference only)** | dosemu2 serial tree (Mark Rejhon's 16550A emulation) | GPL | ~100 KB of heavily commented source | The most battle-tested written-down 16550 behaviour notes in the open; settles register-edge questions (FIFO triggers, modem lines) when specs disagree | **Not mergeable** (GPL, and entangled with DOSEMU); reading only |

Not found / not recommended: a standalone small ATA or VGA-text
implementation worth merging *separately* — Bochs already contains
both, maintained, and a second implementation would be a second
source of truth. The combine value on the device side is in
references (#5, #7, #8), not in parallel devices.

---

## 7. tkinter GUI under Xvfb — screenshot QA notes

For the front-end work (a tkinter surface driving the machine),
the standard headless recipe, checked against this machine:

**Present here:** `Xvfb`, `xvfb-run`, python3 with tkinter.
**Absent here (install before relying on them):** `xdotool`,
ImageMagick (`import`), `x11-apps` (`xwd`), `scrot`. Any one of
ImageMagick or xwd+convert covers screenshots; xdotool covers
synthetic clicks/keys.

**Standard practice:**

1. Start the display *before* the app, at a fixed geometry, and
   pin it for the whole session:
   `Xvfb :99 -ac -screen 0 1280x720x24 &` then `DISPLAY=:99`, or
   one-shot it: `xvfb-run -a -s "-screen 0 1280x720x24" python3 app.py`
   (`-a` picks a free server number instead of colliding on :99).
2. **Wait for the window, don't sleep a fixed time:** poll
   `xdotool search --name "<title>"` (or Tk's own `winfo_exists`)
   until the window maps; fixed sleeps are the classic flake.
3. Screenshot the root window or the named window:
   `import -window root shot.png`, or by id from
   `root.winfo_id()`: `xwd -id <id> -out shot.xwd` then convert.
   PIL's `ImageGrab` does **not** work against Xvfb on Linux —
   don't reach for it.
4. Drive input with `xdotool mousemove X Y click 1` / `key`, then
   re-screenshot; the loop is look → act → look.
5. Kill the app and Xvfb at the end; stale `/tmp/.X99-lock` files
   from a killed run will make the next `:99` fail to start —
   `xvfb-run -a` sidesteps this entirely.

**Pitfalls specific to tkinter/Xvfb:**

- Bare Xvfb has **no window manager**: windows are undecorated,
  focus follows nothing, and `wm_attributes`/transient dialogs
  can map off-screen or behind the root. If a dialog "never
  appears," dump the root window before blaming the app.
- `-ac` disables X access control — fine on a private VM, never
  forward that display.
- Fonts under Xvfb are whatever the host has; a layout that fits
  on the Windows target can wrap here. Treat screenshots as
  *behaviour* evidence (state, text, values), not pixel-perfect
  layout proof.
- For guest-screen QA specifically, prefer the machine's own
  framebuffer (Bochs `rfb` display library, or a VGA-memory dump
  through the agent protocol) over photographing a host GUI
  window: the framebuffer *is* the guest's screen, with no host
  compositor in between. Xvfb QA is for the front end's own
  windows; framebuffer capture is for the guest.

---

## 8. Licensing / provenance notes (not legal advice)

The project publishes on GitHub under its custom **Dual License**,
with vendored components kept in `pristine/` + converted copies,
each carrying its upstream licence (the tree already does this:
`field-vm/src/UPSTREAM-LICENSE`, blink's and mini-rv32ima's
licences in `pristine/`). Provenance facts that bear on the
selection, stated as facts about the licences, not advice:

- **Bochs is LGPL-2.1.** LGPL components are routinely published
  alongside differently-licensed work provided the LGPL part stays
  identifiable and its source (with modifications) is offered, and
  — for static linking — the combined work is provided in a form
  that lets a user relink against a modified LGPL library. The
  project's existing shape (pristine tree published, converted
  tree published, diffs enumerated in reports) already produces
  exactly the paper trail LGPL compliance is made of. The C-ABI
  shim design (§3) also keeps the LGPL component behind a visible
  boundary, which is the architecture LGPL contemplates.
- **The rejected system candidates are GPL-2** (QEMU, 86Box,
  PCem, DOSBox-X, Unicorn). GPL copyleft reaches the *combined
  work* distributed as one program; a Dual-License project that
  statically combined a GPL core would face a genuine terms
  conflict on its own code. This is a second, independent reason
  the selection lands on Bochs — recorded here so the decision
  doesn't have to be re-derived.
- **SeaBIOS is LGPL-3** and its ROM images are separate files,
  loaded at runtime, not linked — the cleanest possible posture,
  and one more reason it is the stage-5 firmware rather than a
  code merge. Bochs' own BIOS and VGABIOS carry their own notices
  inside the Bochs tree (the VGABIOS is LGPL'd, updated to 0.9d in
  3.1); OVMF (EDK II, BSD-2-Clause-Patent) only enters if UEFI
  testing does.
- **The stage-5 combine list was licence-screened:** Zydis (MIT)
  and Limine (BSD-2) merge cleanly; the two "verify first" entries
  (#2, #5) are marked as such precisely because their licences
  were not established in this pass — no code from either should
  be copied until that is read in the repo itself.
- **Guest images are not code merges:** KolibriOS (GPL-2) and xv6
  (MIT) are *test payloads* — distributed, if at all, as data the
  machine runs, which is a different posture from linking; keep
  them in `workloads/` with their licences attached, as the
  current tree already does for its payloads.
- Keep the per-component licence files byte-identical in
  `pristine/` (current practice) and record the Bochs version pin
  and the enumerated conversion diff in the final report, as was
  done for blink and mini-rv32ima.

---

## 9. Honest risks and limits

1. **Bochs is slow.** It is a pure interpreter (no JIT, no host
   virtualisation). Booting a real OS takes wall-clock patience,
   and a full Mint boot will be measured in minutes-class time,
   not seconds. The existing cores' measured pattern (converted
   machine slower per instruction than stock) will repeat, and
   Stage B's per-access field resolution will cost more than
   Stage A's cached vector. If Mint's boot is heavy, the battery
   will need instruction-budget chunking through the agent
   protocol — which the protocol already supports (`run` takes a
   step budget).
2. **C++ in a C99 tree.** The shim contains the damage, but the
   Windows one-command build story gets longer for this core, and
   "ready by construction" for the system core cannot be claimed
   until someone runs the MSVC/MinGW build on Windows. Bochs
   upstream ships MSVC source archives, so the path exists; it is
   unverified *here*.
3. **Mint's exact boot expectations are unknown.** Mint is not
   available in this environment. The defence is generality: a
   faithful stock PC (Bochs + its BIOS, SeaBIOS as the alternate
   axis) is the widest target a BIOS-boot x86_64 OS can aim at.
   If Mint turns out to require something exotic (a specific
   chipset beyond i440FX, >RAM sizes Bochs configures, a device
   Bochs lacks), that surfaces at integration, not before. Bochs'
   chipset choice is exactly one (i440FX) — there is no second
   chipset to fall back to inside Bochs.
4. **The funnel audit is stage-2 work, not done here.** §4 names
   the seam from documentation and source walk-throughs; the
   enumerated list of every direct vector access in the pinned
   3.1 tree (hazard #2) has not been produced yet. If that audit
   finds a hot path that bypasses `BX_MEM_C` entirely, Stage B's
   diff grows. Stage A's adapter shape is insulated from this
   risk; Stage B is not, and the report says so now.
5. **Firmware build tooling is incomplete here.** SeaBIOS builds
   need `iasl` (absent); LMTEST avoids nasm by using GNU `as`, but
   Limine builds want nasm. Both are one package install away in
   the build stage; neither blocks stage 1.
6. **86Box-class fidelity is knowingly traded away.** For
   pre-64-bit guests 86Box is the better emulator; it is rejected
   solely because Mint is 64-bit. If a future requirement adds a
   32-bit system core, this report's table is the starting point,
   and the GPL question in §8 returns with it.
7. **Research limits.** Sizes for 86Box/PCem/DOSBox-X/Unicorn are
   order-of-magnitude from secondary sources, not fresh `cloc`
   runs; Bochs' funnel description rests on the project's source
   documentation and walk-throughs, not on a local build (Bochs is
   not installed here). Every load-bearing claim for the build
   stages — the §4 seam list above all — should be re-verified
   against the pinned 3.1 tree as stage 2's first act, the same
   verify-before-claiming discipline the existing cores were
   built under.

---

## Sources

- Bochs architecture, `BX_MEM_C`, memory handlers, ROM loading:
  https://deepwiki.com/bochs-emu/Bochs ·
  https://deepwiki.com/svn2github/bochs/4.1-physical-memory-and-handlers ·
  https://deepwiki.com/svn2github/bochs/4.2-rombios-image-loading
- Bochs instrumentation hooks:
  https://deepwiki.com/svn2github/bochs/7.4-instrumentation-framework
- Bochs CPU-as-library precedent (bochscpu C-ABI shims):
  https://deepwiki.com/yrp604/bochscpu/1.2-architecture:-rust-less-greater-c++-boundary
- Bochs x86-64 support, LGPL, guests, 3.1/OVMF:
  https://en.m.wikipedia.org/wiki/Bochs#Use ·
  https://www.freshports.org/emulators/bochs/
- Bochs size (line counts):
  https://gitranks.com/repo/bochs-emu/Bochs/contributors ·
  https://sources.debian.org/src/bochs/3.0%2Bdfsg-1/TESTFORM.txt
- Bochs configuration, `nogui`, i440FX, plugins:
  https://manpages.ubuntu.com/manpages/jammy/man5/bochsrc.5.html ·
  https://bochs.sourceforge.io/doc/docbook/user/bochsrc.html
- 86Box CPU ceiling, GPL-2, building:
  https://en.wikipedia.org/wiki/86Box · https://github.com/86Box/86Box
- DOSBox-X CPU ceiling (stated non-goal):
  https://github.com/SkyN9ne/DOSBox-X ·
  https://www.thegeeksclub.com/platforms/dosbox-x/
- Unicorn (CPU-only, GPL-2, x86_64):
  https://www.unicorn-engine.org/ ·
  https://www.thegeeksclub.com/platforms/unicorn-engine/ ·
  https://berkner.tech/unicorn-engine-emulation/
- QEMU size and memory architecture:
  https://octocounts.com/github/qemu/qemu/commit/2bfbe39d0fff8af881cffe2bab9b615e77807c35?analysis=%7B%22ignoredDirs%22%3A%5B%5D%2C%22ignoredLanguages%22%3A%5B%5D%2C%22profile%22%3A%22default%22%2C%22includeDocs%22%3Afalse%2C%22includeGenerated%22%3Afalse%7D&reportId=0ed1cd0cd1ab0681135bc056d6449ccd059412e269e0480d71b79c96b24abcbd ·
  https://anekoique.github.io/virtualization/systems/qemu/
- v86 (32-bit only, device list, BSD-2):
  https://www.reviewramble.com/github-repos/v86
- Fake86 (8086/80186 real mode):
  https://forum.osdev.org/viewtopic.php?t=25209
- SeaBIOS (LGPLv3, 128K/256K configs, build requirements):
  https://git.almalinux.org/rpms/seabios/src/commit/f8d03f28fb7b692935ac788bda509babd4a31ab2/seabios.spec
- KolibriOS (1.44 MB floppy, GPL-2.0, i586/12 MB, 32-bit):
  https://en.wikipedia.org/wiki/KolibriOS
- xv6 (MIT, 32-bit x86 teaching OS):
  https://pdos.csail.mit.edu/6.828/2011/xv6.html
- Limine (BSD-2, Multiboot 1/2, BIOS+UEFI, x86-64):
  https://github.com/Limine-Bootloader/Limine
- Zydis (MIT, amalgamated, no dependencies):
  https://github.com/zyantific/zydis
- Header-only 16550/CLINT/SYSCON device library:
  https://www.atoomnet.net/projects/risc-v-emulator-devices
- DOSEMU 16550A emulation notes (GPL, reference):
  http://www.dosemu.org/docs/README-tech/1.1.3.7/x2372.html
- Xvfb headless GUI workflow (Xvfb + xdotool + ImageMagick):
  https://skills.lc/KanarXD/opencode_container_sandbox/kanarxd-opencode-container-sandbox-image-agents-skills-desktop-app-interaction-skill-md ·
  https://www.pythontutorials.net/blog/is-there-any-way-to-use-tkinter-with-google-colaboratory/
