# FIELD LOOM™ — The Monte Carlo Diagnosis (2026-12-09)

Definition of Done §A3: after the hand beta check
(`reports/agent-harness-check-2026-12-08.md`), a randomised
diagnosis over the whole machine — every aspect exercised in
random order, at random points, in random shapes, with seeds
recorded so every run is reproducible. Every error found is
entered on this record as found (seed + reproduction), fixed,
and its neighbourhood re-run. A failure that cannot be fixed is
reported as a failure, plainly, with its evidence. One such
failure stands in this report (MC-F2). The diagnosis claims
exactly the breadth it ran, no more.

Driver: `checks/monte_carlo.py` (self-contained; its own session
class with a per-command watchdog, 180 s). Stores on disk
scratch, daemons spawned with the package root as cwd, per the
beta check's recorded lessons.

## 1. Design

Master seed **20261209**; per-suite seed = master × 1000 +
ord(suite letter); per-trial seeds drawn from the suite stream
and recorded on every evidence line. Eight suites:

- **P — run partitions.** Random chunkings (part counts up to
  64, sizes drawn from a log-uniform/exponential mix, optional
  interleaved `state` calls) against uninterrupted reference
  runs: Linux to 4M steps (40 trials), W1 bare-metal to 100k
  (40), x86_64 X1 and X2 to exit under a 4M budget (24 each),
  plus per-core uart-semantics calibrations and run-after-exit
  probes.
- **S — snapshot/restore at random points**, verified against
  uninterrupted runs: Linux (16; snapshot at 100k–1.5M of 2M,
  two independently randomised continuations must agree in
  output and final state, and the restored state must equal the
  snapshot state), W1 (24; random snapshot point, RAM scribble,
  restore must roll the scribble back and reproduce the state),
  X2 (12), PHI SHUTTLE™ LMTEST (8), and edge probes (8:
  duplicate names, missing names).
- **C — console traffic** on the Shuttle: 20 fuzz trials
  (random printable payloads, random read offsets/lengths,
  reassembly must reproduce the 132-byte transcript) and 18
  edge trials (double staging, empty staging, wrong-core
  refusals).
- **X — cross-core sequences in one daemon**: the named
  **X2→X1→X2 cycle ×8** (the beta check judgement's recommended
  regression, in volume) and 16 random walks of 5–10 boots over
  all three cores plus refused boots, with `diagnose` invoked at
  random points mid-walk.
- **D — diagnose under every session state**: two full tours of
  13 states each (fresh daemon, W1 booted/running/powered-off,
  Linux running and post-restore, X2 booted/running/exited,
  Shuttle booted/exited, post-failed-boot), plus 12
  diagnose-with-image probes.
- **B — batches** random in content and order (30): valid mixes
  including batches that open with `boot` on fresh daemons,
  batches with a failing middle command (the combined result
  must report exactly the commands up to the failure), empty
  batches.
- **O — `--once` and pipe forms** (20) interleaved with the
  persistent form, including malformed input.
- **W — memory fuzz** (20): random aligned writes/reads across
  the W1 guest's RAM with round-trip verification and an intact
  transcript.

**Oracles.** Guest output is compared byte-for-byte against
baselines derived from the tree's own workload baselines (W1
257 B; X1 53 B; X2 67 B; LMTEST 132 B; Linux 2,303 B at 4M).
RISC-V guest state is compared on (pc, cycles, regs, coherence,
emergence, status) — the field substrate's own trajectory
counters (`machine_step`, `phase`) are excluded by design: they
count landings and calls, so they legitimately differ under
different call patterns (calibration evidence §4, item D1).

**Physics invariant sweep.** Every `gpus`, `state`, and `run`
response in every trial was checked: no GPU unit coherence or
phase, and no session coherence, may read exactly 0. Resting
states are resting waveforms; a quench is coherence below the
gate, never a zero. Violations are recorded per trial in the
evidence. **Total across all runs below: 0 violations.**

**Breadth limits, stated.** Partition totals are capped at 4M
steps (≤64 parts): the beta check recorded a many-call
performance limit (a 12M chunked re-run killed at ~110 min),
and this diagnosis does not re-attempt that class — the cap is
a design decision taken from that record, not a silent shrink.
The GUI was not re-exercised (the beta check's 10/10 through its
own methods stands; this is a protocol diagnosis). The Windows
build was not run (unchanged from the beta check).

## 2. The runs

| Run | Breadth | Result | Evidence |
|---|---|---|---|
| Calibration 1 (scale 0.15, all suites) | 74 trials | 54 pass / 20 fail | `checks/results-archive/monte-carlo-calibration1-seed20261209.jsonl` |
| Calibration 2 (scale 0.15, P/S/D/X after fixes) | 43 trials | 39 pass / 4 fail | `…calibration2…` |
| Calibration 3 (scale 0.15, S after oracle fix) | 15 trials | 15 pass | `…calibration3-suiteS…` |
| **Full run (scale 1.0, seed 20261209)** | **347 trials** | **332 pass / 15 fail** | `checks/results-archive/monte-carlo-20261209T065242-seed20261209.jsonl` |
| Neighbourhood re-run (Suite X after MC-F3 fix) | 24 trials | 24 pass | `…suiteX-rerun…` |

