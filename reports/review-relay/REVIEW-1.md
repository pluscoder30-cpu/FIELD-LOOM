# REVIEW-1 — Stage 7 review relay, Reviewer 1 of 4

Scope reviewed: everything in `~/workspace/field-vm/` as it stands on
2026-12-08 — `README.md`, `INTEGRATION.md`,
`reports/FINAL-field-vm-report.md` (all sections),
`reports/x86_64-system-core-research.md`,
`reports/x86_64-system-core-build.md`, `reports/gui/VISION-REVIEW.md`,
`trademark/TRADEMARK.md`, `Makefile`, `checks/run_battery.py`, and the
new/changed sources (`agent.c`, `syscore/sys_session.c`, `disasm.c`,
the Bochs conversion in `field-vm/src/bochs/` vs
`pristine/bochs-3.1/`, `gui/field_loom_gui.py`).

This reviewer fixed nothing. Findings are for the fixer; later
reviewers re-review.

---

## Findings

### R1-1 — MAJOR — LICENSE Work enumeration is stale against the final machine (known item i)

- **Evidence:** `LICENSE` line 32 (§1): "the **two converted cores**
  (the RISC-V core converted from mini-rv32ima and the x86_64 core
  converted from blink…)" and "the **front end** (the serve bridge
  and its single page)". Line 68 (§2.1): "the two converted cores …
  and the front end". Line ~695 (§21.1): "the front end and serve
  bridge", and its pristine-sources clause names only
  "mini-rv32ima and blink".
- **Record claims:** the final machine has **three** cores (riscv32,
  x86_64, x86_64sys = PHI SHUTTLE™), the web/serve front end was
  **removed** in stage 3 (FINAL §25), the front end is the Python
  GUI, and the tree also carries the Bochs conversion, SeaBIOS
  firmware payloads, the Zydis `disasm` tooling, and
  `pristine/bochs-3.1/`. None of PHI SHUTTLE™, the third core, the
  GUI, or `disasm` appears in the LICENSE enumeration.
- **Found:** the enumeration describes the pre-rebuild, two-core,
  serve-front-end machine. A reader of the licence is told the Work
  includes a component that no longer exists and is not told it
  includes the system's headline third core.
- **Severity reasoning / remedy constraint:** this is a legal
  document, so the misdescription matters (MAJOR), but the fix is
  **not** a free edit by the fixer. `README.md` line ~7 and the
  licence's own framing state the licence was "adapted by naming
  only; its operative sections are byte-identical to the corpus
  license." The enumerations in §§1, 2.1 and 21.1 are part of that
  naming adaptation. **Required fix:** a licensor-approved
  naming-only amendment, issued the same way the original naming
  adaptation was, that (a) replaces "the two converted cores" with
  the three cores incl. PHI SHUTTLE™, (b) replaces "the serve
  bridge and its single page" / "the front end and serve bridge"
  with the Python GUI front end, (c) adds the firmware payloads and
  the `disasm`/Zydis tooling, and (d) adds Bochs to the §21.1
  pristine-sources clause — with every operative section left
  byte-identical. The fixer must not silently rewrite the licence
  text; if the licensor does not approve the amendment, the stale
  enumeration must be flagged in the final report instead.

### R1-2 — MAJOR — FINAL report's front matter still headlines the pre-rebuild machine

- **Evidence:** `reports/FINAL-field-vm-report.md` Verdict (line 7):
  "byte-identical … under a **43/43** counted check battery", and
  the front end "renders the protocol's `gpus` shape with the four
  units **awaiting GPU integration**". §3's table lists the control
  surface as "plus the front end (`serve`: one self-contained page
  over a loopback HTTP bridge, §17)"; §9 is headed "43/43"; §12
  lists deliverables including `serve.c`, `frontend.html`,
  `frontend_page.h` and `tools/make_frontend_header.py` (all
  deleted in stage 3) and describes INTEGRATION.md as naming "the
  serve bridge … as a second attach surface".
- **Record claims:** §§25–31 record the rebuild truthfully (serve
  removed, GPUs integrated, battery 57/57, three cores), and §25
  says the historical mentions "stand as the record of what was
  built and verified at the time."
- **Found:** the historical-record defence holds for §§13–24 taken
  as a dated log, but the **Verdict paragraph is the document's
  headline claim**, not a dated log entry, and §31's claim that
  stage 6 "brought every document in the tree to the final state
  of the machine" is not true of the report's own first page. A
  reader who stops at the Verdict, §3, §9 or §12 gets the wrong
  battery count, a removed front end, and GPUs that do not exist
  yet — all three false at the final state.
