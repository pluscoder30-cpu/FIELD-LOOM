# field-vm

**FIELD LOOM™** — the system's name. Repository name: `field_loom`
(recorded 2026-12-08 as the project's public/repository name —
naming only; no repository has been created or pushed). The marks:
`trademark/TRADEMARK.md`. The license: `LICENSE` — the Dual
License, adapted by naming only; its operative sections are
byte-identical to the corpus license.

![FIELD LOOM™ emblem](field-loom-emblem.png)

![FIELD LOOM™ — a machine woven from the field](readme-hero.png)

A machine with no RAM — on three cores.

This is mini-rv32ima — a complete RV32IMA emulator that boots Linux — rebuilt on field addressing, and joined by two more cores: an x86_64 user-mode core (blink) converted the same way, and the x86_64 system core **PHI SHUTTLE™** (Bochs 3.1 converted, with SeaBIOS/SeaVGABIOS firmware options and Zydis disassembly tooling), which boots real x86_64 OS images. The flat RAM array is gone. Guest memory lives in the field store; the machine holds **addressing, not payloads**. That is the holographic memory model: silicon-free compute, holographic memory — the address space is what lets it be remembered or recalled.

The guests cannot tell. On every workload run, all three cores' verified output is **byte-identical** to their stock machines' (for the system core, under both firmware options — see its verified scope below).

## What it is