Full-run composition: P 133 (Linux partitions 40, W1 partitions
40, X1 24, X2 24, calibrations/probes 5, reference 1) · S 68 ·
C 38 · X 24 · D 14 · B 30 · O 20 · W 20. Duration 375 s.

The 15 full-run failures are exactly two findings: 14 ×
P/linux4m-partition (MC-F2, not fixed — §3.2) and 1 ×
X/random-walk-3 (MC-F3, a driver defect — §3.3).

## 3. Findings

### 3.1 MC-F1 — run calls on a powered-off RISC-V session manufactured guest output — PRODUCT DEFECT, FIXED

**As found** (calibration 1; W1 partition trials and Suite X
walk-1): partitions of the same 100,000-step W1 run accumulated
278–424 bytes against the 257-byte baseline. Reproduction
(fresh store, deterministic): W1 completes in 4,958 cycles; one
10,000-step run returns status `poweroff` and the full 257 B
transcript. **Every further `run` call returned another 21-byte
tail** — `TFIRED=00000001\nDONE\n`, then `TFIRED=00000000\nDONE\n`,
then `TFIRED=0002a383\nDONE\n` — cycles frozen at 4,958, the
value changing per call. A related wart: partition [99999, 1]
reported status `running` (with `powered_off: true` in its own
state fields) after the first call.

**Root cause** (source): `cmd_run` in `field-vm/src/agent.c`
had no terminal-state guard. The front end exits its loop on
POWEROFF and never steps again; the agent kept calling
`vm_session_step` on the powered-off machine, and the core —
which applies the call's elapsed time to the guest timer at
every step call — re-executed the guest's end loop, which
re-printed its tail against the still-advancing timer. The
status wart: the finisher write can land in the same chunk the
budget ends in, exiting the loop by budget with the session
already powered off.

**Fix** (`field-vm/src/agent.c`, `cmd_run` only): if the
session is powered off, a run call answers without stepping —
status `poweroff`, `executed` 0, no new guest output — and
after the loop the status is corrected to `poweroff` whenever
the session flag is set. Both spots carry comments citing this
finding and its measurements. The x86_64 path already refuses
by construction (calibration probes: run-after-exit returns
`exited`, no output).

**Re-verification:** the six partitions [100000], [50000,50000],
[99999,1], [1,99999], [1024×10, 89760], [30000,30000,40000]
each accumulate exactly 257 B with final status `poweroff`, and
an extra post-poweroff run returns executed 0, 0 B, cycles
4,958. In the full run, the W1 partition family passes 40/40
and Suite S's W1 family 24/24. A probe also confirmed the
restore path preserves `powered_off` (snapshot of a
powered-off machine restores powered-off; a run after that
restore is inert).

### 3.2 MC-F2 — the Linux guest's clock trajectory is partition-sensitive at mid-block call boundaries — PRODUCT DEFECT, NOT FIXED, characterised and bounded

**As found** (calibration 1, trial 3; full run: 14 of 40 Linux
partition trials): a randomised partition of the 4M-step Linux
run reaches a different guest clock trajectory than the
single-call reference (cycles 3,956,992). The reproduction is
deterministic — partition
[378334, 22334, 768860, 283803, 1126996, 768555, 459900, 191218]
yields cycles 3,956,466 (Δ −526) on every run, with and without
interleaved `state` calls (state calls are exonerated).
Controls [4000000], [2000000, 2000000], [1025, 3467094, 531881]
and 4×1M all yield exactly 3,956,992.

**Measured extent** (full run, 14/40 trials): endpoint cycle
deltas from −526 to +1,560 against the reference. Three faces
of the one class, each reproduced and inspected:

- endpoint cycles and pc shifted (12 trials);
- endpoint cycles and pc *equal*, only the register file
  differing (regs 5, 7, 29, 30 — guest temporaries) — the guest
  was caught at a different instruction of its idle path at the
  same cycle count (trial 18);
- endpoint state *identical*, only the guest log's embedded
  printk timestamps differing — 14 bytes, ≤45 µs (trial 23;
  e.g. `[0.110592]` vs `[0.110547]`).

In every trial the guest's output was the same 2,303 bytes of
log text; nothing the guest *did* differed — only where its
clock was read.

**Mechanism** (source): `MiniRV32IMAStep`
(`field-vm/src/mini-rv32ima.h`) applies the step call's whole
`elapsedUs` to the timer CSRs at the start of the call and
tests the timer match once per call. `cmd_run`'s 1024-step
grid makes step chunk sizes canonical, but a run call whose
budget ends mid-block creates one extra step-call boundary
inside that block (the tail chunk plus its completion chunk),
so the block's elapsed time lands at the split point instead
of the block's start. A timer deadline falling inside a split
block is therefore delivered at a different instruction. This
is the residual of the beta check's Defect 2 class: the ledger
+ grid fixed the call-pattern dependence for block-aligned
partitions (the beta check's four verified partitions and the
1M-across-1024-calls case still hold exactly), and arbitrary
mid-block splits retain this bounded sensitivity.