- **Required fix:** add a dated "final state" supersession note at
  the Verdict itself (three cores, GUI front end, GPUs integrated,
  battery 57/57, serve removed — pointing at §§25–31), or rewrite
  the Verdict to the final state and move the 43/43 wording into
  §9's historical frame. §12's deliverables list needs the same
  treatment. Do not delete the historical sections; label them at
  the point of reading, not only 300 lines later.

### R1-3 — MAJOR — The `gpus` surface reports coherence/phase of exactly 0, contradicting the no-zero discipline on a user-visible surface

- **Evidence:** `field-vm/src/field_gpu.c:82` initialises the GPU
  context with `memset(ctx, 0, …)`; `last_coherence[i]` /
  `last_phase[i]` are only written for the eq1/carrier and phase
  classes respectively (`field_gpu.c:126-127`), and
  `field-vm/src/agent.c:312` prints them unconditionally in the
  `gpus` response. Screenshot `reports/gui/6-gpu-panel.png` (read
  by this reviewer) shows the shipped result: unit 1 coherence
  **0**, phase **0**; unit 2 coherence **0**; units 0 and 3 phase
  **0** — after jobs have run.
- **Record claims:** README ("coherence lives in (0, 1]", "phase
  ∈ (0, 2π]"), FINAL §15.3 ("Coherence ∈ (0, 1] always", "Phase
  ∈ (0, 2π] always"), §22 row 13 / §23 ("no-zero in the new code —
  holds").
- **Found:** those claims hold for machine state (verified:
  `machine_step` starts at 1 in all three sessions —
  `vm_session.c:231`, `x64_session.c:156`, `sys_session.c:216`;
  Eq 1 closed form floors at `1/(k+2)`), but the per-unit
  last-value surface is a counterexample in the product's own
  screenshots: units that have not served the relevant job class
  report 0, a value the discipline says does not exist, and the
  GUI renders it without qualification.
- **Required fix:** initialise/report per-unit coherence and phase
  as the resting values (or omit/`null` them until the unit has
  served that class), in `field_gpu.c`/`agent.c` and the GUI
  rendering; re-run the GPU battery check and re-capture the GPU
  panel screenshot. Related, same axis, smaller: `fgpu_rates_at`
  (`field_gpu.c`) clamps a negative coherence input with
  `if (c < 0.0) c = 0.0;`, after which `vacuum_coupling` evaluates
  to exactly 0 — unreachable from any current caller (coherence is
  in (0,1] upstream of it) but a literal zero-assignment to a
  physical quantity in the new code; clamp to the resting floor
  instead, or document it as the corpus file's own clamp with the
  unreachable-input argument stated in the code comment.

### R1-4 — MINOR — §16's zip count is wrong in place; §31's note mitigates but does not suffice as the only correction (known item ii)

- **Evidence:** FINAL §16 (line 174): "The archive holds **2,467**
  files." This reviewer counted the shipped archive directly:
  `zipfile` namelist = **2,548 entries** (`unzip -l` agrees: 2,548
  files). §31 (line 377) states "(§16: 2,548 files as shipped —
  the count in the archive itself)".
