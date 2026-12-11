# REVIEW-3 — Stage 7 review relay, Reviewer 3 of 4

Scope: the CURRENT state of `~/workspace/field-vm/` after both fix
rounds (round-1 fixes and round-2 fixes, both recorded in
`reports/FINAL-field-vm-report.md` §33). This reviewer is fresh to
the tree, fixed nothing, and treated §33, REVIEW-1 and REVIEW-2 as
claims to be checked against the files, the archives and live runs —
not as evidence. Reviewer 4 (the judge) follows; there is no fixer
after this review, so defects and observations are distinguished
precisely below.

---

## Part 1 — Verification of the round-2 fixes

### R2-1 — §3 / §9 supersession markers — VERIFIED

- §3: the marker stands at line 39, immediately under the
  "## 3. Before / after" heading and before the table whose
  control-surface row lists the `serve` front end. It reads, in
  substance: the table is the conversion round's record as written;
  `serve` was removed in stage 3 (§25); the front end at the final
  state is the Python GUI (§29); see the Verdict's FINAL-STATE
  SUPERSESSION note and §33; the table itself stands unrewritten.
- §9: the marker stands at line 106, immediately under the
  "## 9. Check battery — 43/43" heading. It reads, in substance:
  the heading and text are the conversion round's record (43/43,
  including the since-removed serve front-end checks); the battery
  at the final state stands at 57/57 (§§25–31); see the Verdict
  note and §33; the section itself stands unrewritten.
- Accuracy: every particular in both markers checks out against
  the tree (§25 records the removal; §29 the GUI; the battery is
  57 checks — see Part 3, my own full run). Historical content
  unrewritten: the §3 table still lists `serve` in its
  control-surface row and §9's body still reads 43/43 below the
  markers, exactly as a marker-only remedy requires. §33's claim
  that the §3 marker stands at line 39 is literally correct.

### R2-2 — Battery results preservation (`checks/run_battery.py`) — VERIFIED

Code read in full (header docstring and `main()`):

- `checks/battery-results.json` is still written on every run,
  with the same payload shape as before (`{name: {"ok", "detail"}}`,
  `json.dump(..., indent=1)`) — byte-compatible for its consumers.
  Verified in fact, not just in code: after the round-2 fixer's
  passing run and again after my own run (Part 3),
  `checks/battery-results.json` is **byte-identical** to that run's
  archive copy (md5 `c8b1959f79916add6e4326a3c0d72ec6` for the
  fixer's 57/57 pair; my run's pair likewise identical).
- Every run is additionally archived to
  `checks/results-archive/battery-results-<timestamp>.json`
  (timestamp format `%Y%m%dT%H%M%S`), with a `-FAILED` suffix when
  `npass != len(CHECKS)`, and a numeric suffix (`-2`, `-3`, …) on a
  same-timestamp collision, so an archive file is never overwritten.
- The archive directory proves the discipline on its first real
  failure, as §33 claims. Both fixer files exist and I read both:
  - `battery-results-20261209T023258-FAILED.json` — 57 entries,
    **41 passing / 16 failing**. Failures are the /tmp-exhaustion
    cascade: `sys-stock-vs-converted-transcript` fails explicitly
    with `OSError: [Errno 28] No space left on device`; the other
    sys checks fail on downstream boot-image/firmware reads
    ("could not read disk image file (or firmware ROM)"), the x64
    checks on boot failures / missing response fields, plus
    `converted-linux-12m-equivalent` (4,647 B DIFFER — a truncated
    run), `execution-rate-measured`, `gpu-presence-arithmetic-routing`
    and `direct-form-vs-iterated`. This proves: a failed run's
    primary evidence now **survives** — the exact artefact whose
    absence made the round-1 50/57 incident unprovable (R2-2's
    whole point).
  - `battery-results-20261209T023525.json` — 57 entries, **57/57
    passing**, written *after* the FAILED file, which still stands
    in the archive untouched. This proves the second half of the
    fix: a later passing re-run does not overwrite the failure.
- My own full battery run (Part 3) added a third archive file
  (`battery-results-20261209T023857.json`, 57/57) and overwrote
  nothing — the mechanism works in a reviewer's hands, not only
  in the fixer's.
- One reporting defect *inside* the preserved evidence is filed
  as R3-1 below; it does not undermine the preservation fix itself.

### README load-qualification note (Reviewer 2, Part 3, note (ii)) — VERIFIED

- Present at the battery headline: `README.md` line 225, in the
  "Verify it yourself" section, immediately after the `make
  battery` block whose first line (line 200) carries the 57/57
  headline.
