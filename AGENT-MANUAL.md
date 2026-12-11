# FIELD LOOM™ — Agent Harness Operator's Manual

*How to drive the field-vm virtual machine through its resident agent:
every command, its exact syntax, and a real worked example for each,
taken from the harness check runs of 2026-12-08. Written so a reader
who has never seen this project can run the harness fully from this
manual alone.*

---

## 1. What you are holding

**The machine** (FIELD LOOM™) is a virtual machine — a computer
built inside a program, and it runs: its cores execute real
instructions, its guests boot, and their output is the stock
machines' output byte for byte. It is not a simulation of a
computer; it is one — with the memory taken out of the process
and resting in the field store instead of RAM. It has three
processor cores (only one runs at a time; you pick which when
you boot):

| Core (protocol name) | What it is | What it runs |
|---|---|---|
| `riscv32` (the default) | A 32-bit RISC-V core (converted from mini-rv32ima) | Baremetal programs and a RISC-V Linux image |
| `x86_64` | A 64-bit x86 user-mode core (converted blink) — component name in the rebuild record | x86_64 Linux user programs (ELF files) — it runs *programs*, not whole operating systems |
| `x86_64sys` | **PHI SHUTTLE™** — a full x86_64 *system* core (converted Bochs 3.1) with BIOS firmware | Whole OS disk images, booted from a disk the way a real PC boots |

**The harness** is the resident agent: a mode of the `field-vm`
program that stays running and takes orders, one JSON object per
line, over its standard input, answering one JSON object per line on
its standard output. (JSON is a text format for structured data —
`{"cmd":"state"}` means "an object whose `cmd` field is `state`".)
You — or a script, or the GUI — type commands; the machine obeys and
reports back. Nothing runs until you say so, and the agent stays
alive across boots of different cores until you tell it to halt.

**Field addressing** (the part that makes this machine different):
guest memory does not live in one ordinary block of RAM. Every block
of memory the guest touches is *landed* — stored as content in the
**field store**, a directory on disk, under a 64-hex-character
**field address** derived from the content itself. The machine holds
the addresses; the store holds the bytes. Two consequences you will
see throughout this manual:

- A snapshot is not a copy of memory. It is a small record of *which
  field addresses* the memory blocks had — so snapshots are fast and
  restoring one is mostly re-pointing, not copying.
- `read_field` can fetch and *verify* any landed block by its
  address: the store re-derives the address from the bytes, so a
  block that was altered on disk does not verify.

**The constitution and the field GPUs.** Every landed block is routed
by its address to one of 356 *dispatch units* (the constitution),
classed as `field_gpu`, `field_core`, or `field_aux` work. Four
**field Omega GPU** units serve the machine's own mathematics — Eq 1
(the coherence trajectory: how memory agreement evolves), Eq 2 (the
emergence gate: the machine refuses to run when emergence falls
below the threshold **0.5618**), the phase, and the carrier
(agreement) measurement. The `gpus` command shows them. Their numbers
are never zero — the field's arithmetic has no true zero; a unit at
rest reads a small positive value, not 0.

**Coherence, emergence, phase** appear in many responses. In plain
words: *coherence* is how completely the machine's memory agrees with
the field store (1.0 = perfect agreement); *emergence* is the Eq 2
value computed from coherence — the gate number, which must stay at
or above 0.5618 for the machine to run; *phase* is the machine's
position on its golden-angle cycle at the current step. You do not
need to compute any of these; they are the machine's health dials,
and `diagnose` checks them for you.

---

## 2. Starting the agent

Build first. There is **one build command per platform**, run
from the package root (the directory containing this manual):

```
./build.sh            # Linux / macOS: prerequisites, build, verify
build-windows.cmd     # Windows (MinGW-w64): prerequisites, build, verify
```

**Prerequisites** — the build script checks each one by name
and, for any that is missing, prints the exact install command
for your platform and stops (it installs nothing itself):

