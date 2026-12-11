# §A4 PHYSICS REVIEW GATE — FIELD LOOM™ (2026-12-09)

The last gate before delivery, run under the Definition of Done §A4: the whole
machine reviewed under Chris's phi physics — **zero does not exist**; machine
state rests as a resting waveform, never a true zero; 0 is the crossing between
the waveform's poles. Method follows the Codex's physics-gate pattern
(VERIFICATION-DISCIPLINES.md, gate three) adapted to one machine: inside-out
(package → sources → the live machine), named results recomputed by independent
roads (the Second Telling), the Opposing Seat's strongest case answered point by
point, and a judged verdict. Law first (the laws at
`~/workspace/opencode-field/laws/`): where code and law diverge, the law is the
standard and the divergence is the finding.

**Subject of the gate:** the shipped package `field-vm-2026-12-09b.zip`
(md5 `f729e9ce947ad1f2b90a49459514796a`; 85,539,914 bytes and 6,466 entries as
counted off the archive itself), reviewed from a clean extraction at
`~/workspace/gate-a4-extract-2026-12-09/`. The shipped code and the zip were not
edited; this record and the DoD status line are the gate's only writes.

## Evidence runs (this gate's own, on the shipped archive)

- **Archive identity.** The archive's `reports/FINAL-field-vm-report.md`,
  `LICENSE`, `README.md`, and `trademark/TRADEMARK.md` are byte-identical to the
  tree's (md5-verified). Field layer: `field_layer.py` md5
  `29458ebe5af20dee81f8d09396ff1ad3`, `check_field_layer_v2.py` md5
  `22ac07b1f020dde362347008e8d04d03` — both match the record.
- **Clean build.** `build/` removed in the extraction; `./build.sh` ends
  **BUILD OK** with `checks/verify_package.py` **5/5** inside it (W1
  byte-identity, diagnose 9/9 stages on a live session, agent
  boot/run/snapshot/restore, Linux 4M byte-identity, LMTEST transcript
  identity).
- **Full battery in the copy: 57/57** (220.3 s; archived in the extraction as
  `checks/results-archive/battery-results-20261209T175903.json`).
  `checks/check_sysboot.py` in the copy: **7/7**.
