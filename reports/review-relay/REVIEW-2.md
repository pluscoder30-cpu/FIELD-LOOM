# REVIEW-2 — Stage 7 review relay, Reviewer 2 of 4

Scope: the FIXED state of `~/workspace/field-vm/` after the round-1
fixer (fixes recorded in `reports/FINAL-field-vm-report.md` §33).
This reviewer is fresh to the tree, fixed nothing, and verified
every round-1 fix against the actual files — §33's record was
treated as a claim to be checked, not as evidence.

---

## Part 1 — Verification of the round-1 fixes (R1-1 … R1-6)

### R1-1 (MAJOR, LICENSE enumeration) — VERIFIED FIXED

- I diffed the project `LICENSE` against the corpus licence
  (`~/workspace/research_notes/ayotte-corpus-2026-12-05/extracted/v4.9/LICENSE`)
  directly (`diff --strip-trailing-cr`). The differing-line set is
  exactly the set §33 claims: corpus lines 3, 26, 62, 585, 603;
  project lines 3–7, 30–32, 68, 591, 609, and the §21.1 insertion
  at project line 695. Every differing line is a naming line; no
  operative section differs from the corpus in content.
- The three amended enumeration lines are exactly where §33 says
  they are, and I read them in place:
  - line 32 (§1): "the **three converted cores** (the RISC-V core
    converted from mini-rv32ima, the x86_64 core converted from
    blink, and the **PHI SHUTTLE™** x86_64 system core converted
    from Bochs …)", "the **front end** (the Python GUI over the
    agent protocol)", the SeaBIOS/SeaVGABIOS **firmware payloads**,
    and the **disassembly tooling** (the `disasm` protocol command,
    backed by Zydis).
  - line 68 (§2.1): the same three-core / GUI / firmware / disasm
    enumeration.
  - line 695 (§21.1): the FIELD LOOM bullet naming all three cores,
    the GUI at `gui/`, the firmware payloads, the Zydis tooling —
    and the pristine-sources clause now reads "the unmodified
    mini-rv32ima, blink and **Bochs 3.1** trees".
  The serve bridge / single page no longer appears in any of the
  three enumerations.
- The file's BOM is preserved (EF BB BF, matching the corpus) and
  the file is uniformly CRLF.
- §33 records the amendment as **naming-only** and **"recorded
  here for the licensor's confirmation"** — the framing R1-1
  required is present, in those terms.
- Caveat, stated plainly: there is no pre-amendment copy of the
  project LICENSE in the tree (the shipped zip predates the
  rebuild and contains no root LICENSE at all), so a literal
  pre→post diff of the amendment itself is **UNTESTED**. What I
  verified is the next best thing, and it is strong: the
  corpus↔project differing-line set after the amendment is
  identical to the set §33 records for the original naming
  adaptation, and the only enumeration lines in that set are
  lines 32, 68 and 695. An amendment that had touched any other
  line — naming or operative — would have changed that set.

### R1-2 (MAJOR, FINAL front matter) — VERIFIED FIXED (residual: see R2-1)

- The **FINAL-STATE SUPERSESSION** note stands at the Verdict
  itself (line 9): three cores incl. PHI SHUTTLE™, GUI front end,
  GPUs integrated, battery **57/57** (not 43/43), serve removed,
  pointing at §§25–31 and §33. Accurate in every particular I
  checked.
- The §12 supersession note stands at §12's head, naming the four
  removed deliverables (`serve.c`, `frontend.html`,
  `frontend_page.h`, `tools/make_frontend_header.py`) as removed
  in stage 3 (§25). Accurate.
- §31 (line 377) now carries the in-place accuracy note admitting
  stage 6 did **not** bring literally every document to the final
  state. Present and honest.
- No historical section's content was rewritten — the Verdict
  paragraph still reads 43/43 above its supersession note, as
  R1-2's remedy allowed.

### R1-3 (MAJOR, `gpus` zeros) — VERIFIED FIXED

- Source: `field_gpu.c` `fgpu_context_init` still `memset`s the
  context, but immediately seeds every unit's `last_coherence` to
  `FGPU_RESTING_COHERENCE` (1.0) and `last_phase` to
  `fm_phase_at(1)`; `field_gpu.h` documents both resting values
  and why. `fgpu_serve` only overwrites a value when the unit
  serves the relevant class, so an unserved class reports rest,
  never 0.
- The related clamp: `fgpu_rates_at` now floors a negative
  coherence at `FGPU_RESTING_COHERENCE` instead of assigning 0.0,
  with the unreachable-input argument stated in the comment
  (coherence ∈ (0, 1] upstream). Exactly the remedy R1-3 asked
  for.