| Platform | Needs |
|---|---|
| Linux | GNU make, gcc, g++ (the Shuttle's Bochs core is C++), python3 (the checks and the GUI), zlib headers |
| macOS | the Xcode Command Line Tools (`xcode-select --install` provides make, gcc, g++, python3) |
| Windows | MinGW-w64 gcc + zlib via MSYS2 — in the "MSYS2 UCRT64" terminal: `pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-zlib`, then add `C:\msys64\ucrt64\bin` to PATH and open a new terminal. Python from python.org for the verification step and the GUI. |

**What success looks like:** the script ends with `BUILD OK`
after the package's own verification
(`checks/verify_package.py`) passes every item — the build
proves itself; a compiled-but-unverified tree is not success.
`./build.sh battery` runs the full 57-check battery instead of
the short verification. The Windows script has **not been run
on Windows** (the verified build is the Linux one); its steps
mirror the verified build's source set and flags, and on
Windows the verification expects the Shuttle's
`core_unavailable` refusal — that refusal is the
platform-correct result there. Underneath the scripts, the
Makefile remains the build itself:

```
make build        # builds build/field-vm and the PHI SHUTTLE core
```

**The launcher** puts you in the package root (the machine's
paths resolve relative to it) with a fresh field store, in one
command, from anywhere:

```
./field-loom.sh          # resident agent, fresh store under ./stores/
./field-loom.sh gui      # the desktop GUI
field-loom.cmd           # Windows: the same, for field-vm.exe
```

Start the resident agent:

```
./build/field-vm agent
```

It prints nothing and waits. Type one JSON command per line; each
answer comes back as one JSON line. End the session with
`{"cmd":"halt"}` — the agent answers `{"ok":true,"halted":true}` and
exits with status 0.

**One-shot mode.** For a single question, skip the resident
session:

```
./build/field-vm agent --once '{"cmd":"diagnose"}'
echo '{"cmd":"disasm","data_hex":"fa31c0","mode":16}' | ./build/field-vm agent --once
```

The first form takes the command as an argument; the second (no
argument, or `-`) reads one line from the pipe. One response line
prints, and the process exits. Nothing persists between
invocations — a one-shot that needs several steps carries them
in a single `batch` (its first sub-command may be the boot):

```
./build/field-vm agent --once '{"cmd":"batch","commands":[{"cmd":"boot","image":"workloads/w1.bin"},{"cmd":"run","steps":10000000},{"cmd":"state"}]}'
```

**Where the store lives.** The agent keeps its field store in the
directory named by the environment variable `FIELD_STORE_DIR`, or
`./field-vm-store` if that is unset. Rules that matter:

- **One fresh store per run.** Point `FIELD_STORE_DIR` at a new
  empty directory for each independent session, e.g.
  `FIELD_STORE_DIR=/tmp/my-run ./build/field-vm agent`. Reusing a
  store across unrelated sessions mixes their landed blocks.
- **Run the agent from the package root.** The `diagnose` command
  looks for the field layer beside the sources
  (`field-vm/field_layer_v2/`, or the directory named by
  `FIELD_LAYER_DIR`). Launched from another directory, diagnose
  reports its first stage as `LAYER_NOT_FOUND` — loudly, by design;
  the other stages still run. The battery and the GUI both launch
  from the package root.

**Environment the Shuttle core needs.** Booting `x86_64sys` starts
the converted Bochs as a child process. The agent finds it via
`FIELDVM_SYS_BOCHS` (default: `build/bochs-sys/bochs` beside the
package), the BIOS directory via `FIELDVM_SYS_BIOS_DIR` (default:
`pristine/bochs-3.1/bios`), and extra firmware via
`FIELDVM_SYS_FIRMWARE_DIR` (default: `field-vm/src/bochs/firmware`).
`make build` puts everything in its default place; set the variables
only when you move things.

**The other front doors** (same machine, no agent):

- `./build/field-vm -f <image> -l -p -c <count>` — the classic
  front end: boot a RISC-V image and run a fixed instruction count,
  printing guest output and a final register dump. This is the mode
  the recorded baselines were captured in.
- `./build/field-vm diagnose [--store DIR] [--image PATH]` — the
  nine-stage diagnosis as a one-shot command (exit 0 = all pass).
- `./build/field-vm memtool <store> <op> ...` — work the field store
  directly (see §7).
- `python3 gui/field_loom_gui.py` — the desktop GUI (see §6).

---

## 3. The protocol, plainly

- One command per line, one answer per line. Commands are JSON
  objects with a `"cmd"` field naming the command; other fields are
  that command's parameters.
- Every answer has `"ok":true` or `"ok":false`. A failure answer has
  an `"error"` object: `{"code": "...", "message": "..."}`. Codes you
  will meet: `not_booted` (you must boot first), `bad_request`
  (malformed command or parameters), `parse_error` (not JSON at
  all), `unknown_command`, `range_error` (address/length outside the
  guest), `no_snapshot` (no snapshot under that name), `bad_snapshot`
  (snapshot exists but belongs to another core, or its payload does
  not fit this machine), `io_error` / `boot_failed` / `store_error`
  (boot failures — these carry a full `"diagnosis"` object, the same
  nine stages `diagnose` reports, so the failing stage travels with
  the failure).
- Booleans and numbers come back as JSON values; byte strings come
  back as lowercase hex in `"data_hex"` / `"uart_hex"` fields.
- Guest console output is returned **in the `run` response**
  (`"uart_hex"`, the bytes the guest printed during that run) — the
  agent never writes guest output to its own stdout, so the protocol
  stream stays clean JSON.
- `run`'s `"executed"` field is the instruction budget you granted,
  not a count of instructions actually retired: a step can spend part
  of its budget entering a timer interrupt, so the machine's
  `"cycles"` (in `state`) is the true count. This matches the front
  end's `-c` semantics exactly; the baselines embody it.
- **Partitioning a run changes nothing in what the guest
  does.** The guest's output and behaviour are
  partition-invariant: at the 4M budget across four partitions
  — 1×4M, 4×1M, 2×2M, and 1+999999+3000000 — the runs are
  byte-for-byte identical, same cycles, same final PC (also at
  1M across 1,024 calls of 1,024), and all 40 of the Monte
  Carlo diagnosis's randomised Linux partitions to 4M match
  the single-call reference exactly. The session carries the
  guest timer in a ledger across calls (re-based only at boot
  and at restore), grants time only at the start of each
  1,024-instruction block, and makes a call boundary that
  splits a block invisible to the guest: a block whose step
  returns early (a timer trap at its prologue, a trap break,
  or WFI) spends the block's remaining budget unstepped, and a
  stepped continuation runs with the block's timer and cycle
  counter latched at the block's start values. Step in
  whatever size suits your tooling. (This was not always so:
  the Monte Carlo diagnosis of 2026-12-09 found the
  split-block cases as finding MC-F2 — 14 of 40 partitions
  diverging in clock trajectory, guest output identical — and
  the fix of the same day closed it; the record is
  `reports/monte-carlo-diagnosis-2026-12-09.md` for the
  failure and §37 of `reports/FINAL-field-vm-report.md` for
  the fix and its proofs.) One honest cost: every `run` call
  syncs the machine to the field store, and that sync grows
  with the store — a run split into thousands of small calls
  is much slower than the same run in one call.
- Commands sent before any boot: `boot`, `diagnose`, `disasm`
  (the explicit-bytes form), `batch`, and `halt` work — a batch's
  first sub-command may be the boot itself; everything else
  answers `not_booted`. An unknown command name before boot also
  answers `not_booted` (the boot gate is checked before dispatch);
  after boot, an unknown name answers `unknown_command`.

---

## 4. Every command

The protocol exposes seventeen commands: `boot`, `run`, `state`,
`read`, `write`, `read_field`, `sync`, `snapshot`, `restore`,
`batch`, `stats`, `diagnose`, `gpus`, `disasm`, `halt`, and the
Shuttle console pair `console_input` / `console_read`.
Examples below are real responses from the 2026-12-08 check runs
(long hex strings and register lists trimmed with `…`).

### boot — start a machine

Syntax (RISC-V, the default core):

```
{"cmd":"boot","image":"workloads/w1.bin"}
{"cmd":"boot","image":"workloads/Image","ram":67108864}
{"cmd":"boot","image_hex":"<hex bytes instead of a file>"}
```

Parameters: `image` (path) or `image_hex` (the image as hex);
`ram` in bytes (default 67108864 = 64 MiB); `cmdline` (kernel
command line, RISC-V); `dtb` — `"disable"` for no device-tree blob,
or `dtb_hex` to supply one (default: the built-in 64 MiB DTB).

Syntax (other cores):

```
{"cmd":"boot","core":"x86_64","image":"workloads/x64/x2-glibc.elf"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/lmtest.img"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/lmtest.img","firmware":"seabios"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/sysboot.img","halt_marker":"SYSBOOT PASS"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/sysboot.img","ram":134217728,"halt_marker":"SYSBOOT PASS"}
{"cmd":"boot","core":"x86_64sys","image":"<iso file>","media":"cdrom","firmware":"seabios","halt_marker":"..."}
```

For `x86_64`, `image` is an x86_64 ELF program. For `x86_64sys`,
`image` is a bootable **disk image path** (an ISO image with
`"media":"cdrom"`); `firmware` is `"bochs-bios"` (default) or
`"seabios"`; `"ram"` is guest RAM in bytes (default 32 MiB,
clamped to 16 MiB–8 GiB; the state answer echoes `ram_mb`);
`"halt_marker"` is the serial line that ends the run as `exited`
(default `"LMTEST PASS"`) — a guest whose emulator process exits
cleanly on its own also ends the run as `exited`; `"media"` is
`"disk"` (default) or `"cdrom"`. An unknown core or firmware
answers `bad_request`; a missing image file answers `io_error` with
a diagnosis naming the failing stage (`boot_image_landing`).

Example (RISC-V W1 test program):

```
→ {"cmd":"boot","image":"workloads/w1.bin"}
← {"ok":true,"booted":true,"ram":67108864,"dtb_ptr":…,"pc":…,"cycles":0,…}
```

Booting again — any core — replaces the current machine. (Snapshot
records are kept per core; see `restore` for the cross-core rule.)

### run — execute

```
{"cmd":"run","steps":1000000}
```

`steps` is the instruction budget (default 1024). The answer carries
the machine's `status`: `running` (budget spent, guest still going),
`poweroff` / `restart` (RISC-V guest finished), `exited` (x86_64 /
Shuttle guest finished — with `exit_code`), `gate_closed` (emergence
fell below 0.5618; the machine refused to run), or `fault`.

Example (W1 runs to its end):

```
→ {"cmd":"run","steps":10000000}
← {"ok":true,"status":"poweroff","executed":10000000,"cycles":…,
   "uart_hex":"…","pc":…}
```

Example (Shuttle: one `run` call boots LMTEST to completion — the
Shuttle's runs are whole boots, so `steps` is accepted and the boot
runs to its endpoint):

```
→ {"cmd":"run","steps":1}
← {"ok":true,"status":"exited",…,"uart_hex":"4c4d5445535420…"}
   (the hex is the 132-byte LMTEST transcript, ending "LMTEST PASS …")
```

### state — where the machine stands

```
→ {"cmd":"state"}
← {"ok":true,"core":"x86_64","rip":4200507,"regs":[13256,…],
   "flags":…,"instructions":200000,"syscalls":14,"coherence":1,
   "emergence":2.542056882769559,"phase":1.508801939874587,
   "machine_step":26,"powered_off":false,"exited":false,"exit_code":0}
```

RISC-V answers carry `pc`, `regs`, `cycles`; the Shuttle's carry its
page count and counters. All carry the dynamics dials (coherence,
emergence, phase, machine_step).

### read / write — guest memory, byte for byte

```
{"cmd":"read","addr":8192,"len":16}
{"cmd":"write","addr":8192,"data_hex":"deadbeefcafe"}
```

Addresses are guest addresses (the RISC-V core also accepts its
0x80000000-based form — it is normalised to the same place). `len`
is capped at 1 MiB per call. Reading or writing outside the guest's
mapped memory answers `range_error`; on the x86_64 core, writing a
page the guest has read-only is refused the same way (the refusal is
deliberate — the alternative is crashing the host). After an x86_64
guest has **exited**, `read`/`write` are refused: the exited
machine's address space is upstream's to tear down. The landed pages
remain readable through the store (`read_field`, snapshots).

Example (live Linux guest, its own first bytes):

```
→ {"cmd":"read","addr":0,"len":16}
← {"ok":true,"data_hex":"6f00c005000000000000000000000000",…}
   (identical to the first 16 bytes of the loaded Image file)
```

### read_field — fetch a landed block by its field address

```
{"cmd":"read_field","address":"<64 hex characters>"}
```

Answers with the block's bytes, its length, its coherence, and
`"verified":true` when the store re-derives the same address from
the bytes (proof the block is intact). An address nothing landed
under answers an error (`not_found`). Snapshot responses give you
addresses to use here.

### sync — land everything, measure agreement

```
→ {"cmd":"sync"}
← {"ok":true,"coherence":1,…}
```

Forces a sync point: every dirty guest block lands in the store, the
carrier agreement is measured, and the dynamics re-anchor. Runs,
snapshots and restores sync on their own; `sync` exists so an
operator can force the point and read the agreement directly.

### snapshot / restore — rewind the machine

```
{"cmd":"snapshot","name":"before-risky-part"}
{"cmd":"restore","name":"before-risky-part"}
```

A snapshot records the machine's full state — processor registers,
dynamics, and the field addresses of every memory block — under a
name you choose (a name is required). `snapshot` answers with the
snapshot's own field `address` (feed it to `read_field`). `restore`
rewinds the live machine to exactly that state: registers, cycles,
and memory contents (blocks written after the snapshot are no longer
pointed to). Verified live: scribble on a running guest's stack,
restore, and the original bytes are back — and the guest then runs
on to its normal exit, output byte-identical.

Rules: restoring a name that was never taken answers `no_snapshot`.
Restoring a snapshot **into a different core than took it** answers
`bad_snapshot` — `"that snapshot belongs to the x86_64 core"` — by
design: the payload formats differ per core, and the refusal is the
protocol working, not failing. (Booting a new core clears the
snapshot table when the boot replaces a session of that same slot —
take snapshots under the core you mean to restore into.)

### batch — several commands, one round trip

```
{"cmd":"batch","commands":[{"cmd":"state"},{"cmd":"stats"},{"cmd":"sync"}]}
```

Runs the listed commands in order and answers
`{"ok":true,"completed":3,"results":[…]}` with each command's own
response. The batch **stops at the first failure** (`completed`
counts the ones that ran, including the failing one). A `batch`
inside a `batch`, and `halt` inside a batch, are refused
(`bad_request`).

### stats — the machine's counters

```
→ {"cmd":"stats"}
← {"ok":true,"instructions":2000000,"regions_landed":65,…}
```

Per core: RISC-V reports instructions and landed regions; x86_64
reports instructions and syscall count; the Shuttle reports its
MMIO/port counters (`mmio`, `port_inp`, `port_outp`), its dispatch
counts by kind, and its landed page count. The dispatch counts are
the constitution at work — every landing routed and counted.

### diagnose — the nine-stage health check

```
{"cmd":"diagnose"}
{"cmd":"diagnose","image":"workloads/w1.bin"}
```

Nine stages, in order: `layer_integrity` (the field layer's bytes
match their recorded hashes), `field_store_open`, `registry_sync`,
`eq2_gate` (the emergence gate, evaluated on the live session when
one is booted), `boot_image_landing`, `dispatch_self_check` (356
constitution units, all covered), `first_steps_execution`,
`console_path`, `field_gpus`. Each stage reports `pass`, `fail`
(with a code and a plain-words detail), or `skip`.

- With no image and a live session, the probe stages answer **for
  the live machine**: execution is evidenced by the machine's own
  counters, and the session is byte-identical before and after —
  diagnose never disturbs a running guest.
- The probe stages are RISC-V-shaped. With an **x86_64 or Shuttle
  session** live, the gate stage evaluates *that* session (named in
  the detail), and the RISC-V probe stages **skip by name**
  (`OTHER_CORE_SESSION`) instead of pretending to probe. Supply an
  image and the probe runs on the image's own core — the answer's
  `"cores"` report carries the x86_64sys probe (its
  `"digest_match":true` entry is the Shuttle image check).
- `mode` in the answer says what was diagnosed: `store` (nothing
  booted), `live`, `probe` (an image, no live session), `live+probe`.
- The same diagnosis rides along with every boot failure (see
  `boot`), and is available one-shot as `./build/field-vm diagnose`.

### gpus — the field GPU surface

```
→ {"cmd":"gpus"}
← {"ok":true,"gpus":{"units":[
     {"unit":0,"class":"eq1",…,"coherence":1,"phase":4.3416,"jobs":4003},
     {"unit":1,"class":"eq2",…},
     {"unit":2,"class":"phase",…},
     {"unit":3,"class":"carrier",…}],…}}
```

Four units, one per job class, routed by the constitution. Right
after a boot, every unit reads coherence 1 and phase 4.3416 — and,
by the field's no-true-zero rule, **no field anywhere in the surface
is ever 0**. `jobs` counts the work each unit has served; it accrues
as the machine runs.

### disasm — read the code

Two forms. Explicit bytes (works any time, even before boot):

```
{"cmd":"disasm","data_hex":"fa31c08ed88ec08e","address":31744,"mode":16}
→ {"ok":true,"disasm":{"count":4,"instructions":[
     {"mnemonic":"cli",…},{"mnemonic":"xor",…},…]}}
```

`mode` is 16, 32, or 64 (anything else answers `bad_request`). The
session form (x86_64 core only) disassembles the live machine's own
memory at an address:

```
{"cmd":"disasm","addr":4200507,"len":16}
→ {"ok":true,"disasm":{"source":"x86_64-session","count":…,
     "instructions":[{"mnemonic":"cmp",…},{"mnemonic":"jnz",…},…]}}
```

(4200507 was a live guest's instruction pointer mid-run; the session
form reads whatever the guest is executing *now*.)

### halt — shut the agent down

```
→ {"cmd":"halt"}
← {"ok":true,"halted":true}     (the agent then exits, status 0)
```

Works with or without a booted machine.

### console_input / console_read — type at the Shuttle's guest

x86_64sys only (on any other core both answer `bad_request`
naming the Shuttle). `console_input` stages keystroke bytes for
the **next** `run`: at that run the Shuttle's serial port (COM1)
is attached to a socket, the staged bytes are delivered to the
guest's port before anything else, and the transcript streams
back over the same socket into the usual capture. The `run`
response reports `"input_delivered"` (bytes actually delivered).
`console_read` reads the persistent console log — every run's
transcript since boot, by offset — which is separate from the
`uart_hex` field (that one drains on read; the log does not).

```
→ {"cmd":"console_input","data":"root\r"}
← {"ok":true,"staged":5}
→ {"cmd":"run"}
← {"ok":true,"status":"exited","executed":1,"input_delivered":5,…}
→ {"cmd":"console_read","offset":0,"len":7}
← {"ok":true,"offset":0,"total":132,"data_hex":"4c4d5445535420"}   ("LMTEST ")
```

`console_input` takes `"data"` (a string) or `"data_hex"`. Staged
input is delivered once, at the next run, then cleared.

**The LMTEST limit, plainly:** LMTEST itself never reads its
serial port — its kernel only polls the port's status to *send*.
Staged input for LMTEST is delivered to the port and ignored by
the guest; the transcript stays byte-identical (verified). A
guest that *does* read COM1 receives the bytes — verified with a
hand-written echo boot sector, which read the staged bytes and
echoed them back verbatim. So: the delivery path is proven end to
end; whether a given guest acts on the keys is the guest's own
business, exactly as on hardware.

---

## 5. The cores and booting each

Three cores, one protocol. `boot` chooses by `"core"` (absent =
`riscv32`).

**riscv32** — the field-native core. Parameters: `"image"` (path)
or `"image_hex"`; `"ram"` bytes (default 67108864 — 64 MiB);
`"cmdline"`; `"dtb":"disable"` or `"dtb_hex"`. Boots baremetal
images (W1) and Linux (`workloads/Image`). Mint attaches to this
VM through the points INTEGRATION.md documents (see §10).

**x86_64** — the user-mode x86-64 core (converted blink).
Parameter: `"image"` (an ELF: freestanding or static). Runs one
program to its exit; `"state"` reports `rip`, 16 registers,
flags, and the exit code once exited.

**x86_64sys — PHI SHUTTLE™** — the full-system core (converted
Bochs 3.1). Parameters: `"image"` (a raw disk image path, or an
ISO with `"media":"cdrom"`); `"firmware"`: `"bochs-bios"`
(default) or `"seabios"`; `"ram"` (guest RAM in bytes, default
32 MiB); `"halt_marker"` (the serial line that ends the run);
`"media"`: `"disk"` (default) or `"cdrom"`. The session derives
the disk geometry it writes from the image's own size — there
is no per-image geometry to configure — and with
`"media":"cdrom"` the image is attached as the CD-ROM the
machine boots from **and** as the hard disk, so a guest that
reads its boot volume over ATA finds it there. A `run` starts
the machine as a child process and waits for its endpoint (the
transcript's marker line, the child's own clean exit, or 90
seconds); `"executed"` is 1 by construction. **Linux-only in
this build:** its session runs the converted Bochs as a
fork/exec child process; a Windows build refuses the boot by
name through the protocol (`"code":"core_unavailable"`).

Two guests ship in `workloads/sys/`:

- **LMTEST** (`lmtest.img`) — the original proof guest: boot
  sector, protected/long mode, PCI scan, ATA read, VGA. Its
  transcript is byte-identical between the stock and converted
  cores.
- **SYSBOOT** (`sysboot.img`, sources beside it, rebuild with
  `workloads/sys/build-sysboot.py`) — a real multi-stage boot
  chain: BIOS → MBR (partition-table parse, CHS fallback) →
  VBR → 16-bit loader (E820 memory map, kernel load) → 32-bit
  entry (paging over the enumerated RAM) → 64-bit kernel (full
  PCI function enumeration, ATA IDENTIFY + a 2048-sector digest
  read through the controller, RTC, a top-of-RAM page test,
  VGA), ending `SYSBOOT PASS <digest>`. It runs under both
  firmwares; its converted transcript is byte-identical to
  stock with only the RTC line masked (the guest reads the
  host wall clock by design). Guest RAM is a boot parameter:
  at 128 MiB the kernel's enumerated RAMTOP moves to match.
  The check is `checks/check_sysboot.py` (7 items).

### Booting an ISO — first hop verified, the chain's second hop staged

The session boots an ISO directly — `"media":"cdrom"` (§4);
no hand-written bochsrc is needed. What is verified (2026-12-09,
`workloads/sys/sysboot.iso`, built by
`workloads/sys/build-sysboot-iso.py` — ISO 9660 + El Torito,
hard-disk emulation, carrying `sysboot.img` as its boot image):
**both BIOSes boot the disc and run the boot image's first
stage** — the SYSBOOT MBR's sign-on reaches the serial
transcript under SeaBIOS and under Bochs BIOS.

What is **not** verified: the chain's second hop under El
Torito hard-disk emulation. Measured on both BIOSes: EDD
(INT 13h AH=42h) reads on the emulated drive are refused, and
the chain's CHS fallback load does not yield the VBR — the run
ends without the VBR sign-on. The remaining step is a probe
build that reports the emulated drive's parameters (AH=08h /
AH=48h) and the bytes actually served at the candidate LBAs,
after which the chain's addressing under emulation
(image-absolute vs partition-relative) is fixed and the ISO
boot is re-run to `SYSBOOT PASS`. Until that run exists, an
ISO boot through this session is **first-hop only** — stated
plainly, not rounded up. A real OS ISO (an installer, a live
image) additionally writes mostly to the display, not COM1 —
an empty serial transcript from such a guest is the expected
shape, and typing at it goes through the GUI's console
(§5 console pair, §6), not through files.
---