**Why it is not fixed here.** The elapsed application lives in
the core's step function, whose per-call semantics are the
same ones the front end drives — the conversion's
byte-equivalence with the front end rests on them. Making the
trajectory bit-exact under arbitrary partitions requires
redefining the core's time application (elapsed per
instruction), a core change that risks the primary equivalence
this whole tree is verified against. Under the fix rule it is
therefore reported as a failure, plainly: **at the stated
breadth, 14 of 40 randomised Linux partitions diverge from the
single-call reference in clock trajectory (never in guest
output text), by at most 1,560 cycles.** The operator manual's
partition claim (§3 of `AGENT-MANUAL.md`) has been corrected
to this measured form, including the working rule: keep call
boundaries on 1,024-instruction multiples for a bit-exact
clock trajectory. The 14 failing trials stand in the full-run
evidence as failures; they are not reclassified.

### 3.3 MC-F3 — the walk judged a pre-boot diagnose by the wrong rule — DRIVER DEFECT, FIXED

**As found** (full run, X/random-walk-3, trial seed 544948383;
deterministic — the suite replays identically from its seed):
`diagnose not ok mid-walk after badboot: boot_image_landing`.
The walk asserted `ok == true` for every mid-walk diagnose.
When the diagnose draw lands after a refused boot *before any
successful boot*, there is no live session and no image, and
diagnose honestly returns the structured NO_IMAGE report
(`ok` false, failing stage `boot_image_landing`) — the same
answer Suite D's fresh-daemon case records and accepts. Walks
whose first diagnose draw landed after a real boot passed.

**Fix** (`checks/monte_carlo.py`): the walk tracks whether a
session has booted and judges a pre-boot diagnose by Suite D's
lenient predicate (structured 9-stage report, failures only in
the NO_IMAGE class {boot_image_landing, first_steps_execution,
console_path}); failure messages now carry the walk's sequence.

**Re-verification:** Suite X re-run at scale 1.0, same seed:
**24/24** (8 named X2→X1→X2 cycles + 16 walks).

### 3.4 Driver corrections recorded during calibration (not product findings)

- **D1 — guest-state oracle.** `machine_step` and `phase` were
  removed from the RISC-V state oracle: a partitioned and a
  single-call 4M run agreed on every guest key and differed
  only in `machine_step` (3908 vs 3910) and `phase` — the
  substrate's own trajectory, which counts landings and calls.
  The beta check's restore comparison used the same guest-key
  set for the same reason.
- **D2 — Suite S/W1 transcript oracle** corrected to
  pre-snapshot output + post-restore continuation (the run
  response's uart drains per call, so a continuation is a tail,
  not the whole transcript).
- **D3 — Suite S/X2 trials** bounded to snapshot points the
  guest reaches still running; when the guest exits during the
  post-snapshot run, restore's `bad_snapshot` refusal (the beta
  check's verified behaviour for an exited machine) is asserted
  as the expected outcome.
- **D4 — Suite D fresh-daemon rule** widened to the three
  NO_IMAGE-class stages calibration actually showed
  (boot_image_landing, first_steps_execution, console_path).
- **D5 — a driver crash** (KeyError in the W1 scribble trial's
  read handling) fixed.
- One calibration observation recorded for completeness: guest
  output is bursty (735 B by 1M steps, nothing further until
  ~3M), so zero-length snapshot continuations in that window
  are correct behaviour, not silence.

## 4. The clean result

At the stated breadth (347 trials, seed 20261209), the machine
is clean **except MC-F2**: every suite passes in full — S 68/68,
C 38/38, D 14/14, B 30/30, O 20/20, W 20/20, X 24/24 after its
neighbourhood re-run, and P everywhere except the 14 Linux
partition trials that carry MC-F2 — once MC-F1 (the only other
product defect found) was fixed in source and its neighbourhood
re-run. The physics invariant sweep recorded **0 exact-zero
violations** in every response checked across all runs.

## 5. Final battery state of the tree

The tree this report leaves carries: the MC-F1 fix in
`field-vm/src/agent.c`, the driver and its corrections in
`checks/monte_carlo.py`, and the corrected partition claim in
`AGENT-MANUAL.md`. The battery was run alone on that final
tree: **57/57 checks passed** (180.2 s; archived
`checks/results-archive/battery-results-20261209T070753.json`).

## 6. Reproduction

```
python3 checks/monte_carlo.py --seed 20261209 --scale 1.0
python3 checks/monte_carlo.py --seed 20261209 --scale 1.0 --suites X   # MC-F3 neighbourhood
python3 checks/run_battery.py
```

MC-F2's minimal reproduction is the partition in §3.2 run
against `workloads/Image` in any agent session, compared with
the single-call 4M run. MC-F1's pre-fix reproduction is
recorded in §3.1 (the tree no longer exhibits it).