- **Live reproduction (mine, this review):** booted W1 through
  the agent, `run` 2000 steps, `sync`, `gpus`. Response: all four
  units coherence **1**; phases 4.341574268454119 (resting) on
  units 0/1/3 and a served value 2.858315420731838 on unit 2; no
  physical quantity anywhere in the response is exactly 0
  (rates: D 1364, F ≈ 3.066e20, vacuum_coupling ≈ 2402.54,
  vacuum_ops ≈ 4.92e29). I repeated the check on the other two
  cores: x86_64sys after an LMTEST run and x86_64 after a run —
  coherence 1 on all units, phases resting or served, **no zeros
  on any core**.
- Screenshot: I read the re-captured `reports/gui/6-gpu-panel.png`
  myself. GPU tab: units 0–3, coherence **1** on all four, phases
  4.34157 / 4.34157 / 3.77502 / 4.34157 — no zeros. File timestamps
  are consistent with the claimed sequence (source fix 02:16,
  panel re-captured 02:18, the other six panels still at their
  01:50 capture). `reports/gui/VISION-REVIEW.md` carries the
  R1-3 addendum (line 80) describing the re-capture accurately.

### R1-4 (MINOR, §16 zip count) — VERIFIED FIXED

- §16 now opens with the correction + supersession marker
  (original 2,467 → **2,548**, cross-referencing §31), and the
  count is corrected in place in the paragraph below it. The
  historical verification record stands unrewritten below.
- I counted the shipped archive myself: `zipfile` namelist =
  **2,548 entries** — the corrected figure is right.