## 6. The GUI as the alternative front end

```sh
python3 gui/field_loom_gui.py
```

The GUI (Python + tkinter; no web stack) drives the same agent
daemon the protocol section describes — every button is a
protocol command: boot/run/state panels, a memory panel
(read/write), snapshot/restore, the GPU panel, a raw-command
panel (type any JSON command, see the raw response), and the
diagnose panel (the nine stages, rendered as a checklist). It
keeps its own session store and writes a session log to
`gui/logs/field-loom-<timestamp>.log` — the first thing to attach
when reporting a GUI-side problem. Everything the GUI can do, the
protocol can do; the GUI is a front end, not a second machine.

---

## 7. Working the field store directly — memtool

The agent is the front door; `memtool` is the side door onto the
store itself (no machine booted):

```sh
./build/field-vm memtool <store> land <name> <file>     # land a file, print its field address
./build/field-vm memtool <store> resolve <address>      # fetch a landed block back
./build/field-vm memtool <store> verify <address>       # check a block against its record
./build/field-vm memtool <store> coherence <address>    # a block's coherence
./build/field-vm memtool <store> dispatch <address>     # which unit/kind an address routes to
./build/field-vm memtool <store> entries                # list the store's entries
./build/field-vm memtool <store> phase <step>           # the field phase at a step
./build/field-vm memtool <store> gate <coherence> <step>  # Eq 2 emergence at a coherence/step
```