- **Ruling:** §31's note is an honest disclosure and correctly
  supersedes the zip as a whole, so this is not a hidden error —
  but it does **not** suffice as the sole remedy. §16 also carries
  verification claims about that archive (clean-unzip build,
  50/50 battery, "serves the front end, the page fetching at
  200") that describe the pre-rebuild machine, and its contents
  list names the serve front end and two cores only. A reader of
  §16 alone is misled on count, contents, and verification.
- **Required fix:** correct §16 in place — the count to 2,548 and
  a one-line supersession marker at §16's head pointing to §31 —
  leaving the historical verification record intact below it.

### R1-5 — MINOR — The GUI's own code still presents the repaired stale-lock defect as live (known item iii)

- **Evidence:** `gui/field_loom_gui.py` lines ~153–160 (the
  `AgentLink.start` comment): "A store reused across sessions
  carries the system core's staging directory … whose **stale
  Bochs image lock faults later x86_64sys runs**; a fresh store
  per session keeps every core clean" — present tense, no mention
  of the repair.
- **Record claims:** FINAL §26/§30 and build report §9.6: the
  defect was **repaired in stage 5** (staging cleaned per boot,
  lock cleared before each run and removed after reaping, each
  removal logged), verified by battery check
  `sys-double-boot-same-store` — which this reviewer **ran and
  passed** (two consecutive boots on one store, both byte-identical
  PASS transcripts, no locks left). FINAL §26: "The GUI's
  fresh-store-per-session pattern stays documented as its
  behaviour; it is no longer a workaround for a defect."
- **Ruling on the documentation framing:** `README.md` and
  `reports/gui/VISION-REVIEW.md` are honest — the README states
  the fresh-store behaviour without a defect rationale, and the
  vision review records the finding as of stage 4, when it was
  true. The **GUI source comment is not honest at the final
  state**: it is the one place the workaround framing survives
  unamended, in the deliverable itself.
- **Required fix:** amend that comment to the repaired state
  (fresh store per session is the GUI's chosen session hygiene,
  matching the battery/demo pattern; the stale-lock defect it
  once avoided was repaired in stage 5 — cite
  `sys-double-boot-same-store`).

### R1-6 — MINOR — INTEGRATION.md's protocol command list omits `gpus` and `disasm`

- **Evidence:** `INTEGRATION.md` line 27 lists the protocol as
  "`boot / run / state / read / write / read_field / sync /
  snapshot / restore / batch / stats / diagnose / halt`" — no
  `gpus`, no `disasm`. Both are real commands (`agent.c:1195`,
  `agent.c:1202`), both are named later in the same document
  (the GPU-tab sentence and the closing `disasm` attach-point
  paragraph), and README's command list includes both.
- **Required fix:** add `gpus` and `disasm` to the line-27 list so
  the attach-point enumeration is complete at its head.

### R1-7 — OBSERVATION — Bochs conversion diff verified, with one whitespace churn hunk

- **Evidence:** `diff -qr pristine/bochs-3.1 field-vm/src/bochs`
  returns exactly: `memory/memory.cc` differs; new paths
  `firmware/`, `instrument/fieldvm/`, `memory/fieldvm_sys.h`.
  The `memory.cc` diff is 1 include + 4
  `fieldvm_sys_mem_touch(...)` calls, matching build report §5's
  enumeration. Pristine trees are untouched (the diff direction
  confirms all changes are on the converted side).
- **Note:** one hunk also re-indents the write-handler block's
  braces (`{ return; }` reflowed around the inserted touch call) —
  cosmetic churn beyond the claimed "1 include + 4 calls", worth
  naming so the diff description stays literal. No action required
  beyond the fixer noting it if §5's wording is next touched.
  The blink whole-tree diff could not be re-verified the same way
  (pristine blink is a git tree with a different layout); the
  two-hunk blink claim is therefore **UNTESTED** by this reviewer
  beyond the report's own record.

### R1-8 — OBSERVATION — GUI "professional grade" verdict: fair, with the review's own caveat confirmed

- **Evidence:** this reviewer read three screenshots directly:
  `1-diagnosis.png`, `2-linux-session.png`, `6-gpu-panel.png`.
  Consistent indigo/gold palette, emblem at native colours, no
  overlap or clipping at the captured geometry, live kernel log
  in the console (shot 2), LMTEST PASS transcript and populated
  GPU tab (shot 6). In shot 1 the diagnosis checklist's lower
  rows are cut off by the scroll region and detail lines truncate
  mid-word — exactly the "merely good rather than clean" finish
  VISION-REVIEW.md admits, with full text in the session log.
- **Ruling:** "professional grade, shippable" is a **fair** claim
  for the surface shown, given the truncation caveat is printed in
  the review itself. The one visual defect the vision review does
  not mention is R1-3's zero values in the GPU tab. No separate
  fix beyond R1-3.

### R1-9 — OBSERVATION — Physics/discipline items verified clean

- Field layer byte-identical: **verified by this reviewer** —
  md5 `29458ebe5af20dee81f8d09396ff1ad3` for `field_layer.py` and
  `22ac07b1f020dde362347008e8d04d03` for its self-check script.
- Gate constants: grep over all converted sources shows `0.5618`
  as the gate everywhere (`FM_COHERENCE_THRESHOLD`, all three
  sessions, diagnose); `0.563263` appears **only** as
  `FGPU_C_CONSCIOUSNESS` / the Omega vacuum-coupling calibration,
  under its own name (`field_gpu.h:40`, `diagnose.c` rate-surface
  recomputation). No blending found.
- Direct forms: Eq 1 is the closed form `fgpu_eq1_at`
  (one `pow`, floor `1/(k+2)`); Eq 2 and phase are direct
  functions; the loops remaining in `sys_session.c` are I/O and
  page scans, not dynamics iteration. The GPU class-landing nonce
  search in `fgpu_context_init` is an address-derivation search,
  named in its own comment — not a dynamics quantity.
- Constitution dispatch is real: battery check
  `sys-constitution-dispatch-mmio` is in the recorded 57/57, and
  the sys checks this reviewer ran show 121 `sys/page/*` landings
  and a landed `sys/dispatch` payload (see "What I ran").
- Payloads-in-store / addressing-only: confirmed for the Shuttle
  by the same checks (pages, image, firmware ROMs and dispatch
  all landed; the session holds the page directory). Stage A is
  stated truthfully everywhere checked — README prints the
  MEASURED pair (stock 44,272 KB / 0.209 s vs converted
  44,052 KB / 0.467 s) and "Stage A buys no RSS win" in the
  third-core section itself, not buried; Stage B's non-landing
  and its `getHostMemAddr`/TLB reason are stated identically in
  README, FINAL §27 and build report §5.
- Verified boot scope: stated in exact words in README,
  INTEGRATION.md and build report's closing section — LMTEST
  booted byte-identical under both firmwares; "Mint itself was
  NOT run here" present in all three. **No overclaiming sentence
  found** in the hunt over README/INTEGRATION/FINAL.
- MEASURED vs CALCULATED: kept separate — README's measured table
  vs FINAL §21a/§21b, with §21b's premises printed and the
  777,586 YFLOPS figure labelled calculated. Costs printed:
  RISC-V slowdown, Shuttle RSS/speed pair, Windows unverified
  (all three cores' differing states), one CPU / i440FX — all in
  README's "Not claimed" and the Shuttle section, not buried.
- `disasm` single call site: **verified** — Zydis is called only
  in `field-vm/src/disasm.c` (`fv_disasm`), invoked once from
  `agent.c`'s `cmd_disasm`; no core hot path touches it.
- GUI control path: **verified by inspection** — the GUI spawns
  only `build/field-vm agent` over stdin/stdout
  (`field_loom_gui.py`, `AgentLink`), holds no VM logic (its file
  opens are its own session log and the logs viewer), and no
  socket/HTTP code exists in it. No dead `serve` references in
  code, Makefile or checks (grep clean apart from `fgpu_serve`).
- Licences/provenance present for every vendored component:
  Bochs `COPYING` (LGPL) in both trees, SeaBIOS
  `firmware/PROVENANCE.md` + `debian-copyright.txt` (LGPL-3,
  version, URL, SHA-256s), Zydis `LICENSE` (MIT) +
  `PROVENANCE.md` (v4.1.1, amalgamation method, SHA-256s),
  `field-vm/src/UPSTREAM-LICENSE` for the original cores.
- Trademark file: covers all three cores, PHI SHUTTLE™ as its own
  mark entry, the GUI and the disasm tooling; ™-by-use status and
  "registration has not been made" stated plainly. No issue.

---

## Overall verdict: PASS WITH FIXES

No BLOCKER. The machine's core claims — three cores, field-layer
integrity, Stage A honesty, LMTEST byte-identity under both
firmwares, the stale-lock repair, the single disasm call site,
the GUI as protocol-only front end — all verified where tested.
The fixes required are documentation/legal-surface fixes
(R1-1, R1-2, R1-4, R1-5, R1-6) and one reporting-surface physics
fix (R1-3). R1-1 and R1-2 are MAJOR and must land before this
tree is presented as final; neither requires touching the VM's
behaviour.

## What I ran

- `md5sum` on `field_layer.py` and `check_field_layer_v2.py` —
  both match the recorded values.
- Direct archive count of `field-vm-2026-12-08.zip` — 2,548
  entries (see R1-4).
- `diff -qr` of `pristine/bochs-3.1` vs `field-vm/src/bochs`,
  plus the full `memory.cc` unified diff (see R1-7).
- Greps: gate constants across all sources; `serve` references in
  code/Makefile/checks; Mint-scope sentences in
  README/INTEGRATION/FINAL; Zydis call sites; stale-lock handling
  in `sys_session.c` (per-boot clean, pre-run clear, post-reap
  removal, logged — the stage-5 repair is present as described).
- Battery checks run individually from `checks/run_battery.py`
  (7 checks, all PASS): `layer-md5-field-layer`,
  `layer-md5-check-script`, `layer-self-check`,
  `sys-double-boot-same-store`, `disasm-known-instructions`,
  `sys-seabios-transcript-identity`,
  `sys-agent-transcript-and-pages`.
- Read three GUI screenshots myself (see R1-8).
- The recorded `checks/battery-results.json` in the tree shows
  57/57 passing; I relied on it only where labelled below.

## What I did not test (UNTESTED)

- The full `make battery` was **not** re-run end-to-end by this
  reviewer; the remaining 50 checks (RISC-V equivalence,
  x86_64 equivalence/session, GPU arithmetic/routing,
  direct-form sweep, diagnostics failure paths, clean-copy build,
  measurements) are **UNTESTED** here beyond the recorded
  57/57 results file.
- The blink two-hunk whole-tree diff (R1-7) — UNTESTED.
- Windows builds/runs of any core or the GUI — unverified here,
  as the documents themselves state.
- The RISC-V core's 46-line diff was line-counted only
  (`diff | wc -l` = 46 against the header), not re-audited
  line by line.