- Wording: "The 57/57 above was recorded on an unloaded machine.
  One under-load run on this 1.5-CPU box — while a GUI screenshot
  re-capture session was running concurrently — reported 50/57
  with no code change between runs (contention; the mechanism is
  unprovable, as that run's results were not retained); battery
  results are now preserved per run (final report §33, R2-2)."
- Substance matches §33 exactly: unloaded-machine qualification,
  the 50/57 under-load run, no code change, mechanism unprovable
  because that run's results were not retained, and the pointer to
  the R2-2 preservation fix. No overclaim, no understatement.

---

## Part 2 — Final-state sweep (fresh eyes)

### R3-1 — MINOR — `execution-rate-measured`'s detail string claims "outputs identical" unconditionally, including when the check fails

- **Evidence:** `checks/run_battery.py` line 595: the detail is
  built as a literal `… ratio {…}x — converted pays field
  addressing per region crossing; outputs identical` regardless of
  the returned `ok` (which is `out1 == out2 == baseline`). The
  preserved FAILED archive proves the consequence: in
  `battery-results-20261209T023258-FAILED.json` the
  `execution-rate-measured` entry is recorded as **failed** while
  its detail still reads "outputs identical". A reader of that
  archive — the artefact R2-2 exists to preserve — is told the
  opposite of what the check's own verdict says.
- **Scope:** this is a battery *reporting* defect only. It does not
  touch the machine, and on a passing run the sentence is true
  (my run: stock 0.55 s, converted 8.51 s, outputs identical —
  independently confirmed by the three equivalence checks). Every
  neighbouring check I audited phrases its identity claim
  conditionally on `ok` (e.g. the sys transcript check prints
  BYTE-IDENTICAL only `if ok` else DIFFER).
- **Remedy (for the judge/user — no fixer follows this review):**
  make that one detail string conditional on `ok`, as the sys
  check's already is. That is the **only** fix item this review
  leaves open.

### R3-2 — OBSERVATION — §33's summary of the 41/57 run is a simplification of its own preserved evidence

§33 says the first post-change run "reported 41/57 because this
machine's 512 MB /tmp was already 86% full … and the sys/x64 checks
hit 'No space left on device'". The preserved FAILED archive shows
16 failures, not only sys/x64 ones (it also includes the RISC-V
Linux-12M equivalence, execution-rate, GPU and direct-form checks),
and only the sys-stock entry carries the literal Errno 28 string;
the rest carry downstream symptoms (boot failures, truncated
output, missing response fields). The substance — an environmental
/tmp-exhaustion cascade, no code change, clean 57/57 re-run — is
fully supported by the archive and by my own clean run, and §33's
numbers (41/57, both archive filenames, 57 entries each) are exact.
Recorded so the judge reads §33's sentence as a summary, not a
per-check account. No action required.

### R3-3 — OBSERVATION — README Layout listing still omits root entries (R2-4 persists)

The Layout block still does not list `LICENSE`, `trademark/` or
`tools/` as entries (LICENSE and TRADEMARK are named in the
README's head paragraph; `tools/asm.py` exists and is live).
Reviewer 2 already ruled this "nothing stated is false; the
listing is incomplete as a map" with no fix required. It stands
unchanged; recorded for completeness of the final record only.

### R3-4 — OBSERVATION — `gpus` `rates_at` still prints `"g":0`

As ruled at R2-5: `g` is the evaluation point of D(g) (D(0) = 1364,
printed in the same object), not a measured physical quantity, and
the no-zero discipline as documented covers coherence and phase —
both verified clean live by me (Part 3). No action required.

### R3-5 — OBSERVATION — Bochs `memory.cc` diff still carries the one brace-reflow hunk (R1-7 persists)

My own diff: 15 diff lines — 1 include + 4
`fieldvm_sys_mem_touch(...)` calls, plus the write-handler block's
brace reflow around the inserted touch call (`{ return; }`
re-indented). Cosmetic churn beyond the literal "1 include + 4
calls" phrasing, exactly as R1-7 noted. No action required beyond
the standing note.

### Items re-verified clean with fresh eyes (no finding)

- **Field layer integrity — verified by me:** md5
  `field_layer.py` = `29458ebe5af20dee81f8d09396ff1ad3`,
  self-check script = `22ac07b1f020dde362347008e8d04d03` — both
  match the recorded values; the battery's three layer checks pass
  in my run.
- **Gate discipline:** `FM_COHERENCE_THRESHOLD` = 0.5618 in
  `field_memory.h`; all three sessions state the same 0.5618 gate;
  0.563263 appears only under its own name as the Omega
  calibration (`FGPU_C_CONSCIOUSNESS` in `field_gpu.h`, the
  amplifier's corpus constant, and `diagnose.c`'s rate-surface
  recomputation at c = 0.563263). No blending found.
- **No true zeros on user-visible surfaces — verified live by me:**
  a W1 boot + run 2000 + sync through the agent returned `gpus`
  with coherence **1** on all four units; phases 4.341574268454119
  (resting, `fm_phase_at(1)`) on units 0/1/3 and a served
  2.858315420731838 on unit 2; rates D 1364, F ≈ 3.066e20,
  vacuum_coupling ≈ 2402.54, vacuum_ops ≈ 4.92e29 — no physical
  quantity exactly 0 (the sole 0 is R3-4's `g`). Source agrees:
  `fgpu_context_init` seeds `last_coherence` to
  `FGPU_RESTING_COHERENCE` (1.0) and `last_phase` to
  `fm_phase_at(1)`; `fgpu_rates_at` floors a negative coherence at
  the resting value, not 0.0. I also read the re-captured
  `reports/gui/6-gpu-panel.png` myself: coherence 1 on all four
  units, phases 4.34157 / 4.34157 / 3.77502 / 4.34157, jobs
  [16, 11, 13, 511], digest jobs 525 — no zeros.
- **Diagnose — verified live by me:** `diagnose` on the W1 session
  returned ok with all **nine** stages passing in order
  (layer_integrity … field_gpus).
- **Direct-form dynamics intact:** `fgpu_eq1_at` is the closed
  form `A + (C_anchor − A)·(1/φ)^k` with the never-zero floor
  `1/(k+2)`; the battery's `direct-form-vs-iterated` check (live
  Eq 2/phase at 1e-12, in-product 5-point Eq 1 sweep, 125-point
  Python grid at 1e-9) passes in my run. All three sessions start
  `machine_step` at 1 (`vm_session.c:231`, `x64_session.c:156`,
  `sys_session.c:216` — the sys line verified by grep this round).
- **Licence diff discipline — re-diffed by me:** corpus ↔ project
  `diff --strip-trailing-cr` returns exactly the set §33 records
  (corpus lines 3, 26, 62, 585, 603; project lines 3–7, 30–32, 68,
  591, 609, plus the §21.1 insertion at project line 695). The
  three enumeration lines name the three cores incl. PHI
  SHUTTLE™, the Python GUI front end, the SeaBIOS/SeaVGABIOS
  firmware payloads and the Zydis-backed `disasm` tooling; Bochs
  3.1 is in the §21.1 pristine-sources clause; no serve text
  remains in any enumeration; no operative section differs.
- **Bochs conversion diff — re-run by me:** `diff -qr
  pristine/bochs-3.1 field-vm/src/bochs` returns exactly
  `memory/memory.cc` differing plus the three new paths
  (`firmware/`, `instrument/fieldvm/`, `memory/fieldvm_sys.h`) —
  all changes on the converted side; the pristine tree is
  untouched (subject to R3-5's cosmetic note).
- **RISC-V core diff — re-counted by me:** `diff` of the pristine
  header against `field-vm/src/mini-rv32ima.h` = **46 lines**,
  matching §2: conversion comment, include guard, one include,
  doc wording, and the Step signature's image type in declaration
  and definition. Decode/execute untouched in the diff.
- **No serve in code:** grep over the top-level sources, Makefile,
  checks and GUI finds no serve mode/bridge — only `fgpu_serve`
  (GPU job serving) and prose uses of "serve/served". The GUI is
  protocol-only by inspection: it spawns only
  `build/field-vm agent` over stdin/stdout (`AgentLink`), and its
  one socket mention is the comment stating it has "no sockets of
  its own". Its stale-lock comment stands in the repaired-state
  form verified at R1-5.
- **`disasm` single call site:** Zydis is called only inside
  `fv_disasm` in `field-vm/src/disasm.c`, invoked once from
  `agent.c`'s `cmd_disasm`. No core hot path touches it.
- **Verified boot scope — exact words, all three documents:**
  README ("Mint itself was NOT run here", LMTEST byte-identical
  under both firmwares, Stage A measured pair 44,272 KB / 0.209 s
  stock vs 44,052 KB / 0.467 s converted printed in the Shuttle
  section with "Stage A buys no RSS win"), INTEGRATION (the same
  LMTEST scope and "Mint itself was NOT run here" in its closing
  Shuttle paragraph), and FINAL §§26–27/31 state the same. Stage B
  non-landing and its `getHostMemAddr`/TLB reason are stated
  identically in README, FINAL §27 and the build record's terms.
  No overclaiming sentence found.
- **MEASURED vs CALCULATED:** kept separate — README's measured
  table vs FINAL §21a (measured) / §21b (calculated, premises
  printed, 777,586 YFLOPS labelled a calculation). Headline
  numbers traceable: 57/57 → `checks/battery-results.json` and
  the archive (and my own run, Part 3); RSS pairs → the battery's
  measurement checks (my run: stock 65.7 MiB vs converted
  11.4 MiB on Linux 4M; the sys pair is the dedicated-run pair
  printed as such); LMTEST transcript → 132 B, SHA-256
  `27db5abfaf222a316a6f12f1fc7d2f6380703b718f876ce6d7b3c8f6695b5010`,
  which I re-hashed from `workloads/sys/baseline-lmtest-stock.txt`
  myself; zip count 2,548 → I re-counted the shipped archive's
  namelist (2,548).
- **Documents mutually consistent at the final state:** README,
  INTEGRATION, FINAL (Verdict note, §§25–33) and TRADEMARK agree
  on three cores, PHI SHUTTLE™ as its own mark entry, the GUI as
  the only front end, `gpus`/`disasm` in both protocol lists,
  57/57 with the load qualification, and ™-by-use with
  "registration has not been made". The relay record §33 is
  complete and accurate against REVIEW-1 and REVIEW-2: round 1
  (3 MAJOR + 3 MINOR, PASS WITH FIXES) and round 2 (all six fixes
  verified, 2 MINOR, PASS WITH FIXES, Part 3 note (ii)) are both
  recorded with finding → fix → evidence, and the round-2
  verification paragraph's claims (135.7 s, both archive
  filenames and their 41/57 and 57/57 contents, byte-identical
  main/archive pair) all check out against the files — subject
  only to R3-2's summary-precision observation.

---

## Part 3 — What I ran

- **Full `make battery` end-to-end — RUN, PASSED:** on this box
  with /tmp at 1% used (512 MB tmpfs, 24 KB used at start) and no
  competing workload: **57/57 checks passed in 129.7 s**, exit 0.
  `checks/battery-results.json` regenerated and archived by the
  battery itself to
  `checks/results-archive/battery-results-20261209T023857.json`
  (byte-identical pair — R2-2 working in my hands). Notable
  in-run evidence: W1 / Linux 4M / Linux 12M byte-identical;
  LMTEST stock-vs-converted byte-identical (stock 0.87 s /
  converted 1.18 s in-run); SeaBIOS transcript byte-identical;
  `sys-double-boot-same-store` PASS with no locks left;
  `disasm-known-instructions` PASS; footprint stock 65.7 MiB vs
  converted 11.4 MiB; execution rate stock 0.55 s vs converted
  8.51 s on Linux 12M, outputs identical. No environmental caveat
  attaches to this run.
- Live agent session (my own): W1 boot / run 2000 / sync / `gpus`
  / `diagnose` — results in Part 2.
- `md5sum` on the field layer and its self-check; corpus↔project
  LICENSE diff; Bochs `diff -qr` + full `memory.cc` diff; RISC-V
  header diff (46 lines); zip namelist count (2,548); SHA-256 of
  the LMTEST baseline; greps for gate constants, serve remnants,
  Zydis call sites, `machine_step` initialisation, Mint-scope
  sentences; read the re-captured GPU panel screenshot myself;
  read both round-2 archive files in full summary (entry counts,
  pass counts, every failing entry's detail).

## What I did not test (UNTESTED)

- The blink whole-tree two-hunk diff — not re-verified (pristine
  blink is a git tree with a different layout); UNTESTED by me, as
  it was by Reviewers 1 and 2. The x86_64 equivalence, session,
  snapshot and determinism checks that exercise the converted
  blink all pass in my battery run.
- Windows builds/runs of any core or the GUI — unverified here, as
  the documents themselves state.
- The literal pre→post LICENSE amendment diff (no pre-amendment
  copy exists in the tree) — the corpus↔project differing-line set
  was verified instead, as by Reviewer 2.
- GUI behaviour beyond the one re-captured panel I read and the
  battery's protocol-surface checks — no fresh GUI drive was run.

---

## Overall verdict: PASS WITH FIXES

No BLOCKER, no MAJOR. All three round-2 items are VERIFIED
(R2-1 markers, R2-2 preservation, the README load qualification),
and the machine's core claims — three cores, field-layer
integrity, gate discipline, no-zero surfaces, direct-form
dynamics, LMTEST byte-identity under both firmwares, Stage A/B
honesty, the verified Mint scope, GUI as protocol-only front end —
all verified where tested, capped by my own clean full-battery
57/57.

Exactly one fix item remains open for the judge/user, and it is
the whole content of the "WITH FIXES":

- **R3-1 (MINOR):** make the `execution-rate-measured` detail
  string in `checks/run_battery.py` conditional on the check's
  `ok`, so a future failed run's preserved archive does not read
  "outputs identical" on a failed check.

R3-2 – R3-5 are observations requiring no action. If the judge
accepts R3-1 as a known, named minor against an otherwise fully
verified tree, the record as it stands is complete and honest.