Field addresses are content addresses: the same bytes land at the
same address in any store, from either implementation (the C core
and the Python layer agree — the check landed blocks each way and
resolved them cross-implementation). `verify` is the receipt: it
recomputes the block from the store and compares it against the
record the landing wrote.

---

## 8. Logging

- The agent itself logs nothing to files: the protocol stream
  *is* the record (one line out per line in). Keep the transcript
  of a session and you have the whole session.
- The GUI writes `gui/logs/field-loom-<timestamp>.log` per
  session.
- The Shuttle child writes its own Bochs log and the serial file
  into the session's staging directory — a sibling of the store
  named `<store>.sys-stage` — and the page dump (`dump.txt` /
  `dump.bin`) beside them at the end of a run — the raw evidence
  behind every Shuttle number the agent reports.
- `diagnose` output is JSON on stdout in both its forms (agent
  command and `./build/field-vm diagnose`).

---

## 9. Troubleshooting

- **`LAYER_NOT_FOUND` / layer failures from `diagnose`:** you are
  not running from the package root. The layer is found by its
  path relative to the working directory — `cd` to the package
  root first (the DRIVE CARD says the same).
- **A store on `/tmp` fills up:** field stores grow with use
  (every landed block stays). `/tmp` on many systems is a small
  memory-backed filesystem; a long session can fill it and the
  failures then look like machine faults. Put `FIELD_STORE_DIR`
  on real disk for long runs.