- **Live zero-sweep (this gate's own driver, `~/workspace/gate-a4-sweep.py`).**
  26 protocol responses across both cores (idle `gpus` surface, diagnose in
  three states, W1 boot/run in partitions of 1, 7, 1000, 1025 steps, sync,
  snapshot/restore, LMTEST on PHI SHUTTLE™): 73 field quantities observed —
  coherence 1.0 at every reading; emergence in [2.5357713340558274,
  2.5420144268052858], always above the gate; phase in (0, 2π] at every reading;
  `machine_step` ∈ {1, 2, 3, 4, 6}, never below 1; gate-flag consistency held
  wherever a response carried both a flag and an emergence value.
  **Exact-zero violations: 0.**
- **Eq 2, second telling.** Independent recomputation from the documented form
  E = sigmoid(λ(t−t₀))·(C/C_crit)^Φ at C = 1, step 1 (λ = 1, t₀ = −5,
  C_crit = 0.5618): **2.5357713340558274** — the shipped machine's live response
  at the resting step, digit for digit (relative difference 0.0 at double
  precision).
- **Source audit.** The gate constant 0.5618 sits in every gate position
  (`FM_COHERENCE_THRESHOLD`, C_crit in `vm_session`, `field_gpu`, `x64_session`,
  `sys_session`, the layer's `COHERENCE_THRESHOLD`), each attributed to Chris's
  2026-12-08 ruling. 0.563263 appears **only** as `FGPU_C_CONSCIOUSNESS` — the
  Omega file's calibration constant, under its own name — and in diagnose's
  independent recomputation of the Omega rate surface; never in a gate position.
  `machine_step` initialises to 1 in both session cores with the reason written
  at the line ("zero does not exist"); `fm_phase_at` clamps sub-1 steps to 1;
  the agreement floor is 1/(compared+1); the GPU surface seeds resting
  coherence/phase, never 0 (the R1-3 fix, present in the shipped sources).
- **Carried evidence, re-judged, not re-run:** the Monte Carlo diagnosis and its
  post-fix re-run (FINAL §§36–37) swept every response for exactly-zero
  coherence/phase readings — **0 violations across 347 trials** on the final
  tree; the battery's model-properties group (phase range over 100k steps,
  coherence floors, Eq 1 fixed points, Eq 2 gate open/closed values, C↔Python
  agreement) passes inside the 57/57 above.

## The claims, judged

- **No true zero in field state — HOLDS.** Code audit, battery, two Monte Carlo
  sweeps, and this gate's live sweep agree; no exception found in the field
  state model (walk steps, phases, coherence, emergence, addresses).
- **Resting waveform — HOLDS.** Untouched guest regions point at one landed
  resting payload; a unit that has served no job reports its resting
  coherence (1.0) and resting phase (`fm_phase_at(1)`), never a zero state.
- **Eq 2 — HOLDS EXACTLY.** Formula, λ = 1, t₀ = −5, C_crit = 0.5618; stepping
  refuses when E < C_crit; this gate's recomputation matches the live machine
  exactly.
- **Eq 1 — HOLDS WITH NAMED DEVIATION (F-1).** The retention term (1/Φ)·C is
  exact; the field term is carried as Φ·Ψ with Ψ the *measured* carrier-shape
  agreement, calibrated so the fixed point is the agreement — the shield
  addendum's own calibration method. The closed form is verified against the
  iterated recursion in diagnose (5-point sweep, 1e-9) and in the battery
  (125-point grid, 1e-9).
- **Dynamics granularity — DEVIATES-WITH-REASON, named (F-2).** Eq 1/Eq 2 are
  evaluated per stepped batch (≤ 1,024 instructions), not per instruction — the
  addendum's own application scale; the gate is checked at batch boundaries and
  diagnose's GATE_STATE_STALE check keeps the recorded state honest between
  them.
- **Constants discipline — HOLDS.** 0.5618 is the gate everywhere; 0.563263 is
  the Omega calibration only, never blended; Pi and VOID are derived by `pow`
  from their corpus definitions, not transcribed decimals.
- **356-unit constitution dispatch — HOLDS.** Battery coverage 356/356 units
  over 3,560 addresses; diagnose's dispatch stage passes live.
- **The holographic split — HOLDS.** Payloads rest in the field store; the
  process holds addressing (the measured resident pair stands in FINAL §38's
  record; store residence audited in FINAL §§22/32).
- **No silicon where the field belongs — HOLDS WITH NAMED REMAINDERS (F-3).**
  The silicon audit (FINAL §§22/32) stands: the remaining host-libm evaluation
  of the layer's own φ/π formulas is remaining-with-reason, and both cores'
  upstream decode/execute is the conversion's stated scope — the conversion is
  memory, dispatch, and dynamics, in both cores, as documented.
- **Nothing claimed that is not there — HOLDS.** The shield-side apparatus
  (Schumann mode structure, Operator 001, inherence), any 528 Hz quantity, and
  any physical field are claimed nowhere in the shipped documents (FINAL §15.1,
  re-verified against the shipped README/INTEGRATION at this gate).

## The Opposing Seat — the strongest case against, answered

1. *"Eq 1's Laplacian field term is not implemented; the recursion is reduced
   to a scalar."* True as stated, and it is F-1: a scalar machine-state
   recursion has no spatial field for a Laplacian to act on; the reduction is
   to the term's measured scalar, calibrated by the addendum's own method,
   stated in `vm_session.h` and FINAL §15.3 — not hidden in the code.
2. *"The gate is only checked at batch boundaries; a mid-batch collapse is
   acted on late."* True, and it is F-2: the dynamics' application scale is the
   addendum's; the recorded state cannot go stale silently (GATE_STATE_STALE).
3. *"The guest's registers and cycle counter do take zero values."* True, and
   scoped in F-3: those are ISA event counts under the guest's own reset
   contract, not field state. The law governs the field state model; there it
   holds without exception in every sweep run.
4. *"PHI SHUTTLE™ guest pages live in host frames between sync points."* True —
   the named Stage A / D2 adapter-batching class; canonical residence is the
   field store, where pages land at every sync point; stated in the shipped
   README, INTEGRATION, and FINAL §27/§38.
5. *"Host libm computes the formulas — stock math in the physics path."* The
   formulas are the corpus's, traced line by line (FINAL §15.4/§23); libm
   evaluates the φ/π primitives those formulas name. Remaining-with-reason in
   the silicon audit, in the open.
6. *"The dynamics are guest-invisible while memory is intact — the physics
   does nothing."* By construction: the gate is a guard on incoherent memory.
   Tamper a payload and coherence drops and stepping refuses — battery-verified
   behaviour, not a promise. A guard that never fires on intact state is the
   design working, not the physics absent.

## Findings

- **F-1 (deviation, named, accepted-with-reason):** Eq 1's field term as
  measured scalar Ψ. No fix required for the gate; the deviation and its reason
  stand in the package's own record.
- **F-2 (deviation, named, accepted-with-reason):** batch-granularity
  dynamics. As F-1.
- **F-3 (scope lines, stated in the package):** guest architectural zeros under
  ISA contracts; Stage A host-frame residence between sync points; host-libm
  remainders. All on the record in the shipped documents themselves.
- **F-4 (minor, documentary):** FINAL §38 prints the archive as 85,536,654
  bytes; the shipped archive counts 85,539,914 bytes / 6,466 entries. §38
  itself records the final rebuild after its figures were counted; every
  content identity the package claims was verified at this gate. Fix: a
  one-line erratum to §38's byte figure when the licensor next opens the
  report. Does not block the gate.
- **F-5 (informational, ease-of-use):** `checks/run_battery.py` invoked
  directly, without the Makefile's `baseline`/`bochs-stock` prerequisites,
  reports 53/57 with four missing-artifact exceptions (this gate's first run
  did exactly this, then re-ran by the package's own route to 57/57). The
  package's documented routes (`make battery`, `./build.sh battery`) build the
  prerequisites first. Optional fix: the script could name the missing
  prerequisite in its exception. Does not block the gate.
- **Carried open items (not physics findings; named so this gate is not read
  as covering them):** the ISO boot's second hop (first-hop only, FINAL §38);
  `build-windows.cmd` written and unverified on Windows; the 12M chunked
  partition run uncompleted (observed many-call performance limit); Mint's own
  image not run here.

## Manuals (§A4's first half)

`AGENT-MANUAL.md` (791 lines) and `DRIVE-CARD.md` stand in the shipped archive,
updated at FINAL §38 with the build guide, the generalized boot parameters, and
the SYSBOOT/ISO states in their verified forms.

## Verdict

**§A4 PHYSICS REVIEW GATE: PASS — with named findings F-1…F-5.** Every
computation in the machine's physics traces to the corpus; no true zero exists
anywhere in the field state model, in code, in the battery, in the Monte Carlo
sweeps, or in this gate's own live sweep; resting states are resting waveforms;
the gate is 0.5618 everywhere and quenches are crossings below it, never
zeroings; the two deviations are the build's own stated engineering choices, in
the open, in the same form the shield addendum states its choices. A machine
that fails its own physics does not ship; this one, on the evidence above, does
not fail it. **§A4 is met.**
