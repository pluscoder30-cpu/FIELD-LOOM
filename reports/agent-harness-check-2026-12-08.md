# Agent Harness Check — FIELD LOOM™, 2026-12-08

Chris's direction (2026-12-08 20:40 MST): check the WHOLE harness —
the agent protocol **and** the virtual machine itself, each in its
own right — every part exercised live, evidence per part, any
defect named with its reproduction. Steers applied during the run:
the **beta check** (every command exercised against a live booted
session, per-command live/idle distinction recorded), the
**fix-and-report rule** (every defect found is fixed in this same
run and re-verified live; the report keeps both entries), and
**Part 4** (seven usability items, each claim verified against the
tree before any fix). The judgement (Part 3) is §9, written last,
over the final state.

All runs were made in this session, in this environment, against
the tree as shipped (Parts 1–2) and then against the final tree
(Part 4 + fixes). Drivers lived in /tmp (ephemeral); the numbers
below are the evidence, and the battery archives its own results
in `checks/results-archive/`.

---

## 1. Protocol surface exercised (Part 1, sections S0–S6)

The protocol as implemented (`field-vm/src/agent.c`) exposes 15
commands at check start: boot, run, state, read, write, read_field,
sync, snapshot, restore, batch, stats, diagnose, gpus, disasm,
halt. (Part 4 added console_input / console_read — §8.)