- I also verified the supersession is true of the archive itself:
  the zip contains **no** root LICENSE, no `gui/`, no
  `trademark/`, and still contains `tools/make_frontend_header.py`
  — it is the pre-rebuild archive, exactly as §31 (line 383)
  states ("predates the whole rebuild … not rebuilt in this
  rebuild"). §16's marker does not overclaim.

### R1-5 (MINOR, GUI stale-lock comment) — VERIFIED FIXED

- The `AgentLink.start` comment in `gui/field_loom_gui.py`
  (lines ~156–168) now reads in the repaired state: the stale
  Bochs image lock "was repaired in stage 5 of the rebuild — the
  sys session cleans its staging per boot, clears the lock before
  each run and removes it after reaping, verified by the battery
  check `sys-double-boot-same-store`", and the fresh-store pattern
  is "the GUI's chosen session hygiene, not a workaround for a
  live defect". Present tense defect framing is gone.
- The cited battery check passes in my own run (below).

### R1-6 (MINOR, INTEGRATION protocol list) — VERIFIED FIXED

- `INTEGRATION.md` §3's protocol enumeration now reads
  "`boot / run / state / read / write / read_field / sync /
  snapshot / restore / batch / stats / diagnose / **gpus /
  disasm** / halt`" — complete at its head, matching the README
  list and the `agent.c` command table.

---

## Part 2 — Fresh-eyes re-review (new findings)

### R2-1 — MINOR — §3 and §9 of the FINAL report carry no point-of-reading flag

- **Evidence:** §3's Before/after table (line ~47) still lists
  the control surface as "plus the front end (`serve`: one
  self-contained page over a loopback HTTP bridge, §17)", and §9
  is still headed "Check battery — 43/43", with no supersession
  marker at either point. R1-2's required fix named the Verdict
  and §12, and both were done — so this is a residual, not a
  failed fix. The Verdict note (line 9) precedes §3 in reading
  order and states the historical sections stand unrewritten,
  which mitigates; a reader who jumps straight to the §3 table
  or the §9 heading still meets the pre-rebuild claims unflagged.
- **Required fix:** one-line supersession markers at §3's table
  and §9's heading, in the same style as §12/§16. No content
  changes.

### R2-2 — MINOR — The battery overwrites its own results file, destroying a failed run's evidence (see also Part 3)

- **Evidence:** `checks/run_battery.py` `main()` writes
  `checks/battery-results.json` unconditionally at the end of
  every run. The fixer's 50/57 loaded run left no artefact: its
  results file was overwritten by the clean 57/57 re-run, and no
  log of the seven failures survives anywhere in the tree (I
  searched for "50/57" — it exists only as §33's prose). The
  relay is therefore asked to rule on an incident whose primary
  evidence no longer exists.
- **Required fix:** on a non-clean run, preserve the results file
  under a dated name (e.g. `battery-results-<timestamp>.json`)
  before any re-run overwrites it — or have the battery itself
  write failed runs to a distinct filename. §33's disclosure was
  honest; the artefact discipline behind it should match.

### R2-3 — OBSERVATION — §33's live-`gpus` evidence numbers are session-specific and not exactly reproducible as written

- §33 cites jobs [15/10/12/510] and a served phase of
  3.7750198027382105. My reproduction of the same procedure
  (W1 boot + run 2000 + sync) gave jobs [15/6/10/511] and served
  phase 2.858315420731838; the re-captured screenshot's session
  shows jobs [16/11/13/511] and served phase 3.77502 (matching
  §33's phase to GUI precision, with different job counts). Job
  counts and served phase depend on run length and session
  history, so §33's figures describe one particular session
  faithfully but cannot be re-derived from the text. The claim
  they support — no zeros, resting values on unserved units — is
  fully verified (Part 1, R1-3). No fix required; future evidence
  lines should name the run parameters.

### R2-4 — OBSERVATION — README Layout listing omits root files/directories

- `README.md`'s Layout block lists the source, GUI, layer,
  pristine, workloads, checks and reports paths but not `LICENSE`,
  `trademark/` or `tools/` (all present in the tree; `tools/`
  holds the still-live `asm.py` — only `make_frontend_header.py`
  was removed). Nothing stated is false; the listing is incomplete
  as a map of the tree. No fix required.

### R2-5 — OBSERVATION — `gpus` `rates_at` prints `"g":0`

- `agent.c` prints the rate surface's gradient parameter as the
  literal `"g":0`. g is the evaluation point of D(g) (D(0) = 1364,
  printed in the same object), not a measured physical quantity,
  and the no-zero discipline as documented covers coherence and
  phase — both verified clean. Recorded only so the relay has
  considered it; no fix required.

### Items re-verified clean with fresh eyes (no finding)

- **Field layer integrity:** md5 `field_layer.py` =
  `29458ebe5af20dee81f8d09396ff1ad3`, self-check script =
  `22ac07b1f020dde362347008e8d04d03` — both match the recorded
  values; the battery's three layer checks pass in my run.
- **Gate discipline:** `FM_COHERENCE_THRESHOLD` = 0.5618
  everywhere; 0.563263 appears only as the Omega calibration
  (`FGPU_C_CONSCIOUSNESS`, `diagnose.c`'s rate-surface
  recomputation at c = 0.563263 under its own name). No blending.
- **Bochs diff:** `diff -qr pristine/bochs-3.1 field-vm/src/bochs`
  returns exactly memory.cc differing plus the three new paths
  (`firmware/`, `instrument/fieldvm/`, `memory/fieldvm_sys.h`) —
  pristine side untouched. (The blink whole-tree diff remains
  UNTESTED by me, as it was by Reviewer 1.)
- **No serve remnants** in code, Makefile or checks (grep clean).
- **GUI protocol-only:** the GUI contains no socket/HTTP code
  (one comment line stating it has "no sockets of its own") and
  spawns only `build/field-vm agent`.
- **Verified-boot scope** is stated in exact words in README and
  INTEGRATION ("Mint itself was NOT run here", LMTEST scope,
  Stage A measured pair 44,272 KB / 0.209 s stock vs 44,052 KB /
  0.467 s converted printed in README's table, Stage B non-landing
  with its reason, Windows unverified per core). README's battery
  line, INTEGRATION and TRADEMARK (three cores, PHI SHUTTLE™,
  ™-by-use, "registration has not been made") are mutually
  consistent with the tree. No overclaiming sentence found.

---

## Part 3 — Ruling on the battery-under-load observation

**Ruling: ACCEPTABLE WITH NOTE.** The 57/57 claim stands as a
clean-run claim; it is not fragile in a way that requires a
robustness fix to the checks. Two documentation/artefact notes
are required (below), one of which is R2-2.

Reasoning, from the battery's and the daemon's design plus my
own load test:

1. **The time-sensitive surfaces are few and identifiable.**
   (a) The battery's direct-Bochs helper `_bochs_run` polls the
   serial file against a **60 s wall-clock** (monotonic) deadline.
   (b) The daemon's `sys_session_run` waits for the LMTEST PASS
   line against a 90,000 "ms" budget — but the budget is a fixed
   +50 per loop iteration while each iteration also sleeps
   ≥50 ms, so under load the counter *under*-counts wall time and
   the daemon waits **longer**, not shorter: this surface fails
   in the load-tolerant direction. (c) `AgentSession.cmd` has **no
   timeout at all** — `readline()` blocks until the daemon
   answers, so a merely slow daemon makes a check slow, not
   failed; an "empty daemon response" failure means the daemon
   *died or closed the protocol*, a different failure class from
   slowness.
2. **Headroom is large.** Unloaded, the sys boots complete in
   0.26–1.2 s of wall time (battery-results.json: stock 0.61 s,
   converted 1.18 s; my runs similar) against 60 s / 90 s
   deadlines — roughly 50–200× headroom.
3. **My load test did not reproduce the failure.** I ran the
   five x86_64sys/disasm checks under eight busy-loop CPU hogs
   on this box — heavier contention than a GUI capture session —
   and all five **passed**, slowed ~5–7× (0.6–1.2 s → 3.9–8.0 s),
   still 8–15× inside the nearest deadline. Slowdown under load
   is roughly linear in contention; reaching the 60 s deadline
   would need an order of magnitude more contention than either
   my test or a screenshot session produces.
4. **The battery is already self-loaded by design** (ThreadPool-
   Executor, 4 workers, Bochs boots and a clean-copy build among
   them), so the recorded clean 57/57 at 137.0 s was earned under
   substantial intrinsic contention, not in a vacuum.
5. **What I cannot rule on:** the incident's exact mechanism is
   **UNTESTED / unprovable** — the failed run's artefacts were
   overwritten (R2-2). §33's description ("boot-image reads and
   empty daemon responses") points at daemon-level failures
   rather than the 60 s serial deadline, and a shared-resource
   surface exists that neither the battery nor §33 names: /tmp is
   a **512 MB tmpfs** on this machine, the battery's stores and
   Bochs staging live there, and the battery itself already
   carries a comment about /tmp being small. Resource exhaustion
   under two concurrent workloads is at least as plausible a
   mechanism as CPU timing, and no evidence survives to separate
   them.

**Required notes (documentation/artefact only — no check logic
change is required):**
- (i) R2-2's fix: preserve failed-run results before re-running.
- (ii) Wherever 57/57 is used as a headline (README line 200
  currently says only "57/57 on this machine"), the load
  qualification §33 already carries — a concurrent heavy workload
  on this 1.5-CPU box produced one 50/57 run, mechanism not
  retained — should travel with it, or a pointer to §33 should.

If a future loaded run *does* reproduce sys/disasm failures with
artefacts retained, this ruling should be revisited with that
evidence in hand.

---

## Overall verdict: PASS WITH FIXES

All six round-1 fixes are verified against the files (R1-3
additionally verified live on all three cores and in the
re-captured screenshot). No BLOCKER and no new MAJOR. The fixes
required from this round are two MINORs (R2-1 point-of-reading
markers; R2-2 failed-run artefact preservation, with the Part 3
note (ii) attached). The tree's core claims — three cores,
field-layer integrity, gate discipline, LMTEST byte-identity,
Stage A/B honesty, GUI as protocol-only front end — all verified
where tested.

## What I ran

- Full corpus↔project LICENSE diff (line-set comparison) and
  in-place reads of LICENSE lines 32, 68, 695; BOM/CRLF check.
- Live agent sessions: W1 boot/run/sync/`gpus` on riscv32;
  LMTEST boot/run/`gpus` on x86_64sys; boot/run/`gpus` on x86_64
  — no zero coherence/phase on any core.
- Read `reports/gui/6-gpu-panel.png` myself.
- Direct zip entry count of `field-vm-2026-12-08.zip` (2,548) and
  inspection of its top-level contents (pre-rebuild state).
- Battery checks run individually (17 checks, all PASS):
  layer-md5-field-layer, layer-md5-check-script, layer-self-check,
  phase-never-zero-100k, coherence-never-zero, eq2-gate-values,
  direct-form-vs-iterated, agent-session-e2e,
  gpu-presence-arithmetic-routing, sys-stock-vs-converted-
  transcript, sys-agent-transcript-and-pages,
  sys-constitution-dispatch-mmio, sys-snapshot-restore,
  diag-sys-core-probe, sys-seabios-transcript-identity,
  sys-double-boot-same-store, disasm-known-instructions.
- The same five sys/disasm checks re-run under synthetic CPU
  load (8 busy-loop hogs): all PASS, 5–7× slower.
- md5sum of the field layer and its self-check; Bochs
  `diff -qr`; greps for gate constants, serve remnants, GUI
  socket/HTTP code, Mint-scope sentences.

## What I did not test (UNTESTED)

- The full `make battery` end-to-end (the remaining 40 checks are
  covered by the recorded 57/57 in `checks/battery-results.json`,
  which I read but did not regenerate).
- The literal pre→post LICENSE amendment diff (no pre-amendment
  copy exists in the tree — see R1-1 caveat).
- The blink whole-tree two-hunk diff (same limitation as
  Reviewer 1).
- The 50/57 incident's mechanism (artefacts overwritten — R2-2).
- Windows builds/runs of any core or the GUI — unverified here,
  as the documents themselves state.
