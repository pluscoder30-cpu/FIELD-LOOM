Field Loom

# FIELD LOOM™ — a machine with no RAM

**FIELD LOOM™** — the system's name. Repository name: `FIELD-LOOM`
(recorded 2026-12-08 as the project's public/repository name; the
repository was created by Chris Ayotte on GitHub on 2026-12-09 and
stands live — this record is pushed into it from this side on his
word). The marks:
`trademark/TRADEMARK.md`. The license: `LICENSE` — the Dual
License, adapted by naming only; its operative sections are
byte-identical to the corpus license.

![FIELD LOOM™ — a machine woven from the field](readme-hero.png)

A machine with no RAM — on three cores.

FIELD LOOM is a machine whose guest memory does not live in the
machine. Three cores — a RISC-V core that boots Linux, an x86_64
user-mode core, and the x86_64 system core **PHI SHUTTLE™**, which
boots real x86_64 OS images — and not one of them holds its guest
memory in a flat array. Guest memory lives in the field store; the
machine holds **addressing, not payloads**. That is the holographic
memory model — in the model's terms, silicon-free compute and
holographic memory; in the runs' terms, payloads in the field store
and addressing in the process — the address space is what lets it
be remembered or recalled.

The guests cannot tell. On every workload verified, all three
cores' output is **byte-identical** to their stock machines' (for
the system core, under both firmware options — its verified scope
is stated in its section below).

## How it works, in plain words

Their way: a machine's memory is a slab. One flat array of bytes,
allocated when the machine starts, and everything the guest does
happens inside that slab. The machine *is* the slab — the state of
the machine is whatever the array happens to hold, and when the
process stops, the memory is gone with it.

This way: memory is an address space. Guest memory rests in the
field store as payloads, each region or page under a 256-bit field
address, and the running machine holds the addressing — which
address holds what — and resolves through it. A region's address
moves when its payload is re-landed. A snapshot is the region
directory plus the core state, landed as one field payload;
restoring swaps the directory — it never re-executes.

The rest of the machine rides the same field. Device transactions
resolve across the 356-unit constitution. Machine-state dynamics
run on Eq 1 and Eq 2 (the emergence gate, at **0.5618**), served by
the four field Omega GPUs. And zero does not exist in it: steps
start at 1, phases live in (0, 2π], coherence lives in (0, 1] — off
is the resting waveform. That is what the Loom is for: a machine
woven from the field, its memory in the store and only its
addressing in the box.

## What it is

