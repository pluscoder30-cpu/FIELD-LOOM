# x86_64 core evaluation — the second core for the field VM

Chris's word (2026-12-08 15:37 MST): the VM must boot x86_64. A
RISC-V core cannot execute x86_64 code, so x86_64 support is a
SECOND core inside the same field VM — same field store, same
constitution dispatch, same agent protocol, same diagnose — not a
replacement for the RISC-V core. Size rule, Chris's standing one:
"not too much but not too shitty."

## Candidates

| Candidate | Class | Verdict |
|---|---|---|
| **blink (jart/blink)** | user-mode x86_64 Linux emulator, interpreter + optional JIT, ~73k lines of C in 152 files (3.0 MB of source) | **PICKED** — builds clean here, boots real statically-linked x86_64 Linux ELFs to a verifiable state, and is built to be embedded (below) |
| QEMU (TCG, user or system) | full machine emulator | too much: millions of lines, its own build system and memory architecture; the conversion discipline could not be carried through it in this project |
| Unicorn Engine | QEMU-derived CPU library | too much, and it emulates a CPU only — a Linux ELF needs a syscall layer that does not exist in it; the "boot" would be ours to invent, not a core's to convert |
| Bochs | full PC emulator | too much, and it boots firmware/PC images, not Linux user programs |
| Hobby single-file x86_64 emulators | partial instruction sets | too little: none found that runs a statically-linked glibc ELF (SSE, string ops, TLS, the full syscall surface the payloads exercise) |

## Why blink fits the conversion

1. **It is a library wearing two mains.** Upstream's own build
   produces `blink.a` — every object except the two `main()` files
   (`blink.c`, `blinkenlights.c`). The debugger TUI drives the core
   through the same surface the conversion uses: `NewSystem`,
   `NewMachine`, `LoadProgram`, `ExecuteInstruction` (one
   instruction per call), `HaltMachine` longjmp halts on
   `m->onhalt`. The field VM links the archive's objects and drives
   them exactly that way.
2. **It has a supported non-linear memory mode.** With
   `FLAG_nolinear` set (upstream's `-m`, "memory safety"), every
   guest access funnels through blink's software page tables
   (`FindPageTableEntry` / `LookupAddress`) instead of raw host
   pointers — a memory bus with a seam, the same architectural
   shape mini-rv32ima's bus gave the RISC-V conversion. Anonymous
   guest pages are allocated through one function,
   `AllocateAnonymousPage`, and registered through one registry,
   `TrackHostPage` / `FindHostPage`. That is the seam the field
   backing plugs into.
3. **Guest exit can be trapped, not fatal.** With
   `m->system->trapexit` set, the guest's exit/exit_group syscalls
   set `system->exited` + `system->exitcode` and halt the machine
   (`kMachineExitTrap`) instead of exiting the host process — the
   daemon survives its guests.
4. **The JIT is a configuration, not a requirement.** The vendored
   build defines `DISABLE_JIT` in the vendored `config.h`: the
   interpreter is the core, and the interpreter is what the field
   conversion can honestly reach (the JIT dereferences guest
   memory through host pointers with no funnel).

## Verified at evaluation time (stock core, this machine)

- `./configure && make` from the pristine tree: clean, ~48 s.
- Payload X1 (freestanding static ELF, raw syscalls): runs to
  exit code 7, stdout byte-identical to its native run, twice,
  deterministic.
- Payload X2 (statically-linked glibc ELF: stdio, malloc, printf;
  terminates via `_exit`): exit code 7, stdout byte-identical to
  native, twice, deterministic.
- Recorded stock limitation: a glibc payload that returns from
  `main()` crashes inside stock blink's handling of glibc's
  `exit()` handler chain (both modes, deterministic). Upstream's
  property, recorded in `x86_64-baseline-behaviour.txt`; the
  converted core is judged on the same payloads.

## The conversion seam (what the field conversion touches)

- Vendored sources: `field-vm/src/blink/` — upstream `blink/`
  minus the two mains and `oneoff.c`'s duplicate entry (kept in
  the archive upstream; not linked), plus the vendored `config.h`
  (upstream's configure output for this platform + `DISABLE_JIT`).
  The pristine tree stays untouched at `pristine/blink/`.
- Enumerated upstream edits (the conversion diff, every hunk
  listed in the final report): the `AllocateAnonymousPage` page
  source hook (frames from the session's field arena when the
  glue is installed), the syscall-entry dispatch record hook, and
  nothing else. Decode/execute is upstream's, line for line.
- The x64 session (`x64_session.c`) owns: the ELF landed in the
  field store, the sparse field directory of guest pages, the
  arena of resolved page frames, the Eq 1 / Eq 2 machine dynamics
  (shared with the RISC-V session — same mathematics, direct
  forms), and the constitution dispatch record for guest syscalls.

## Scope, stated before the build (and restated in the report)

"Boots x86_64" for this core means: **statically-linked x86_64
Linux ELF user programs, loaded and executed by blink's
interpreter inside the field VM, in step budgets, with the guest's
memory held on field addressing.** It is a user-mode core: it does
not boot an x86_64 operating system, firmware, or a kernel image,
and dynamically-linked ELFs (which need a guest dynamic loader
and a guest filesystem full of libraries) are outside the
verified set. The core builds and runs on Linux (blink's vendored
sources are POSIX); the RISC-V core remains the portable,
Windows-ready-by-construction core.