| Area | Result | Evidence (highlights) |
|---|---|---|
| S0 pre-boot & errors | **14/14 PASS** | parse_error; bad_request ×2; not_booted ×3 (an unknown command before boot answers not_booted — the boot gate precedes dispatch); diagnose pre-boot, 9 stages; disasm data form unbooted (boot sector → `cli` / `xor ax, ax`); bad mode → bad_request; unknown core → bad_request; missing image → io_error **with** diagnosis, failing_stage boot_image_landing; oversized image → bad_request with diagnosis; halt after failed boots OK, daemon exit 0 |
| S1 RISC-V via agent | **25/25 PASS** | boot W1; **gpus immediately after boot: 4 units, coherence 1, phase 4.3416 on every unit, no zeros (the R1 fix, verified live)**; run/state agreement; stats regions=1024, dispatch counted; sync coherence 1; snapshot lands with a 64-hex field address; read_field resolves it (verified=true, coherence 1, length 66796); all-zero address → not_found; write/read @8192 round-trips `deadbeefcafe`; batch round-trip, batch stops at first failure (completed=2/3), nested batch and halt-in-batch refused bad_request; restore reproduces snapshot pc/cycles/regs/coherence and rolls memory back |
| S1b W1 guest bytes | **PASS** | guest UART via agent == baseline guest bytes (257 B, sha256 prefix 9be79a0cdde19a77). The baseline file's trailing `POWEROFF@0x000000000000135e` line is the front end's own line, not guest output |
| S2 Linux via agent | **PASS** | A **single** agent `run` call reproduces the baseline guest bytes **exactly** at 4M (2303 B) and at 12M (2675 B, sha256 prefix babdcf4a968ae40a, cycles 11,269,888). The recorded baselines end with a 411-byte front-end DumpState line that is not guest output. `executed` in run responses reports the granted budget, not retired instructions (4M: executed=4000000, cycles=3956992 — the 43,008 gap is 42×1024 chunks spent entering timer interrupts; upstream step semantics, the front end's `-c` has the same budget semantics, the baselines embody it) — a naming wart, documented in the manual §3 |
| S3 x86_64 via agent | **PASS** (defect 1 found here — §6) | X2 snapshot 2260 pages, restore wrote 2090 / skipped_readonly 170; write to a read-only page refused (range_error, no crash); X2 exit 7, output byte-identical to the stock-blink baseline (67 B, sha256 prefix 26ca4d9b09ea23f3); read after exit refused; restore into an exited machine refused (bad_snapshot); **cross-core refusal verified**: restoring an x86_64 snapshot under riscv32 → bad_snapshot "that snapshot belongs to the x86_64 core" |
| S4 Shuttle via agent | **12/12 PASS** | LMTEST transcript 132 B, sha256 `27db5abfaf222a316a6f12f1fc7d2f6380703b718f876ce6d7b3c8f6695b5010` == stock baseline; stats mmio handler=21123, port_inp=505468, port_outp=13555, dispatch {gpu 1, core 25, aux 99}, pages=121; gpus 4 units no zeros; write/read @0x300000 round-trips; snapshot/restore FVSYS1 pages preserved (122); read_field resolves the sys snapshot; diagnose probes x86_64sys (digest_match true); unknown firmware → bad_request |
| S5 SeaBIOS + reused store | **4/4 PASS** | SeaBIOS transcript byte-identical; firmware payloads landed (sys/firmware/bios, sys/firmware/vgabios); second (bochs-bios) and third (seabios) boots on ONE store in separate daemons both reach the PASS transcript; no stale.lock files left (stale-lock repair holds live) |
| S6 halt before boot | **PASS** | halted, daemon exit 0 |

## 2. The beta sweep — every command against a live guest (S7)

**31/31 PASS** (final run, against the fixed tree; daemons spawned
with cwd = package root, stores on disk scratch).

- **RISC-V, Linux guest up** (status running after 2M steps):
  state/stats/gpus/sync all live; gpus jobs accruing
  [4003, 3888, 3826, 3779], no zeros; read @0 == the loaded Image's
  first 16 bytes (`6f00c005000000000000000000000000`); write+read on
  live guest RAM round-trips (original bytes restored after);
  snapshot + read_field live (length 66796); **diagnose live:
  mode=live, ok=true, 9/9 stages, guest pc/cycles byte-identical
  before/after** (diagnose does not disturb the session); batch
  live completed=3; disasm data form live; restore rewinds the
  running guest (cycles back to the snapshot-time 2,000,000) and
  the guest resumes running; halt with guest up, rc=0.
- **x86_64 live**: disasm session form at the **live** rip
  (rip=4200507 → cmp/jnz/lea); write+read on the guest's own stack
  @rsp−64 round-trips (`deadbeefcafebabe`); restore undoes the
  scribble; gpus/sync/stats live; diagnose live ok=true mode=live;
  **after all live interventions the guest still exits 7 with
  byte-identical output**.
- **Shuttle**: its guest completes inside one run call, so its
  "live" window is booted-but-not-yet-run — the distinction is
  recorded, per the beta rule: state/stats/gpus/sync, write/read
  round-trip, snapshot + read_field, disasm, then run → exited,
  transcript identical; restore of the pre-run snapshot after exit
  OK; halt ok.

**Live/idle distinction, per command:** every command works live
on its core. Two honest qualifications: disasm's session form is
x86_64-only (its data form works everywhere, including pre-boot);
the Shuttle's live window is booted-not-yet-run by construction
(its run is a single child-process execution to its endpoint).

## 3. The machine itself, exercised directly (VM-direct)

**17/17 PASS.**

- Field layer integrity: md5 `29458ebe5af20dee81f8d09396ff1ad3`
  (field_layer.py) and `22ac07b1f020dde362347008e8d04d03`
  (check_field_layer_v2.py) — both match the record, verified by
  shell and in-check; the layer self-check passes ("FAILURES:
  none").
- Front-end equivalence: stock AND converted front end, W1 ==
  baseline (285 B, sha256 prefix 7a8ee7f74a406c90); stock AND
  converted, Linux 4M == baseline (2714 B incl. front-end lines,
  sha256 prefix 7d78cd2ecb463fd5); converted, Linux 12M ==
  baseline (3086 B, sha256 prefix 0398eab61c51c734).
- Cross-implementation store agreement: C lands → Python layer
  resolves + verifies; Python lands → C resolves + verifies,
  coherence 1.0 (783 B block).
- **Constitution dispatch: 356 addresses, C == Python on
  unit/kind/phase, 0 mismatches; counts gpu/core/aux =
  {4, 96, 256}; 237 distinct units.**
- Direct-form dynamics: phase_at C == Python at 8 steps (1e-12);
  Eq 2 E(1.0)=2.5358 (gate open), E(0.2)=0.1876 (shut); threshold
  0.5618.
- Shuttle direct: stock Bochs LMTEST == baseline AND converted
  Bochs (PHI SHUTTLE) LMTEST == baseline (132 B, sha256
  27db5abf…); converted Bochs SIGTERM page dump: **153 pages**
  landed (the dump is `<base>.txt` / `<base>.bin` files;
  FIELDVM_SYS_DUMP is a file base path; the dump fires on
  SIGTERM/SIGINT).
- diagnose CLI healthy from the package root: exit 0, 9 stages
  pass; on a tampered layer copy: exit 1, layer_integrity
  LAYER_MD5_MISMATCH. `make agent-demo`: DEMO OK.

## 4. Battery

- Mid-check run (tree with fixes A, B, and the diagnose fix in):
  **57/57 checks passed in 188.3 s**, archived to
  `checks/results-archive/battery-results-20261209T061441.json`.
- **Final run, at the final tree state (all fixes + all Part 4
  items): 57/57 checks passed in 183.2 s**, archived to
  `checks/results-archive/battery-results-20261209T063318.json`.
- Standing caution (also in the manual): run the battery alone.
  A previous under-load run scored 50/57 with no code change.

## 5. GUI drive

**10/10 PASS** — the FieldLoomApp driven programmatically under
Xvfb through its own methods: startup + first diagnosis rendered
(13 rows: 9 stages + 4 sys-probe rows, all ✓); run_diagnosis all
✓; boot W1 (booted=True); run W1 → console shows the full W1
transcript ending DONE; memory write/read round-trips in the
memory panel (`de ad be ef ca fe` @8192); snapshot + restore via
the GUI; gpus panel; raw command round-trips a state response in
the raw panel; **LMTEST via the GUI on the Shuttle: console shows
`LMTEST PASS 228d5a18db560325`**; session log written
(`gui/logs/field-loom-20261209-061615.log`).

Pixel capture was NOT repeated (python-xlib is not installed; PIL
is) — the rebuild's stage-4 VISION-REVIEW stands as the visual
record. Stated plainly, per the brief.

---

## 6. Defects found — and fixed, with both entries (fix-and-report rule)

### Defect 1 — the agent daemon dies on the second x86_64 boot after an X2 (glibc) session

**As found.** In ONE daemon: boot X2 → boot X1 → **SIGSEGV
(−11)**; X2→X2 → **SIGABRT (−6)** with the blink assertion
`field-vm/src/blink/memory.c:58: assertion failed: ~entry &
PAGE_RSRV`; X2→riscv→X1 → SIGSEGV at the X1 boot. X1→X2 and X1→X1
survive. Nothing had caught it: every battery check uses a fresh
daemon per check and never boots x86_64 twice in one daemon after
an X2 session; the GUI's recorded flows never do either.
**Locus, line-proven** (debug build + LD_PRELOAD backtrace,
resolved with addr2line; ASan builds masked the bug — both
sequences survived under ASan): LoadPte (blink/bus.h:79) ←
ReserveVirtual (blink/memorymalloc.c:909) ← LoadElfLoadSegment ←
LoadElf ← LoadProgram ← fv_machine_load (fieldvm_glue.c) ←
x64_session_boot ← cmd_boot_x64. **Mechanism:** blink's page
allocator keeps **process-global** structures (the free-list
`g_allocator.pages`, the host-page registry `g_hostpages`)
holding raw page pointers; upstream's pages are host mmaps never
unmapped in its one-machine-per-process life, but the glue carved
chunks from a **per-machine 256 MB arena freed with the
machine** — so after an X2 session ended, the globals pointed
into freed memory, and the next machine's load walked stale page
tables. (Contents were never the problem: upstream zeroes
recycled pages, and teardown returns a dead machine's pages to
the list. Why X1-first sequences stay benign is stated as the
unproven part: its small layout keeps the stale entries harmless
or the list short.)
**Fix** (glue only — `field-vm/src/blink/fieldvm_glue.c`, no
vendored-blink edits): the arena is now **process-lifetime** —
allocated once on first use, never freed; per-machine arena
fields removed; fv_machine_free no longer frees an arena; the
header comment and the hook-1 contract phrase in
`fieldvm_hooks.h` corrected to say so. Carve growth is bounded by
the largest machine's footprint, because teardown returns zeroed
pages to the free-list for recycling.
**Re-verification** (one daemon): X2 run → exit 7 byte-identical;
riscv W1 interleave → poweroff; X1 boots (pre-fix: SIGSEGV here)
and runs byte-identical (53 B); X2 boots again (pre-fix: SIGABRT
here) and runs → exit 7 byte-identical; halt rc=0 — **7/7 PASS**.
The X2X1 and X2X2 repro sequences also survive individually.

### Defect 2 — the guest clock depended on how the operator partitions run calls

**As found.** A single run call was baseline-exact at 4M and 12M,
but partitioned calls diverged in the guest's own printk
timestamps: 4×1M vs 1×4M = 17 bytes across 5 timestamp fields
(e.g. `[ 0.000000]` vs `[ 0.001024]`); the front-end-pattern
partition 11719×1024 vs the 12M baseline guest bytes = **3608 B
vs 2675 B, cycles 4,668,335 vs 11,269,888** (one complete run,
651 s). Two root causes in source: (a) cmd_run re-based the
elapsed-time accumulator on every call, discarding each call's
un-granted tail (≤1024 cycles of guest time per boundary) — the
front end keeps a run-long accumulator; (b) even with the ledger,
a partial **remainder chunk at a call boundary** (e.g. 576 at 1M
boundaries) shifts the session's step grid, and the guest's
timer traps/WFI land on that grid.
**Fix** (agent.c only): (a) a session ledger
`g_time_base`/`g_time_granted` — set at riscv boot, re-based at
riscv restore; cmd_run grants elapsed = (cycles − base) −
granted, the front end's continuous model. (b) a step grid
`g_budget_total` — reset at boot/restore with the ledger; each
call's first step completes the current 1024 block, so the
step-call sequence is the front end's grid under any
partitioning. Both carry comments citing the measured 1024µs
timestamp move.
**Re-verification.** Cycles equality at 200×1024 (204800 ==
204800); 1024×1024 == 1×1M byte-for-byte; after the grid fix:
1×4M == baseline, **4×1M == 1×4M byte-for-byte with PC and cycles
equal, 2×2M == 1×4M, and the adversarial partition
1 + 999999 + 3000000 == 1×4M byte-for-byte with PC equal**.
**Not completed:** the full 11719×1024 12M chunked run post-fix —
the verification process was killed at ~110 min / 6,182 CPU-s
(per-call sync cost grows with the landed store; pre-fix the
same pattern took 651 s wall under load). Recorded honestly as
an observed performance limit of many-call operation; partition
invariance is proven at 4M across four partitions and at 1M
across 1024 calls, and the manual's §3 states the claim in
exactly that verified form.

### Defect 3 — diagnose lied about non-RISC-V sessions

**As found.** With an x86_64 session booted and running,
`diagnose` answered mode=store, ok=false: eq2_gate claimed
"reference state (no session…)" and boot_image_landing /
first_steps_execution failed NO_IMAGE "no machine is booted" —
false statements while a machine **was** booted (diagnose only
ever received the riscv session).
**Fix.** A `diag_live_other` descriptor (core name, coherence,
emergence, machine_step, instructions, console_bytes) now flows
into vm_diagnose_json (the agent passes a helper that refreshes
and describes the x86_64/Shuttle session; the CLI passes NULL).
eq2_gate evaluates the other session's real coherence/step and
names it ("live x86_64 session: emergence 2.54206 >= C_crit
0.5618"); boot_image_landing and console_path skip **by name**
(status 2, code OTHER_CORE_SESSION — the same honest pattern the
image side already used for wrong-core images);
first_steps_execution passes on the live machine's own counters
with the probe's inapplicability stated; mode reads "live" when
an other-core session is live.
**Re-verification.** riscv Linux live → ok=true, mode=live, 9/9
pass; x86_64 live → ok=true, mode=live, eq2_gate naming the
x86_64 session, two stages skip OTHER_CORE_SESSION, rest pass.
Battery stayed 57/57 with this fix in.

### Defect 4 — a batch opening with boot was refused on a fresh daemon (found in Part 4)

**As found** (while verifying item 3's one-shot mode):
`{"cmd":"batch","commands":[{"cmd":"boot",…},…]}` on a fresh
daemon answered `not_booted` — the batch dispatch sat **after**
the boot gate in handle_command, so the one pattern a fresh
daemon (and every `--once` invocation) most needs could never
run. Batches issued after a boot worked, which is why S1's batch
tests passed.
**Fix.** The batch body was extracted to `cmd_batch` and is now
dispatched **before** the gate, beside diagnose/disasm; each
sub-command still passes through handle_command and enforces its
own rules, and the nested-batch / halt-in-batch refusals are
unchanged.
**Re-verification.** `agent --once` with a batch of
boot+run+state on W1 returns all three results (booted →
poweroff → state) in one invocation; the resident path re-checked
in the final battery (57/57, §4).

---

## 7. Defects of the check itself (kept separate, per Part 3)

1. An S3 disasm assertion failed (`add/imul/cmp`) because the
   check disassembled at a mid-execution RIP after a restore.
   Re-run at a fresh boot's entry RIP, both X1 and X2 give
   `endbr64` first — matching the battery. Check-side error.
2. The first live-sweep run scored 28/31 with three failures, all
   check- or environment-side: (a) the sweep's x64 write address
   0x4A0000 is simply not a mapped writable page at that point —
   the protocol refused cleanly with range_error (the sweep was
   corrected to write the guest's own stack @rsp−64); (b)+(c) the
   sweep's diagnose "failures" were the CWD-relative layer lookup
   (LAYER_NOT_FOUND — daemons spawned from $HOME) plus the
   genuine Defect 3. The driver was corrected (cwd = package
   root, stack address) and re-run 31/31.
3. The VM-direct first run scored 13/17 with three check defects,
   each proven against the battery's own method: a hand-written
   bochsrc pointed vgaromimage at a non-existent path; the
   diagnose CLI runs inherited the wrong CWD (same layer lookup);
   the page-dump check counted files in a directory when
   FIELDVM_SYS_DUMP is a file base path. All corrected and
   re-run green.
4. Two reproduction/verification runs were lost to environment
   SIGTERMs (see §8): the pre-fix divergence rests on the one
   complete 11719×1024 run plus the 4×1M timestamp evidence, not
   on two full runs. Stated here so the record does not imply
   more runs than exist.

## 8. Environmental incidents (honesty section)

- **/tmp is a 512 MB tmpfs and fills with field stores** — it hit
  100% twice during the check (once from a 512 MB emulation
  store; it caused one anomalous Linux run — 6007 B / cycles
  11,585,867 — NOT reproduced on a clean /tmp, mechanism inferred
  not proven, and one all-empty bisect; both re-run clean). Later
  drivers put stores on disk scratch. The manual's troubleshooting
  now carries the warning.
- The service restarted once mid-run (~20:47 MST 2026-12-08). Two
  long verification processes were SIGTERM-killed (one at ~17.7
  min, one at ~110 min — the latter is Defect 2's uncompleted
  12M partition run). A self-inflicted pkill matched the check's
  own shell once (pattern in its own command line) — harmless,
  retried with a bracket pattern.
- python-xlib is not installed (PIL is); xvfb-run exists, tkinter
  works. Hence §5's pixel-capture note.

---

## 9. PART 4 — the seven usability items

Each claim was verified against the tree before any fix.

1. **Windows build compiles as published.** (a) `#include
   <stdio.h>` in disasm.c — claim CONFIRMED (snprintf used at
   lines 34–35 with no stdio include); **fixed**. (b) README gcc
   line missing `-Ifield-vm/src/zydis` — claim CONFIRMED (the
   Makefile has it; the README line did not); **fixed**, and the
   MSVC `cl` line given the same include for consistency.
   (c) sys_session.c Windows path — **the structured refusal was
   chosen**, because the port cannot be verified in this Linux
   environment (the reason, stated as the item requires): the
   file was unguarded POSIX (fork/execl) and could not compile
   under MSVC at all. Now: `SYS_BOOT_UNAVAILABLE` under
   `_WIN32`, POSIX-only includes and the fork/wait block guarded,
   and the agent maps it to the protocol error
   **`core_unavailable`**, message naming x86_64sys / PHI SHUTTLE
   as Linux-only in this build. Plus **`build-windows.cmd`** at
   the package root: the MinGW build as one command, blink
   objects per-file exactly as the Makefile builds them. The
   README's scope note was updated to match (refusal, not
   "unverified"). The Windows build itself was **not run** —
   stated plainly.
2. **Verify script — `checks/verify_package.py`.** One run:
   diagnose (9 stages, live), an agent session
   (boot/run/snapshot/restore/state), W1 byte-identity, Linux 4M
   byte-identity (one run call), and the platform cores item (on
   Linux the Shuttle boots and LMTEST is byte-identical; on
   Windows the core_unavailable refusal is the expected pass).
   **Run here: 5/5 items passed, exit 0.** (First version asserted
   pre-boot diagnose on an empty store — diagnose honestly
   reports NO_IMAGE there; the item was corrected to the live
   form. The script's own defect, fixed in the open.)
3. **One-shot agent mode.** `field-vm agent --once '<json>'` —
   one command in, one response out, process exits; the pipe form
   (no argument or `-`) reads one line from stdin. Verified:
   diagnose by argument, disasm by pipe, and a full
   boot+run+state via one `batch` — the last of which exposed
   Defect 4 (§6), fixed and re-verified. Documented in the manual
   §2 and on the DRIVE CARD.
4. **Console input for x86_64sys.** New agent commands
   `console_input` (stage keystrokes: `"data"` or `"data_hex"`)
   and `console_read` (the persistent console log, by offset).
   At a run with staged input, COM1 attaches to a socket-server
   the session connects to; the staged bytes are delivered to the
   guest's serial port and the transcript streams back over the
   same socket; the run response reports `input_delivered`.
   **LMTEST cannot accept input — source-proven** (its kernel's
   only `inb` is from the line-status register 0x3FD, polling to
   *send*; it never reads the receive buffer). Verification,
   three layers: the transport (converted Bochs, COM1
   socket-server: the full 132 B LMTEST transcript received over
   TCP byte-identical, junk input sent first and ignored);
   guest consumption (a hand-written 16-bit echo boot sector
   echoed `FIELDVM-ECHO-42` back verbatim over the socket — its
   source is preserved at `checks/echo_boot_sector.S`);
   through the agent (stage 34 bytes → run → transcript still
   byte-identical, `input_delivered`=34; console_read offsets
   reassemble the transcript; both commands refuse by name on
   the riscv core). One design fact surfaced while building it:
   the `uart_hex` response field **drains on read** (pre-existing
   semantics) — console_read therefore serves a persistent
   console log the session keeps since boot. The LMTEST limit is
   stated plainly in the manual.
5. **Real-ISO boot example.** Documented in the manual §5: the
   bochsrc cdrom configuration, 2048 MB (the class's RAM scale,
   against the session's 32 MB test default), and the expected
   first console bytes (BIOS banner on the display, `Booting
   from DVD/CD...`, serial silent until an OS writes to COM1).
   Labelled **UNVERIFIED** in exact words — no ISO was booted
   here; LMTEST proves the class.
6. **FV-1.** Claim CONFIRMED (shim_windows.c had no
   _setmode/_O_BINARY at all). Implemented as
   `plat_binary_stdio()` across the shim surface: declared in
   platform_shim.h, the Windows shim sets stdout **and** stderr
   to _O_BINARY under `_WIN32`, the POSIX shim is a no-op, and
   main() calls it before dispatch. (Byte-exact transcripts are
   the point: Windows text mode would double every CRLF.)
7. **DRIVE-CARD.md** at the package root: the exact agent
   command per core (boot/run/state/snapshot/diagnose/halt), the
   Shuttle console pair, the one-shot batch form, the GUI launch
   line (`python3 gui/field_loom_gui.py`), and the
   fresh-store-per-run rule. The README's document list now names
   AGENT-MANUAL.md, DRIVE-CARD.md, and build-windows.cmd.

After Part 4: the manual was updated throughout (17 commands,
console pair, --once, the ISO example, the verify script, the
corrected partition claim), and the battery was re-run at the
final state: **57/57** (§4).

---

## 10. PART 3 — THE JUDGEMENT

Written last, over the final state, judging the check and the
fixes together. The questions, answered with evidence:

**Was every part actually exercised, or claimed on documents?**
Exercised, in this session: all 15 original protocol commands
(S0–S6) and both new ones (§9 item 4); every command again
against live guests (S7, 31/31); the machine directly (front-end
equivalence on both implementations, layer hashes, constitution
dispatch counted at 356, direct-form dynamics, cross-implementation
store agreement, direct Bochs runs); the GUI through its own
methods (10/10); the battery twice at two tree states (57/57
both). **Not exercised, named:** pixel-level GUI capture
(python-xlib absent — the rebuild's VISION-REVIEW stands, and
this check does not claim it); the full 11719×1024 post-fix
partition run (killed at ~110 min; invariance proven at 4M/1M —
Defect 2 states the boundary); the Windows build (by
construction + the refusal path, not run — §9 item 1); a real
ISO (documented UNVERIFIED — §9 item 5).

**Are the PASS marks backed by runs made in this session?**
Yes — every PASS above traces to a run in this session with its
numbers quoted (hashes, byte counts, cycles, page counts). Two
PASSes rest on thinner ice and are flagged where they stand: the
pre-fix partition divergence rests on one complete 11719×1024
run plus the 4×1M timestamp evidence (§7 item 4), and X1's
benign role in Defect 1 is stated as the unproven part of that
defect's mechanism.

**Does the manual match the code?** The manual was spot-verified
against the source (agent.c, memtool.c, sys_session.c,
INTEGRATION.md), not against this report — and the spot-check
caught four errors in the manual's own first draft, all fixed:
memtool's argument order (store first, then op — and `gate`
takes a step argument), the converted Bochs path
(`build/bochs-sys/bochs`), the staging directory's real name
(`<store>.sys-stage`), and the Mint attach points (INTEGRATION's
three, not an invented `field_kernel_*` contract). The §3
partition claim was rewritten to its verified form. A manual
that needed four corrections is evidence the spot-check was
real; it is also evidence the first draft leaned on memory of
the tree in places — the remaining risk is in passages the
spot-check did not touch (the §1 machine description was
verified at Part 2 time against the same sources).

**Where was the check itself weak?** §7 lists its defects: two
wrong first runs (S3 disasm placement; VM-direct bochsrc/CWD/
dump-path errors), one mis-specified verify-script item, and the
lost runs. Coverage gaps that stand: the x86_64 live sweep
writes only its guest's stack page (one writable target, by
necessity); the Shuttle's live window is by construction
pre-run; no soak/long-session test was run (the daemon's
multi-boot path is exactly where Defect 1 hid, and it is now
covered by re-verification sequences, but not by a battery check
— **recommended follow-up: add a same-daemon X2→X1→X2 battery
check so Defect 1's class cannot return silently**).

**Verdict: the check STANDS WITH NAMED WEAKNESSES.** The
weaknesses: the uncompleted 12M partition run, the absent
pixel-level GUI capture, the unrun Windows build, and the
manual's spot-check coverage being partial rather than total.
None of them is a part claimed as exercised that was not; each
is named at its exact boundary. On the question Chris posed —
defects or no defects — the receipts say: **three defects in
the shipped tree (daemon crash on repeated x86_64 boots,
partition-dependent guest clock, diagnose misreporting
non-RISC-V sessions) and a fourth in the protocol's batch
dispatch, all four reproduced, fixed in this run, and
re-verified live; at the final state, every exercised part
passes and the battery is 57/57.** The clean statement the brief
allows — "no defects found in the parts exercised" — is true
only of the final state, and this report declines to say it
about the tree as shipped, because it would not be true.

---

*Deliverables: this report; `AGENT-MANUAL.md` (the operator's
manual, machine + harness); `DRIVE-CARD.md`;
`build-windows.cmd`; `checks/verify_package.py`; fixes in
`field-vm/src/blink/fieldvm_glue.c`, `field-vm/src/agent.c`,
`field-vm/src/diagnose.c` + `diagnose.h`,
`field-vm/src/syscore/sys_session.c` + `.h`,
`field-vm/src/disasm.c`, `field-vm/src/shim_windows.c` +
`shim_posix.c` + `platform_shim.h`, `field-vm/src/main.c`;
README scope and document-list updates. The delivered
2026-12-08 zip no longer matches this tree (fixes + Part 4);
re-zipping is the parent's call.*
