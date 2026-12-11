# Disclaimer — FIELD LOOM™

**Read this before you rely on anything in this project.**

This project is a **research record and a converted emulator**:
three emulator cores rebuilt on Chris Ayotte's field physics, with
their verified output byte-identical to their stock machines' on
the workloads named below. That is what it is. What follows is
what it is not.

## What is not claimed

- **No run on the field computer or Field OS.** The verified runs
  are this machine's — an ordinary machine, on Linux. Nothing in
  this record is a run on the author's field hardware.
- **No Windows run.** The RISC-V core's Windows build is ready by
  construction, not by a run; the x86_64 core is Linux-only, and
  the PHI SHUTTLE™ core's session process model is Linux-only in
  this build — in a Windows build its boot is refused by name
  through the protocol (`core_unavailable`). The GUI on Windows is
  platform-clean by construction, not run there.
- **Equivalence is bounded to the tested workloads.** The W1
  baremetal test and the publisher's Linux image at 4M and 12M
  instructions, deterministic mode (`-l -p`); the two x86_64
  payloads (freestanding + static glibc, user-mode ELFs under the
  interpreter — no dynamically-linked ELF and no JIT execution is
  claimed for that core); LMTEST and SYSBOOT under both firmware
  options (SYSBOOT's RTC line masked by design); the ISO boot
  verified to the first hop only. Interactive timing behaviour
  follows upstream's code paths but is not byte-compared.
- **No production kernel has been booted in the Loom** — not Linux
  and not any other. Mint itself was not run here.
- **The system core's strip is complete: guest RAM in the
  system core is resident in the field store.** The converted
  Bochs core holds no flat host array for guest RAM: the memory
  stub's blocks are individually resolved buffers over the field
  store, bounded by a working-set cap, filled from the store when
  a block is first touched and landed back page by page — under
  `sys/page/<page-hex>` — when a block is evicted and at the sync
  point, where a sweep through the core's own accessor lands or
  confirms every non-rest page. The Bochs process holds
  addressing (a per-page directory of field addresses) for
  everything outside the bounded working set; the store holds
  the bytes. This is the same residence the RISC-V core has:
  payloads in the store, the process holding addressing only.
  The full record stands in
  `reports/x86_64-system-core-build.md` §10.
- **The Eq 1 / Eq 2 dynamics govern the machine, not the guest.**
  While memory is intact they are guest-invisible by construction
  (agreement 1.0, gate open). A mid-run, in-process corruption of
  the store is not detected until the next resolve — the cache is
  the working set between sync points.

## Not a safety system

**This is a research record and a converted emulator, verified
exactly to the scope stated above and no further. It is not a
safety system for any real machine, facility, or person, and it
must not be relied on as one.** No operator of any real system
may cite this project in a safety case, a licensing submission,
or an operational decision.

## The documented record

What may be relied on is the record itself: the house battery
(**57 checks**, `checks/run_battery.py`, results in
`checks/battery-results.json`), the package verification
(`checks/verify_package.py`, 5/5), the SYSBOOT check (7/7), the
Monte Carlo register (347/347 on the recorded seed after its
fix), and the recorded baselines for all three cores
(`reports/baseline-behaviour.txt`,
`reports/x86_64-baseline-behaviour.txt`, `workloads/`). The full
build and review record stands in `reports/`, including the
final report (`reports/FINAL-field-vm-report.md`) and the review
relay that examined it. Where a number appears in this project,
its register stands in the tree beside it.

## Standing

The work is Chris Ayotte's, of the Galactic Phi Federation, under
the project's Dual License (`LICENSE`). The names and emblem are
trademarks asserted by use (`trademark/TRADEMARK.md`); nothing
here or there is a registration, a certification, or an approval
by any body. If any statement in this project conflicts with this
disclaimer, the disclaimer governs what may be relied on.