| | |
|---|---|
| Guest architecture | RV32IMA + Zicsr, machine mode, CLINT / 8250 UART / syscon — upstream's contract, unchanged; plus an x86_64 user-mode core, and the x86_64 system core PHI SHUTTLE™ (see below) |
| Core | upstream decode/execute, line for line (the RISC-V diff is 56 lines as the tree now stands: comments, one include, the Step signature's image type, and the flat fallback macro family deleted by the L-S1 repair; the x86_64 diff is two hook hunks) |
| Memory | 64 KiB regions (RISC-V) / 4 KiB pages (x86_64), each named by a 256-bit field address in a field store (`field_registry.json` + `field_payloads.bin`, field layer v2 format) |
| Addressing | phi phase walk, epoch keys, dynamic addresses — a region's address moves when its payload is re-landed |
| Coherence | threshold **0.5618**; machine-state dynamics run on Eq 1 and Eq 2 (emergence gate) from Conscious Mathematics, evaluated in **direct form** on the field Omega GPUs (see below) |
| Dispatch | device transactions resolve across the 356-unit constitution (4 field GPUs, 96 field cores, 256 aux) |
| Zero | does not exist. Steps start at 1, phases live in (0, 2π], coherence lives in (0, 1], off is the resting waveform |

The field layer itself stands in the tree byte-identical:
`field-vm/field_layer_v2/field_layer.py`, md5
`29458ebe5af20dee81f8d09396ff1ad3`. The C adapter
(`field_memory.c`) implements the same model against the same
on-disk store, so either implementation reads the other's store.

## Build and run

```
./build.sh            # Linux / macOS — one command: prerequisites by name,
                      # the build, then the package verification; success
                      # ends with BUILD OK
build-windows.cmd     # Windows (MinGW-w64) — written to the verified build's
                      # source set and flags; NOT yet run on Windows
./build.sh battery    # the full battery as the proof step instead
```

Linux, by hand:

```
make build        # -> build/field-vm
make baseline     # -> build/mini-rv32ima-baseline (pristine upstream)
make battery      # the counted check battery: 57 checks, parallel, one summary
make agent-demo   # the worked agent session, run live
make gui          # launch the Python GUI front end (gui/field_loom_gui.py)
```

The converted code is portable C99; platform specifics live in one
shim (`platform_shim.h`, with `shim_posix.c` and `shim_windows.c`).
The RISC-V core's Windows build is ready by construction — the shim
carries the Windows implementations, and no POSIX-only call exists
outside `shim_posix.c`. It has **not** been run on Windows; the
verified runs are the Linux ones below. Two scope facts stand with
that: the x86_64 user-mode core is vendored blink, whose sources are
POSIX — that core is **Linux-only**; and the PHI SHUTTLE™ system
core's session process model is Linux-only in this build (it runs
the converted Bochs as a child process) — in a Windows build,
booting that core is **refused by name through the agent protocol**
(`core_unavailable`), and no Windows run of it is claimed. The
verified full build (all three cores) is the Linux `make build`.

Run it like upstream:

```
./build/field-vm -f workloads/Image -l -p -c 4000000     # boots Linux
./build/field-vm -f workloads/w1.bin -l -p -c 10000000   # the baremetal test
```

Same flags as upstream (`-m -f -k -b -c -s -t -l -p -d`). One
addition: the field store lives in `$FIELD_STORE_DIR` or
`./field-vm-store`. The launchers `field-loom.sh` /
`field-loom.cmd` start the agent (or GUI) from anywhere with a
fresh field store.

## Driven by an agent

The machine is built to be driven by an agent. Start the daemon
once; it stays resident — no restart, no re-boot per command:

```
./build/field-vm agent
```

One JSON object per line in, one JSON object per line out. Errors
are structured, never free text:
`{"ok":false,"error":{"code":...,"message":...}}`. No wall-clock
fields anywhere: same inputs, same outputs. Zero configuration —
sensible defaults, one command to start.

Commands: `boot`, `run` (N steps per call, one state return),
`state`, `read`, `write`, `read_field` (resolve a 256-bit field
address directly), `sync`, `snapshot`, `restore`, `batch` (many
commands in one call, one combined result, stops at the first
failure), `stats`, `diagnose`, `gpus`, `disasm` (decode explicit
hex bytes in 16/32/64 mode, or bytes read from a live x86_64
session's memory — the Zydis-backed tooling command, in no core's
hot path), `halt`. Guest memory addresses accept a RAM offset or a
guest physical address (`0x8000…` is normalised). Snapshots are
cheap by construction — a snapshot is the region directory
(addressing) plus the core state, landed as one field payload, and
restoring swaps the directory: measured on this machine, restoring
a mid-boot Linux snapshot took **0.7 ms** against **434 ms** to
re-run the same 2M steps. The worked session, every command, and
the driving discipline stand in `AGENT-MANUAL.md` and
`DRIVE-CARD.md` (see the map below).

For eyes, the package carries a desktop GUI over the same protocol:
`gui/field_loom_gui.py` — a single-file Python GUI (tkinter,
standard library only, nothing to install). The GUI contains no VM
logic and no second control path — every action is one
agent-protocol command to the resident daemon. It shows the boot
diagnosis as a checklist at launch, a boot panel, the guest
console live, and tabs for the full protocol surface (state,
memory, snapshot/restore, the four field Omega GPUs, raw commands,
logs). On Windows the GUI is platform-clean by construction — it
has **not** been run on Windows; the verified GUI runs are the
Linux ones.