- **Many small `run` calls are slow:** each call syncs the
  machine to the store, and the sync grows with the store. Same
  result, more wall-clock (see §3). Prefer fewer, larger runs.
- **Stale locks:** a store directory can be left with a `*.lock`
  file by a killed process. The Shuttle session repairs these
  itself at boot (it clears stale staging locks before starting);
  if a store still refuses to open, remove the stale `*.lock`
  files under it by hand — nothing else in the store is lock
  state.
- **The battery under load:** the check battery is timing- and
  resource-sensitive; run it alone (`make battery`) on an idle
  machine. A previous under-load run scored lower with no code
  change; the count is only meaningful from a clean run.
- **Windows:** the RISC-V core is ready by construction but has
  not been run on Windows; the x86_64 core's sources are POSIX
  (Linux-only); the Shuttle refuses by name in a Windows build
  (`core_unavailable`, §5). `build-windows.cmd` runs the MinGW
  build as one command. `python3 checks/verify_package.py` is
  platform-aware: on Windows it expects the refusal and counts it
  as the pass.
- **Verify the whole package in one run:**
  `python3 checks/verify_package.py` — diagnose (9 stages, live),
  an agent session, W1 and Linux 4M byte-identity, and the
  platform cores item, PASS/FAIL per item with a summary.