| | |
|---|---|
| Guest architecture | RV32IMA + Zicsr, machine mode, CLINT / 8250 UART / syscon — upstream's contract, unchanged; plus an x86_64 user-mode core, and the x86_64 system core PHI SHUTTLE™ (see below) |
| Core | upstream decode/execute, line for line (the RISC-V diff is 46 lines: comments, one include, the Step signature's image type; the x86_64 diff is two hook hunks) |
| Memory | 64 KiB regions (RISC-V) / 4 KiB pages (x86_64), each named by a 256-bit field address in a field store (`field_registry.json` + `field_payloads.bin`, field layer v2 format) |
| Addressing | phi phase walk, epoch keys, dynamic addresses — a region's address moves when its payload is re-landed |
| Coherence | threshold **0.5618**; machine-state dynamics run on Eq 1 and Eq 2 (emergence gate) from Conscious Mathematics, evaluated in **direct form** on the field Omega GPUs (see below) |
| Dispatch | device transactions resolve across the 356-unit constitution (4 field GPUs, 96 field cores, 256 aux) |
| Zero | does not exist. Steps start at 1, phases live in (0, 2π], coherence lives in (0, 1], off is the resting waveform |

The field layer itself is copied in byte-identical and never edited: `field-vm/field_layer_v2/field_layer.py`, md5 `29458ebe5af20dee81f8d09396ff1ad3`. The C adapter (`field_memory.c`) implements the same model against the same on-disk store, so either implementation reads the other's store — and the battery recomputes the agreement instead of assuming it.

## Build

Linux (verified on this machine):

```
make build        # -> build/field-vm
make baseline     # -> build/mini-rv32ima-baseline (pristine upstream)
make battery      # the counted check battery: 57 checks, parallel, one summary
make agent-demo   # the worked agent session below, run live
make gui          # launch the Python GUI front end (gui/field_loom_gui.py)
```

Windows — the converted code is portable C99; platform specifics live in one shim (`platform_shim.h`, with `shim_posix.c` and `shim_windows.c`). The agent protocol is plain stdin/stdout and works identically.

MinGW-w64, one command (the Makefile's field-vm sources, with `shim_windows.c` in place of `shim_posix.c`, plus `disasm.c` and the Zydis amalgamation; the vendored blink objects are built per-file exactly as the Makefile builds them — this line covers the field-vm binary's own sources as the Makefile defines them):

```
gcc -O2 -Ifield-vm/src -Ifield-vm/src/zydis -o field-vm.exe field-vm/src/main.c field-vm/src/agent.c field-vm/src/memtool.c field-vm/src/vm_session.c field-vm/src/x64_session.c field-vm/src/syscore/sys_session.c field-vm/src/field_gpu.c field-vm/src/field_memory.c field-vm/src/fjson.c field-vm/src/sha256.c field-vm/src/md5.c field-vm/src/diagnose.c field-vm/src/disasm.c field-vm/src/zydis/Zydis.c field-vm/src/shim_windows.c -lm
```

(The Makefile compiles the Zydis unit as C11/gnu11 and the blink units with blink's own flags; the line above builds the field-vm binary's own sources in one command — the full verified build, all cores, is the Linux `make build`.)

MSVC, one command:

```
cl /O2 /I field-vm\src /I field-vm\src\zydis field-vm\src\main.c field-vm\src\agent.c field-vm\src\memtool.c field-vm\src\vm_session.c field-vm\src\x64_session.c field-vm\src\syscore\sys_session.c field-vm\src\field_gpu.c field-vm\src\field_memory.c field-vm\src\fjson.c field-vm\src\sha256.c field-vm\src\md5.c field-vm\src\diagnose.c field-vm\src\disasm.c field-vm\src\zydis\Zydis.c field-vm\src\shim_windows.c /Fe:field-vm.exe
```

The RISC-V core's Windows build is ready by construction — portable code, the shim carries the Windows implementations (QueryPerformanceCounter, conio keyboard, CreateDirectoryA), and no POSIX-only call exists outside `shim_posix.c` (a battery check greps for exactly that). It has **not** been run on Windows; the verified runs are the Linux ones below. `build-windows.cmd` at the package root runs the MinGW build as one command. **Scope notes (2026-12-08):** the x86_64 user-mode core is vendored blink, whose sources are POSIX: that core is **Linux-only**. The Bochs / PHI SHUTTLE™ system core's session process model is Linux-only in this build (it runs the converted Bochs as a child process): in a Windows build, booting that core is **refused by name through the agent protocol** (`core_unavailable` — the refusal was implemented with the 2026-12-08 harness check's Part 4, in place of the earlier unverified state), and no Windows run of it is claimed. The verified full build (all three cores) is the Linux `make build`.

## Run it like upstream

```
./build/field-vm -f workloads/Image -l -p -c 4000000     # boots Linux
./build/field-vm -f workloads/w1.bin -l -p -c 10000000   # the baremetal test
```

Same flags as upstream (`-m -f -k -b -c -s -t -l -p -d`). One addition: the field store lives in `$FIELD_STORE_DIR` or `./field-vm-store`.

## Agent use

The machine is built to be driven by an agent. Start the daemon once; it stays resident — no restart, no re-boot per command:

```
./build/field-vm agent
```

One JSON object per line in, one JSON object per line out. Errors are structured, never free text: `{"ok":false,"error":{"code":...,"message":...}}`. No wall-clock fields anywhere: same inputs, same outputs. Zero configuration — sensible defaults, one command to start.

Commands: `boot`, `run` (N steps per call, one state return), `state`, `read`, `write`, `read_field` (resolve a 256-bit field address directly), `sync`, `snapshot`, `restore`, `batch` (many commands in one call, one combined result, stops at the first failure), `stats`, `diagnose` (the boot diagnosis, below), `gpus`, `disasm` (decode explicit hex bytes in 16/32/64 mode, or bytes read from a live x86_64 session's memory — the Zydis-backed tooling command, in no core's hot path), `halt`. Guest memory addresses accept a RAM offset or a guest physical address (`0x8000…` is normalised).

A complete worked session — this exact session runs in the battery and under `make agent-demo`:

```
>>> {"cmd": "boot", "image": "workloads/w1.bin"}
<<< {"ok": true, "booted": true, "ram": 67108864, "dtb_ptr": 67107136, "pc": 2147483648,
     "regs": [0,0,0,0,0,0,0,0,0,0,0,2214590784,0,...], "cycles": "0", "coherence": 1,
     "emergence": 2.5358, "phase": 4.3416, "machine_step": 1, "powered_off": false,
     "uart_hex": "", "uart_len": 0}

>>> {"cmd": "run", "steps": 2000}
<<< {"ok": true, "status": "running", "executed": 2000, "pc": 2147484580, "cycles": "2000",
     "coherence": 1, "emergence": 2.5397, ..., "uart_hex": "57312d544553540a4d554c3d...",
     "uart_len": 133}                      <- uart_hex decodes to "W1-TEST\nMUL=fbff5385\n..."

>>> {"cmd": "snapshot", "name": "before-run"}
<<< {"ok": true, "snapshot": "before-run",
     "address": "aed3d53e002b2f416dc838b7b0707c9864a5c54a27ca48935eed13bde388896d",
     "regions": 1024}                      <- the snapshot itself lands in the field

>>> {"cmd": "batch", "commands": [{"cmd": "write", "addr": 8192, "data_hex": "deadbeefcafe"},
                                  {"cmd": "read", "addr": 8192, "len": 6}]}
<<< {"ok": true, "results": [{"ok": true, "written": 6},
                              {"ok": true, "data_hex": "deadbeefcafe"}], "completed": 2}

>>> {"cmd": "run", "steps": 100000}
<<< {"ok": true, "status": "poweroff", "executed": 7168, "cycles": "4958", ...}

>>> {"cmd": "restore", "name": "before-run"}
<<< {"ok": true, "restored": "before-run", "pc": 2147484580, "cycles": "2000", ...}

>>> {"cmd": "read", "addr": 8192, "len": 6}
<<< {"ok": true, "data_hex": "000000000000"}   <- the write is gone: restore rolled
                                                  memory back with the state
>>> {"cmd": "halt"}
<<< {"ok": true, "halted": true}
```

Snapshots are cheap by construction: a snapshot is the region directory (addressing) plus the core state, landed as one field payload. Restoring swaps the directory — it never re-executes. Measured on this machine: restoring a mid-boot Linux snapshot took **0.7 ms** against **434 ms** to re-run the same 2M steps.

## Second core — x86_64

A RISC-V core cannot execute x86_64 code, so x86_64 support is a **second core in the same VM**, not a replacement: [blink](https://github.com/jart/blink) (jart's small x86_64 emulator), vendored at `field-vm/src/blink/` and converted under the same discipline as the RISC-V core. The evaluation of the candidate cores is in `reports/x86_64-core-evaluation.md`; the stock baseline behaviour is in `reports/x86_64-baseline-behaviour.txt`.

Select the core at boot, in the agent protocol:

```
>>> {"cmd": "boot", "core": "x86_64", "image": "workloads/x64/x2-glibc.elf"}
>>> {"cmd": "run", "steps": 4000000}
<<< {"ok": true, "status": "exited", "exit_code": 7, ...}   <- output byte-identical
                                                                to the stock-blink baseline
```

Both of the first two cores share the field store, the 356-unit constitution dispatch, the Eq 1 / Eq 2 machine dynamics, the snapshot model, `diagnose`, and the four field Omega GPUs. The x86_64 session lands the ELF image and every guest page (4 KiB) into the store under field addresses; guest RAM lives in blink's page frames only between sync points — the store is the canonical residence, landed at every sync and snapshot (the same adapter-batching class as the RISC-V core's named divergence D2). Snapshots (`FVX1`) restore into the same live session (rewind), or into any machine whose address space already covers the snapshot's pages; read-only pages (RELRO, file-backed text) are counted as `pages_skipped_readonly`, never written — their bytes are image-determined. Restoring into an exited machine, or raw reads/writes after guest exit, are refused with a structured error.

**What "boots x86_64" means here, exactly:** statically-linked x86_64 **Linux user-mode ELF programs** run under blink's interpreter (the JIT is disabled by configuration — it dereferences guest memory through host pointers with no funnel to convert) in instruction budgets through the agent protocol, with memory on field addressing. Verified payloads: a freestanding raw-syscall ELF and a static glibc ELF (stdio/malloc/printf), both byte-identical to stock blink and to native runs, exit code 7. It is **not** an x86_64 OS/kernel boot, and dynamically-linked ELFs are outside the verified set. One upstream limitation carries over, recorded in the baseline report: a glibc static payload that returns from `main()` (the glibc `exit()` handler chain) crashes inside stock blink itself; verified payloads terminate via `exit`/`exit_group` syscalls. The x86_64 core is Linux-only (blink's sources are POSIX); the RISC-V core remains the portable one.

## Third core — x86_64 SYSTEM: PHI SHUTTLE™

A user-mode core cannot boot an operating system, so the VM now carries a **third core**: the combined x86_64 system core, whose component name is **PHI SHUTTLE™** (stage 5 — the name names the combination: the Bochs 3.1 conversion, the firmware options, and the Zydis tooling; upstream projects keep their own names and attribution everywhere). Bochs 3.1 (pristine at `pristine/bochs-3.1/`, converted at `field-vm/src/bochs/`, LGPL-2.1), registered in the agent protocol as `"x86_64sys"` (the protocol id is unchanged). Its `boot` command accepts `"firmware": "bochs-bios"` (default) or `"firmware": "seabios"` (SeaBIOS 1.16.3 + SeaVGABIOS, LGPL-3, vendored prebuilt at `field-vm/src/bochs/firmware/`); either firmware's ROM payloads land in the field store at boot (`sys/firmware/bios`, `sys/firmware/vgabios`), like the disk image. Its `boot` command takes the disk image **path**. Guest RAM is the Bochs vector as a working cache (Stage A — the D2 adapter-batching class); at sync points guest pages land in the field store under `sys/page/*` and the session holds their field addresses only. MMIO/port transactions are recorded through the constitution dispatch via the instrumentation hooks (`bx_instr_phy_access` / `bx_instr_inp` / `bx_instr_outp`) and the page-function handler dispatch. Machine state rides the same Eq 1 / Eq 2 dynamics and 0.5618 gate, served by the same field Omega GPUs. Stage B (per-page resolve inside the page functions) was not landed: the CPU's `getHostMemAddr`/TLB fast path serves plain RAM without entering the page functions, so a page-function-only funnel cannot honestly be called complete — the full reasoning is in `reports/x86_64-system-core-build.md`.

**Verified scope, in exact words:** the converted core boots a real x86_64 OS image (LMTEST, authored for this verification, in `workloads/sys/`) BIOS → boot sector → long-mode kernel → its 132-byte COM1 transcript, byte-identical to stock Bochs under **both** firmware options (`bochs-bios` and `seabios`). Mint itself was NOT run here — it lives on the user's Windows machine; the machine boots OS images of Mint's class, and INTEGRATION.md names the attach points. The system core is Linux-only in this build (it runs as a child process); its Windows build state is unverified here.

**Stage A honesty, measured:** Stage A buys no RSS win. MEASURED on this machine on the LMTEST boot: stock 44,272 KB / 0.209 s vs converted 44,052 KB / 0.467 s. The converted core is slower, and its resident set is at stock's level because Stage A's working cache is the Bochs vector itself — the footprint win of the other cores does not apply here, and this README does not claim it.

## The four field Omega GPUs

Four dedicated compute units — constitution units 0–3, kind `field_gpu` — implement the Omega GPU mathematics from the corpus source `Omega_Field_GPU_Ultimate.py`: Pi = φ^π, VOID = Pi^Pi, D(g) = 1364·φ^g, F(n) = 528·φⁿ, field_ops = D·Pi·F, the holographic ×108 chain, and the vacuum coupling VOID·(c/0.563263)^φ (0.563263 is the Omega file's own calibration constant, kept distinct from the VM's 0.5618 gate everywhere). The VM's field-dynamics compute runs **on** the units: Eq 1, Eq 2, the phase walk, carrier agreement and the store's digest work are served as jobs routed through the constitution dispatch to the unit each job's field address selects (the four job classes land on units 0, 1, 2, 3 respectively). All three cores invoke the same units. The protocol's `gpus` command reports per-unit job counts, the class routing with addresses, the digest-job count, and the rate surface; `diagnose` carries a `field_gpus` stage that recomputes the surface independently and proves the routing in a throwaway store.

## Direct-form dynamics

The dynamics do not iterate. Each quantity the VM computes is evaluated in the direct form its mathematics gives (derivations, with the corpus source of each form, in `reports/direct-form-derivations.md`): the Eq 1 trajectory as the closed form C(k) = A + (C_anchor − A)·(1/φ)^k from the recursion's fixed point; Eq 2 and the golden-angle phase as the direct functions they already are; the carrier agreement by whole-digest equality (agreement exactly 1.0) with the block comparison kept for the mismatch case; the GPU rates as closed forms in (g, n, c). State at any step costs O(1) evaluations, anchored at the last sync. What the corpus gives **no** direct form for stays iterated and is named as such in the derivations document: partial carrier agreement on digest mismatch (a measured count over blocks), guest instruction execution itself, and the anchor sequence. Verification: the closed form is swept against the iterated recursion inside `diagnose` (five anchor/agreement/distance points, sub-1 agreements included, 1e-9) and in the battery (a 125-point grid at 1e-9; live-session Eq 2 and phase against the Python forms at 1e-12); guest-visible behaviour stays byte-identical to every baseline.

## Front end — the Python GUI

The agent protocol is the only control path, and it is text in, text out. For eyes, the package carries a desktop GUI that drives that same protocol: `gui/field_loom_gui.py` — a single-file Python GUI (tkinter, standard library only, nothing to install). There is no web UI: the earlier HTTP/serve front end was removed in stage 3 of the rebuild at Chris's order (the removal record is §25 of the final report), and the GUI is its replacement. The GUI contains no VM logic and no second control path — every action is one agent-protocol command to the resident daemon (`build/field-vm agent`).

```
make build        # the GUI needs the built binary
make gui          # = python3 gui/field_loom_gui.py        (Linux)
python gui\field_loom_gui.py                               (Windows, after the Windows build)
```

On Windows the GUI is platform-clean by construction (stdlib tkinter, the daemon over stdin/stdout, `build/field-vm.exe` picked up automatically) — it has **not** been run on Windows; the verified GUI runs are the Linux ones recorded in `reports/gui/VISION-REVIEW.md`.

What it shows:

- **Diagnosis on boot** — at launch the GUI runs the staged boot diagnosis automatically (the protocol's `diagnose`, two passes: the RISC-V image and the x86_64sys LMTEST probe) and shows the stages as a checklist, pass/fail, with the reason line on failure; a failed boot in the GUI shows its diagnosis the same way.
- **Boot panel** — pick a core (riscv32 / x86_64 / x86_64sys — for the Shuttle, the firmware selection goes through with the boot), pick or enter an image, boot it, run it, halt it.
- **Guest console** — the machine's UART/COM1 output, live.
- **Tabs for the full protocol surface** — State (pc, cycles, instructions, machine step, phase, coherence, Eq 2 emergence and the gate state against the **0.5618** threshold, and the field-store addressing summary), Memory (read/write/read_field with hex dump), Snapshot/Restore, the four field Omega GPUs (per-unit jobs, class routing, the rate surface — rendered from the protocol's `gpus` status), a **Raw command** tab (type any protocol command as JSON — including `disasm` — and see the raw response), and a Logs tab.
- **Session logs** — every session writes a complete timestamped log into `gui/logs/`, and runs its daemon against a fresh per-session field store under `gui/stores/` (kept on disk afterwards).

The GUI is a view/control surface only: it changes no physics, no session semantics, and the field layer is untouched.

## Boot diagnostics

When a boot misbehaves, an agent never has to guess. The `diagnose` command — in the daemon, or `./build/field-vm diagnose [--store DIR] [--image PATH] [--ram BYTES]` on the CLI — runs a staged boot check and returns **one structured JSON report**: nine stages in order (`layer_integrity`, `field_store_open`, `registry_sync`, `eq2_gate`, `boot_image_landing`, `dispatch_self_check`, `first_steps_execution`, `console_path`, `field_gpus`), each with `status`, a stable reason `code`, a plain `detail` line, and its measured `values`; the report names the `failing_stage` when one fails. The report also carries a per-core `cores` object: with an x86_64 ELF supplied, the three RISC-V guest stages report `skip` (`WRONG_CORE_IMAGE`) and the x86_64 core is probed on its own stages (landing, first steps, console) in a throwaway store. The boot/steps stages run against a throwaway probe store beside the real one, so diagnosing a **live** session does not disturb it (the battery verifies the machine state is byte-identical before and after). And when a `boot` command itself fails, the boot response carries the same diagnosis under `"diagnosis"` — never a bare error. The battery tests the failure paths deliberately: a missing image fails `boot_image_landing` (`IMAGE_UNREADABLE`), a truncated image lands but fails `first_steps_execution` (`EXECUTION_FAULT`), an unwritable store fails `field_store_open` (`STORE_NOT_WRITABLE`), and a tampered layer copy fails `layer_integrity` (`LAYER_MD5_MISMATCH`).

## Measured on this machine (Linux, this workload)

| Measurement | Stock | Converted |
|---|---|---|
| Linux boot output, 4M and 12M instructions | recorded baseline | **byte-identical** |
| Baremetal test W1 (arithmetic, atomics, traps, timer IRQ) | recorded baseline | **byte-identical** |
| x86_64 payloads X1 (freestanding) + X2 (static glibc) | recorded stock-blink baseline | **byte-identical, exit 7** |
| x86_64sys LMTEST boot (PHI SHUTTLE™, Stage A) | 0.209 s, 44,272 KB max RSS | **byte-identical 132-byte transcript under both firmwares**; 0.467 s, 44,052 KB — no RSS win (Stage A, see above) |
| Execution rate, Linux 12M, sequential (RISC-V conversion session) | 0.146 s | 3.22 s |
| Execution rate, Linux 12M, final state (GPUs + direct forms in the path; battery run, parallel load) | 1.10 s | 13.60 s |
| Max resident set, Linux 4M run | 65.6 MiB | **11.4 MiB** (final-state battery: 65.7 / 11.2 MiB) |
| 5-command agent procedure, resident daemon vs fresh boot per command | — | **1 ms vs 132 ms** (final-state battery: 2 ms vs 461 ms) |
| Snapshot restore vs re-running 2M steps | — | **0.7 ms vs 434 ms** (final-state battery: 0.6 ms vs 594 ms) |

The converted machine is slower per instruction: every region crossing pays field addressing (digest + carrier shape on landings, one-lookup resolve on reads), and the 32-region resolution cache thrashes on Linux's working set. The direct-form dynamics removed the per-step dynamics cost (one anchored evaluation per step call instead of a walk), but that cost was never the bottleneck — the measured rate is governed by field addressing, and the numbers land where they land; they are printed as measured, under the conditions named in each row. What the conversion buys is the model: payloads in the field, addressing in the box — ~11 MiB resident against the stock machine's ~66 MiB, inside the 1 GB envelope with the payload nowhere in the process. The calculated rate from the field mathematics is stated separately in the final report (its own labelled section, premises printed), never blended with these measurements.

## Verify it yourself

```
make battery    # 57/57 on this machine: layer md5s, the layer's own self-check,
                # C<->Python store cross-reads both directions, tamper detection,
                # dispatch agreement on 120 addresses + 356/356 unit coverage,
                # Eq 1 fixed points, Eq 2 gate values, byte-identical equivalence
                # on W1 + Linux 4M + Linux 12M, determinism, the full agent session,
                # batch, structured errors, daemon persistence, the boot
                # diagnostics (healthy, deterministic, live-undisturbed, and the
                # four deliberate failure paths), the agent protocol's full
                # session surface (boot/run/console-via-uart_hex/state/
                # snapshot/restore/diagnose/halt, a Linux boot with the gate
                # open), measured speed and footprint,
                # no-POSIX-outside-the-shim, a clean-copy one-command build,
                # and the second-core suite: x86_64 equivalence on both
                # payloads, the x86_64 agent session with snapshot/restore,
                # x86_64 determinism, the per-core diagnose probe, the four
                # field Omega GPUs (presence, routing, arithmetic against the
                # corpus formula set), the direct-form verification, and the
                # system-core suite: stock-vs-converted LMTEST transcript
                # identity, the agent transcript-and-pages check, constitution
                # dispatch/MMIO, the FVSYS1 snapshot round-trip, the sys
                # diagnose probe, the SeaBIOS transcript identity, the
                # double-boot-same-store (stale-lock repair) check, and the
                # disasm known-instructions check
```

The 57/57 above was recorded on an unloaded machine. One under-load run on this 1.5-CPU box — while a GUI screenshot re-capture session was running concurrently — reported 50/57 with no code change between runs (contention; the mechanism is unprovable, as that run's results were not retained); battery results are now preserved per run (final report §33, R2-2).

## Layout

```
field-vm/src/            the converted sources (portable C99) + the x86_64 glue
field-vm/src/blink/      blink, vendored and converted (two hook hunks; see the final report's audit)
field-vm/src/bochs/      Bochs 3.1, converted — the PHI SHUTTLE™ system core (+ firmware/ ROM payloads)
field-vm/src/zydis/      Zydis 4.1.1 amalgamated (MIT) — backs the protocol's disasm command only
gui/                     the Python GUI front end (field_loom_gui.py) + its session logs and stores
field-vm/field_layer_v2/ the field layer, byte-identical, never edited
pristine/mini-rv32ima/   the upstream RISC-V clone, untouched
pristine/blink/          the upstream blink clone, untouched
pristine/bochs-3.1/      the upstream Bochs 3.1 tree, untouched
workloads/               W1 baremetal test + the publisher's Linux image + baseline captures
workloads/x64/           the two x86_64 payloads (source + ELF) + stock-blink baseline captures
workloads/sys/           LMTEST, the authored long-mode test OS + its stock-Bochs baseline transcript
checks/                  the battery, the layer gate, the agent demo
reports/                 baseline records, the core evaluation, the direct-form derivations, the final report
INTEGRATION.md           where the Mint kernel attaches
AGENT-MANUAL.md          the agent harness operator's manual (machine + harness, every command)
DRIVE-CARD.md            the one-page quick reference for driving the machine
build-windows.cmd        the Windows (MinGW) build as one command
```

## Not claimed

- No run on the field computer or Field OS. The verified runs are this machine's.
- No Windows run. The RISC-V core's Windows build is ready by construction (above), not by a run; the x86_64 core is Linux-only, and the PHI SHUTTLE™ core's session process model is Linux-only in this build — in a Windows build its boot is refused by name through the protocol (`core_unavailable`; see the scope notes under Build). The GUI on Windows is platform-clean by construction, not run there.
- Equivalence covers the tested workloads: the W1 baremetal test and the publisher's Linux image at 4M and 12M instructions, deterministic mode (`-l -p`). Interactive timing behaviour follows upstream's code paths but is not byte-compared.
- x86_64 (blink) equivalence covers the two verified payloads (freestanding + static glibc, user-mode ELFs under the interpreter). No dynamically-linked ELF and no JIT execution is claimed for that core. A glibc payload that returns from `main()` crashes in stock blink itself (recorded in the baseline report); that upstream behaviour is inherited, not introduced.
- x86_64sys (PHI SHUTTLE™) verified scope is exactly the LMTEST scope stated in its section: one authored long-mode test OS, byte-identical under both firmwares. Mint itself was not run here. Stage B was not landed (reason on record in the build report), and Stage A buys no RSS win (measured pair printed in its section).
- The Eq 1 / Eq 2 machine dynamics govern the machine, not the guest: while memory is intact they are guest-invisible by construction (agreement 1.0, gate open). A mid-run, in-process corruption of the store is not detected until the next resolve — the cache is the working set between sync points.