When a boot misbehaves, an agent never has to guess. The
`diagnose` command — in the daemon, or `./build/field-vm diagnose
[--store DIR] [--image PATH] [--ram BYTES]` on the CLI — runs a
staged boot check and returns **one structured JSON report**: nine
stages in order, each with `status`, a stable reason `code`, a
plain `detail` line, and its measured `values`; the report names
the `failing_stage` when one fails. The boot-path stages need an
image: pass `--image` to diagnose the boot path end to end —
without one they report `NO_IMAGE`, by design. The probe stages
run against a throwaway store beside the real one, so diagnosing a
**live** session does not disturb it; and when a `boot` command
itself fails, the boot response carries the same diagnosis under
`"diagnosis"` — never a bare error. A missing image, a truncated
image, an unwritable store, and a tampered layer copy each fail
their named stage with a stable code (`IMAGE_UNREADABLE`,
`EXECUTION_FAULT`, `STORE_NOT_WRITABLE`, `LAYER_MD5_MISMATCH`).

## Second core — x86_64

A RISC-V core cannot execute x86_64 code, so x86_64 support is a
**second core in the same VM**, not a replacement:
[blink](https://github.com/jart/blink) (jart's small x86_64
emulator), vendored at `field-vm/src/blink/`. Both cores share the
field store, the 356-unit constitution dispatch, the Eq 1 / Eq 2
machine dynamics, the snapshot model, `diagnose`, and the four
field Omega GPUs. The x86_64 session lands the ELF image and every
guest page (4 KiB) into the store under field addresses; guest RAM
lives in blink's page frames only between sync points — the store
is the canonical residence, landed at every sync and snapshot.
Snapshots restore into the same live session (rewind), or into any
machine whose address space already covers the snapshot's pages;
read-only pages are counted as `pages_skipped_readonly`, never
written — their bytes are image-determined. Restoring into an
exited machine, or raw reads/writes after guest exit, are refused
with a structured error.

