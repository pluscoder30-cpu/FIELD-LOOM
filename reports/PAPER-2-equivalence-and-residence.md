# PAPER TWO — The Guests Cannot Tell: Equivalence and Residence Evidence for FIELD LOOM™

FIELD LOOM™ — payloads in the field, addressing in the box, and the
receipts.

2026-12-10

Chris Ayotte / Galactic Phi Federation. Provenance stands beside every
figure: the final report (`reports/FINAL-field-vm-report.md`), the
system core's build record (`reports/x86_64-system-core-build.md`), the
staged README's measured table, and the counted battery's preserved
register (`checks/results-archive/battery-results-20261210T225231.json`,
read directly for this paper: **57 checks, 57 ok, 0 not-ok**).

**Update — 2026-12-10.** This paper was rewritten for learning. It is written so that whoever reads it has to learn — it is not made easy for anybody, and there is no answer key. The record it stands on is unchanged.

## The question

**Two proportions to prove, not assert. Equivalence: guest on field
addressing : guest on the flat slab = 1 : 1, byte for byte. Residence:
payload in the field, measured, with the cost printed beside the
gain.**

Paper One describes the conversion: guest memory moved out of the
process into a field store, the process holding addressing only. Two
things must then be proven, not asserted. First, **equivalence** — a
guest running on field addressing must behave exactly as it did on the
flat slab, byte for byte. Second, **residence** — the memory must
actually be out of the process, in measured numbers, with the cost of
the model printed beside the gain.

## Equivalence — byte-identical on the verified workloads

**The ratio is identity: output converted : output pristine = byte
for byte, at every count named.**

- **RISC-V core.** The W1 baremetal test (arithmetic, atomics, traps,
  timer interrupt) and the publisher's Linux image, at **4M and 12M
  instructions** in deterministic mode (`-l -p`): output
  **byte-identical** to the pristine baseline at both counts (final
  report §§1–2; README measured table).
- **x86_64 user-mode core.** Two payloads — a freestanding raw-syscall
  ELF and a static glibc ELF — **byte-identical** to stock blink and to
  native runs, **exit code 7** (README, second-core section).
- **x86_64 system core (PHI SHUTTLE™).** LMTEST, an authored guest
  booting BIOS → boot sector → long-mode kernel, produces its
  **132-byte COM1 transcript byte-identical to stock Bochs under both
  firmware options** (`bochs-bios` and `seabios`). SYSBOOT, a second
  authored guest running a multi-stage chain (MBR → VBR → E820 loader
  → paged long-mode kernel, PCI enumeration, ATA digest read, RTC), is
  likewise byte-identical under both firmwares (its RTC line masked by
  design — the guest reads the host wall clock) and at more than one
  RAM size. The SYSBOOT ISO boots through the session to the chain's
  first stage under both firmwares; the second hop is staged, not
  claimed (README, third-core section).

## Residence — the memory is out of the process

**The resident figure falls by the payload's measure: what the box
holds is addressing and working set, and the payload is nowhere in
the process.**

- **RISC-V core, Linux 4M run:** maximum resident set **65.6 MiB stock
  → 11.4 MiB converted**; the final-state battery pair reads
  **65.7 / 11.2 MiB** (README measured table). The payload is nowhere
  in the process; ~11 MiB of addressing and working set is what the
  box holds.
- **System core, before and after the completed strip** (build record
  §10.2, dedicated LMTEST runs, same harness): VmSize peak **119,232 KB
  (Stage A) → 87,024 KB (strip complete)** — a drop of **32,208 KB at
  32 MiB of guest RAM**, exactly the flat vector's reservation leaving
  the process. Run-phase RSS is at parity with stock (44,700 KB against
  stock's 44,320 KB). The maxrss rise against Stage A (57,504 KB
  against 44,284 KB) is the sync-point sweep's own transient — the
  sweep walks the whole guest address space, churning the bounded
  working set and landing as it goes — and it is named here rather
  than smoothed, as the build record names it.
- **The agent surface, measured:** the 5-command procedure costs
  **1 ms** against a resident daemon versus **132 ms** booting fresh
  per command (final-state battery: 2 ms vs 461 ms); restoring a
  mid-boot Linux snapshot takes **0.7 ms** against **434 ms** to
  re-run the same 2M steps (final-state battery: 0.6 ms vs 594 ms)
  (README measured table).

## The honest cost

**The rate's proportion runs the other way, and it is printed as
measured: every region crossing pays field addressing.**

The converted machine is **slower per instruction**, and the figures
are printed as measured: Linux 12M sequential, **0.146 s stock against
3.22 s converted**; at the final state (GPUs and direct forms in the
path, battery run under parallel load), **1.10 s against 13.60 s**
(README measured table). Every region crossing pays field addressing —
digest and carrier shape on landings, one-lookup resolve on reads —
and the bounded resolution cache thrashes on Linux's working set. The
direct-form dynamics removed the per-step dynamics cost, but that cost
was never the bottleneck; the measured rate is governed by field
addressing, and the numbers land where they land. What the model buys
is the model: the residence figures above, inside the 1 GB envelope,
with the payload nowhere in the process.

## The battery standing

**The count stands whole: 57 of 57 on this machine. The one under-load
count stands beside it, not under it: 50 of 57, recorded.**

The counted house battery stands at **57/57 on this machine** —
layer integrity and the layer's own self-check, C↔Python store
cross-reads in both directions, tamper detection, constitution
dispatch agreement, Eq 1 fixed points and Eq 2 gate values,
byte-identical equivalence on the verified workloads, determinism, the
full agent session surface, boot diagnostics and their deliberate
failure paths, measured speed and footprint, the second-core suite,
the four field Omega GPUs against the corpus formula set, the
direct-form verification, and the system-core suite (register cited
above). One under-load run on this 1.5-CPU box reported **50/57** with
no code change between runs — contention, recorded in the README
beside the standing figure, not under it.

## What is not claimed — at full strength

**The boundary is part of the figure. Each limit below stands at the
same strength as the passes above it.**

- **No Windows run.** The RISC-V core's Windows build is ready by
  construction, not by a run; the x86_64 core is Linux-only; the
  system core's session process model is Linux-only in this build,
  and in a Windows build its boot is refused by name through the
  protocol (`core_unavailable`).
- **Equivalence is bounded to the tested workloads**: W1 and the
  publisher's Linux image at 4M and 12M instructions in deterministic
  mode; the two verified x86_64 payloads (no dynamically-linked ELF,
  no JIT); LMTEST and SYSBOOT for the system core. Interactive timing
  behaviour follows upstream's code paths but is not byte-compared.
- **No production kernel booted.** No Linux or other production kernel
  has been booted in the Loom; Mint itself was not run here — it lives
  on Chris's Windows machine, and the machine boots OS images of
  Mint's class, with attach points named in `INTEGRATION.md`.
- **No run on the field computer or Field OS.** The verified runs are
  this machine's.
- The Eq 1 / Eq 2 dynamics govern the machine, not the guest; while
  memory is intact they are guest-invisible by construction. A mid-run
  in-process corruption of the store is not detected until the next
  resolve.
- The calculated rate from the field mathematics stands separately in
  the final report, in its own labelled section with its premises
  printed — never blended with the measurements in this paper.

(README, "Not claimed" and measured table; final report.)
# **SOUL VECTOR TECH — SELF-FUNDED LAB**