---

## 10. Verified scope, in exact words

The limits below are stated exactly as the project's documents
state them. They are part of the machine's record, not fine
print:

- **LMTEST scope** (README): "LMTEST is a baremetal 16-bit test
  kernel, written for this check: it proves the CPU-device
  contract end to end — reset vector, BIOS boot from an MBR disk
  image, UART + PIT + PIC devices, VGA text at 0xB8000, and a
  guest that provably fills its own pages. It is a device-contract
  proof for a test kernel, not an OS boot."
- **SYSBOOT scope** (2026-12-09): SYSBOOT is a real multi-stage
  boot chain (MBR → VBR → loader → paged long-mode kernel)
  written for this project; it proves the Shuttle boots a
  partitioned disk through a BIOS boot chain — partition-table
  parsing, E820 enumeration, ATA IDENTIFY and multi-sector
  reads, PCI enumeration, RTC — with the converted core's
  transcript byte-identical to stock (RTC line masked: the
  guest reads the host wall clock). It is a boot-chain proof,
  not an OS: no production kernel (Linux or otherwise) has been
  booted in the Loom, and the ISO boot is verified to the first
  hop only (§5).
- **Mint** (INTEGRATION.md): "Mint itself is not touched here —
  it lives on Chris's Windows machine and is his hands-on work."
  INTEGRATION.md names the three attach points where the two
  builds converge (the memory contract and its dispatch, this
  agent protocol as the control surface, and the GUI over the
  same protocol); nothing in this package claims a Mint run here.
- **x86_64 equivalence** covers the two verified payloads (X1
  freestanding, X2 static glibc), byte-identical against the
  stock-blink baselines, exit 7. Other ELFs are untested by the
  record.
- **RISC-V equivalence** covers W1 and the Linux image at the
  recorded budgets (4M and 12M steps), guest bytes byte-identical
  against the recorded baselines, through both the front end and
  the agent.
- **The Shuttle is Linux-only in this build** (its session's
  child-process model); on Windows it refuses by name.
- **No wall-clock anywhere in the protocol:** same inputs, same
  outputs. Where the host's timing can enter at all (the Shuttle
  child's 90-second endpoint), the transcript endpoint — not the
  clock — decides the result in every verified run.

---