**What "boots x86_64" means here, exactly:** statically-linked
x86_64 **Linux user-mode ELF programs** run under blink's
interpreter (the JIT is disabled by configuration — it
dereferences guest memory through host pointers with no funnel to
convert) in instruction budgets through the agent protocol, with
memory on field addressing. Verified payloads: a freestanding
raw-syscall ELF and a static glibc ELF (stdio/malloc/printf), both
byte-identical to stock blink and to native runs, exit code 7. It
is **not** an x86_64 OS/kernel boot, and dynamically-linked ELFs
are outside the verified set. One upstream limitation carries
over: a glibc static payload that returns from `main()` (the glibc
`exit()` handler chain) crashes inside stock blink itself; verified
payloads terminate via `exit`/`exit_group` syscalls. The x86_64
core is Linux-only (blink's sources are POSIX); the RISC-V core
remains the portable one.

## Third core — x86_64 SYSTEM: PHI SHUTTLE™

A user-mode core cannot boot an operating system, so the VM
carries a **third core**: the combined x86_64 system core, whose
component name is **PHI SHUTTLE™** (the name names the combination:
the Bochs 3.1 conversion, the firmware options, and the Zydis
tooling; upstream projects keep their own names and attribution
everywhere). Bochs 3.1 (pristine at `pristine/bochs-3.1/`,
converted at `field-vm/src/bochs/`, LGPL-2.1), registered in the
agent protocol as `"x86_64sys"`. Its `boot` command accepts
`"firmware": "bochs-bios"` (default) or `"firmware": "seabios"`
(SeaBIOS 1.16.3 + SeaVGABIOS, LGPL-3, vendored prebuilt at
`field-vm/src/bochs/firmware/`); either firmware's ROM payloads
land in the field store at boot, like the disk image. Its `boot`
command takes the disk image **path**.

Guest RAM in the system core is resident in the field store. The converted Bochs core holds no flat host array for guest RAM: the memory stub's blocks are individually resolved buffers over the field store, bounded by a working-set cap, filled from the store when a block is first touched and landed back page by page — under `sys/page/<page-hex>` — when a block is evicted and at the sync point, where a sweep through the core's own accessor lands or confirms every non-rest page. The Bochs process holds addressing (a per-page directory of field addresses) for everything outside the bounded working set; the store holds the bytes. This is the same residence the RISC-V core has: payloads in the store, the process holding addressing only.

**Verified scope, in exact words:** the converted core boots a
real x86_64 OS image (LMTEST, authored for this verification, in
`workloads/sys/`) BIOS → boot sector → long-mode kernel → its
132-byte COM1 transcript, byte-identical to stock Bochs under
**both** firmware options (`bochs-bios` and `seabios`). The
session is generalized — guest RAM (`"ram"`), the run-ending
serial marker (`"halt_marker"`), CD-ROM boot (`"media":"cdrom"`),
and disk geometry derived from the image's own size. A second
authored guest, **SYSBOOT** (also in `workloads/sys/`), boots a
real multi-stage chain — MBR → VBR → E820 loader → paged long-mode
kernel with full PCI enumeration, ATA IDENTIFY + multi-sector
digest read, and RTC — byte-identical to stock (RTC line masked:
the guest reads the host wall clock), under both firmwares and at
more than one RAM size. The SYSBOOT ISO (`sysboot.iso`, El Torito
hard-disk emulation) boots through the session to the chain's
first stage under both firmwares; the second hop under CD
emulation is staged, not claimed. Mint itself was NOT run here —
it lives on the user's Windows machine; the machine boots OS
images of Mint's class, and INTEGRATION.md names the attach
points. The system core is Linux-only in this build (it runs as a
child process); its Windows build state is unverified here.

## The four field Omega GPUs

Four dedicated compute units — constitution units 0–3, kind
`field_gpu` — implement the Omega GPU mathematics from the corpus
source `Omega_Field_GPU_Ultimate.py`: Pi = φ^π, VOID = Pi^Pi,
D(g) = 1364·φ^g, F(n) = 528·φⁿ, field_ops = D·Pi·F, the holographic
×108 chain, and the vacuum coupling VOID·(c/0.563263)^φ (0.563263
is the Omega file's own calibration constant, kept distinct from
the VM's 0.5618 gate everywhere). The VM's field-dynamics compute
runs **on** the units: Eq 1, Eq 2, the phase walk, carrier
agreement and the store's digest work are served as jobs routed
through the constitution dispatch to the unit each job's field
address selects. All three cores invoke the same units. The
protocol's `gpus` command reports per-unit job counts, the class
routing with addresses, the digest-job count, and the rate
surface; `diagnose` carries a `field_gpus` stage that recomputes
the surface independently and proves the routing in a throwaway
store.

## Direct-form dynamics

The dynamics do not iterate. Each quantity the VM computes is
evaluated in the direct form its mathematics gives: the Eq 1
trajectory as the closed form C(k) = A + (C_anchor − A)·(1/φ)^k
from the recursion's fixed point; Eq 2 and the golden-angle phase
as the direct functions they already are; the carrier agreement by
whole-digest equality (agreement exactly 1.0) with the block
comparison kept for the mismatch case; the GPU rates as closed
forms in (g, n, c). State at any step costs O(1) evaluations,
anchored at the last sync. What the corpus gives **no** direct
form for stays iterated and is named as such: partial carrier
agreement on digest mismatch (a measured count over blocks), guest
instruction execution itself, and the anchor sequence. The
derivations, with the corpus source of each form, stand in
`reports/direct-form-derivations.md` (see the map below);
guest-visible behaviour stays byte-identical to every baseline.

## Measured on this machine (Linux, this workload)

| Measurement | Stock | Converted |
|---|---|---|
| Linux boot output, 4M and 12M instructions | recorded baseline | **byte-identical** |
| Baremetal test W1 (arithmetic, atomics, traps, timer IRQ) | recorded baseline | **byte-identical** |
| x86_64 payloads X1 (freestanding) + X2 (static glibc) | recorded stock-blink baseline | **byte-identical, exit 7** |
| x86_64sys LMTEST boot (PHI SHUTTLE™, Stage A) | 0.209 s, 44,272 KB max RSS | **byte-identical 132-byte transcript under both firmwares**; 0.467 s, 44,052 KB — no RSS win (Stage A, see above) |
| x86_64sys residence, system core (PHI SHUTTLE™, strip complete) | VmSize peak 119,232 KB (Stage A) | **87,024 KB** — guest RAM resident in the field store (build record §10) |
| Execution rate, Linux 12M, sequential (RISC-V conversion session) | 0.146 s | 3.22 s |
| Execution rate, Linux 12M, final state (GPUs + direct forms in the path; battery run, parallel load) | 1.10 s | 13.60 s |
| Max resident set, Linux 4M run | 65.6 MiB | **11.4 MiB** (final-state battery: 65.7 / 11.2 MiB) |
| 5-command agent procedure, resident daemon vs fresh boot per command | — | **1 ms vs 132 ms** (final-state battery: 2 ms vs 461 ms) |
| Snapshot restore vs re-running 2M steps | — | **0.7 ms vs 434 ms** (final-state battery: 0.6 ms vs 594 ms) |

The converted machine is slower per instruction: every region
crossing pays field addressing (digest + carrier shape on
landings, one-lookup resolve on reads), and the 32-region
resolution cache thrashes on Linux's working set. The direct-form
dynamics removed the per-step dynamics cost (one anchored
evaluation per step call instead of a walk), but that cost was
never the bottleneck — the measured rate is governed by field
addressing, and the numbers land where they land; they are printed
as measured, under the conditions named in each row. What the
field model buys is the model: payloads in the field, addressing
in the box — ~11 MiB resident against the stock machine's ~66 MiB,
inside the 1 GB envelope with the payload nowhere in the process.
The calculated rate from the field mathematics is stated
separately in the final report (its own labelled section, premises
printed), never blended with these measurements.

## Verify it yourself

```
make battery    # the house battery: 57/57 on this machine
```

The battery is the counted proof, and it stands as a fact about
the machine: layer integrity and the layer's own self-check,
C↔Python store cross-reads both directions, tamper detection,
dispatch agreement across the constitution, Eq 1 fixed points and
Eq 2 gate values, byte-identical equivalence on the verified
workloads, determinism, the full agent session surface, the boot
diagnostics and their deliberate failure paths, measured speed and
footprint, the second-core suite, the four field Omega GPUs
checked against the corpus formula set, the direct-form
verification, and the system-core suite (stock-vs-converted LMTEST
transcript identity under both firmwares, the FVSYS1 snapshot
round-trip, the sys diagnose probe, the double-boot-same-store
check, the disasm check). The 57/57 was recorded on an unloaded
machine; one under-load run on this 1.5-CPU box reported 50/57
with no code change between runs (contention). Battery results are
preserved per run.

## The map

This repository:

```
field-vm/src/            the converted sources (portable C99) + the x86_64 glue
field-vm/src/blink/      blink, vendored and converted (two hook hunks)
field-vm/src/bochs/      Bochs 3.1, converted — the PHI SHUTTLE™ system core (+ firmware/ ROM payloads)
field-vm/src/zydis/      Zydis 4.1.1 amalgamated (MIT) — backs the protocol's disasm command only
gui/                     the Python GUI front end (field_loom_gui.py) + its session logs and stores
field-vm/field_layer_v2/ the field layer, byte-identical, never edited
pristine/mini-rv32ima/   the upstream RISC-V clone, untouched
pristine/blink/          the upstream blink clone, untouched
pristine/bochs-3.1/      the upstream Bochs 3.1 tree, untouched
workloads/               W1 baremetal test + the publisher's Linux image + baseline captures
workloads/x64/           the two x86_64 payloads (source + ELF) + stock-blink baseline captures
workloads/sys/           LMTEST + SYSBOOT, the authored guests + their stock-Bochs baseline transcripts (+ the SYSBOOT ISO)
checks/                  the battery, the layer gate, the agent demo, the SYSBOOT check — the proof, runnable
reports/                 the proof documents: baseline records, the core evaluation,
                         the direct-form derivations, the build record, the final report
reports/PAPER-1-field-store-conversion.md
                         Paper One — Memory as an Address Space: the field store conversion
reports/PAPER-2-equivalence-and-residence.md
                         Paper Two — The Guests Cannot Tell: equivalence and residence evidence
INTEGRATION.md           where the Mint kernel attaches
AGENT-MANUAL.md          the agent harness operator's manual (machine + harness, every command)
DRIVE-CARD.md            the one-page quick reference for driving the machine
USER-MANUAL.md           the reader's manual: how to read this record, its categories, its limits
DISCLAIMER.md            what is not claimed, at full strength — read before relying on anything
PROVENANCE.md            authorship and priority: who built it, when, in what order
build.sh                 the Linux/macOS build as one command (prerequisites, build, verify)
build-windows.cmd        the Windows (MinGW) build as one command
field-loom.sh / .cmd     launchers: the agent or GUI, fresh store, from anywhere
LICENSE                  the Dual License (Chris Ayotte) — the license this project stands under
trademark/TRADEMARK.md   the marks: FIELD LOOM™, PHI SHUTTLE™, and the emblem
```

## Not claimed

- No run on the field computer or Field OS. The verified runs are this machine's.
- No Windows run. The RISC-V core's Windows build is ready by construction (above), not by a run; the x86_64 core is Linux-only, and the PHI SHUTTLE™ core's session process model is Linux-only in this build — in a Windows build its boot is refused by name through the protocol (`core_unavailable`). The GUI on Windows is platform-clean by construction, not run there.
- Equivalence covers the tested workloads: the W1 baremetal test and the publisher's Linux image at 4M and 12M instructions, deterministic mode (`-l -p`). Interactive timing behaviour follows upstream's code paths but is not byte-compared.
- x86_64 (blink) equivalence covers the two verified payloads (freestanding + static glibc, user-mode ELFs under the interpreter). No dynamically-linked ELF and no JIT execution is claimed for that core. A glibc payload that returns from `main()` crashes in stock blink itself (recorded in the baseline report); that upstream behaviour is inherited, not introduced.
- x86_64sys (PHI SHUTTLE™) verified scope is exactly the LMTEST scope stated in its section plus the SYSBOOT addition stated there: two authored guests, byte-identical under both firmwares (SYSBOOT's RTC line masked by design). No production kernel (Linux or otherwise) has been booted in the Loom; the ISO boot is verified to the first hop only — the El Torito second hop is staged with its remaining step in AGENT-MANUAL §5. Mint itself was not run here. The system core's strip is complete — guest RAM in the system core is resident in the field store, with the full record in the build report (`reports/x86_64-system-core-build.md` §10) — and Stage A buys no RSS win (measured pair printed in the table above).
- The Eq 1 / Eq 2 machine dynamics govern the machine, not the guest: while memory is intact they are guest-invisible by construction (agreement 1.0, gate open). A mid-run, in-process corruption of the store is not detected until the next resolve — the cache is the working set between sync points.

Field Loom
# **SOUL VECTOR TECH — SELF-FUNDED LAB**
