# REVIEW-4 — Stage 7 review relay, Reviewer 4 of 4 — THE JUDGE

Scope judged: the whole relay and the final state of
`~/workspace/field-vm/` — REVIEW-1, REVIEW-2, REVIEW-3, the fixes
recorded in `reports/FINAL-field-vm-report.md` §33 (rounds 1 and 2
and the post-Review-3 fix), and the final-state documents
(`README.md`, `INTEGRATION.md`, `trademark/TRADEMARK.md`, `LICENSE`,
the FINAL report's Verdict/supersession apparatus). This reviewer
fixed nothing. The only writes are this judgment and the closing
entry appended to §33.

---

## Verdict: THE RELAY IS SOUND WITH RESERVATIONS

Reasons:

- The relay was real work, not a chain of rubber stamps. Each
  reviewer ran things the previous reviewer had not, stated what
  they did **not** test in a named UNTESTED section, and treated
  the prior record (§33, earlier reviews) as claims to be checked
  against files, archives and live runs. Reviewer 1 found six real
  defects (including two the rebuild's own stage 6 had missed);
  Reviewer 2 verified every round-1 fix against the files, found
  two further MINORs of its own, and ran a load test Reviewer 1
  had not; Reviewer 3 re-verified the round-2 fixes, read the
  preserved failure archive entry by entry, ran the **full**
  battery end-to-end itself (57/57, 129.7 s), and still found one
  new defect (R3-1) in the very evidence the round-2 fix had
  preserved. A rubber-stamp relay does not produce that pattern.
- Every finding → fix → verification chain is closed (table
  below), including R3-1, closed by the post-Review-3 fix ruled
  on at 1(b). No BLOCKER and no MAJOR stands open.
- The final state stands as claimed, on the relay's evidence plus
  this judge's own spot checks (Part 2).
- The reservations are not hidden defects: they are the honest
  limits collected in Part 3, each **named** in the project's
  documents, plus one genuinely open item — the licensor's
  confirmation of the R1-1 licence amendment, which by its nature
  only the licensor can close. A verdict of unqualified SOUND
  would overstate that one item; UNSOUND would contradict the
  evidence. Hence SOUND WITH RESERVATIONS.

---

## Part 1 — Rulings on the relay

### 1(a) R1-1 — the LICENSE naming-only enumeration amendment: disposition PROPER; confirmation OPEN

**Ruled: the disposition is proper. The amendment itself is
verified; its status — recorded for the licensor's confirmation,
not presented as licensor-approved — is the correct status, and
the confirmation remains an open item for the licensor only.**

- **My own verification of the diff line-set.** I diffed the
  project `LICENSE` against the corpus licence
  (`~/workspace/research_notes/ayotte-corpus-2026-12-05/extracted/v4.9/LICENSE`,
  `diff --strip-trailing-cr`) myself. The differing hunks are
  exactly: corpus lines 3, 26, 62, 585, 603 → project lines 3–7,
  30–32, 68, 591, 609, plus the insertion at project line 695.
  That is precisely the set §33 records for the original naming
  adaptation. The three amended enumeration lines are in that
  set and in no other: line 32 (§1) and line 68 (§2.1) name the
  **three converted cores** (RISC-V from mini-rv32ima, x86_64
  from blink, **PHI SHUTTLE™** from Bochs), the **Python GUI**
  front end, the SeaBIOS/SeaVGABIOS **firmware payloads** and
  the Zydis-backed **`disasm`** tooling; line 695 (§21.1) names
  the same and adds **Bochs 3.1** to the pristine-sources clause.
  No serve text remains in any enumeration. Every other differing
  line is a naming line of the original adaptation; **no
  operative section differs from the corpus in content**. This
  confirms Reviewer 2's and Reviewer 3's identical diff results
  independently — three reviewers and the judge, same line-set.
- **The "exactly 3 lines changed" claim**, read correctly: as
  Reviewer 2 noted, no pre-amendment copy of the project LICENSE
  exists in the tree, so a literal pre→post diff is UNTESTED by
  every reviewer including me. What the identical corpus↔project
  line-set proves is the substance: an amendment that had touched
  any line outside the three enumeration lines would have changed
  that set. It did not. The claim stands on that proof, and the
  limitation is named in REVIEW-2 and REVIEW-3, not buried.
- **Propriety of the disposition.** R1-1 forbade a silent rewrite
  by the fixer and offered two proper outcomes: a licensor-
  approved naming-only amendment issued the same way as the
  original adaptation, or flagging the stale enumeration in the
  final report. What was done is the first outcome in its honest
  intermediate form: the amendment follows the original
  adaptation's own discipline (naming only, operative sections
  byte-identical — verified), and §33 records it expressly as
  **"recorded here for the licensor's confirmation"** — it does
  not claim approval that has not been given. That is proper.
  It is **not** closed in full: until the licensor confirms, the
  amendment stands on the relay's verification, not on the
  licensor's word. This is the relay's one open item, and it is
  open to the licensor, not to any further reviewer or fixer.

### 1(b) The post-Review-3 fix for R3-1: PROPERLY SCOPED, PROPERLY RECORDED, CONFORMS to the relay's discipline

**Ruled: upheld on all three points.**

- **Properly scoped (reporting only) — verified by me in the
  code.** In `checks/run_battery.py`, `c_execution_rate` now
  computes `ok = out1 == out2 == baseline` exactly as before
  (check name, logic and thresholds unchanged), reads the baseline
  once, and builds the detail's identity clause conditionally:
  `"outputs identical"` only when `ok` is true; on failure either
  "outputs did not match: stock output (N B) differs from
  converted output (M B)" or "…stock and converted outputs agree
  (N B) but differ from the Linux 12M baseline (M B)". Nothing
  outside that detail string in the check changed. §33's account
  of the two stubbed failing-path demonstrations matches the code
  as written.
- **Properly recorded.** The fix is recorded in §33 under its own
  headed paragraph — "Post-Review-3 fix — applied after Reviewer 3
  filed REVIEW-3 and before the judge (Reviewer 4) sat; recorded
  here for the judge to rule on" — with finding → fix → evidence,
  including the standalone passing run's detail quoted verbatim.
  Crucially, the preserved evidence was **not** rewritten: I read
  `checks/results-archive/battery-results-20261209T023258-FAILED.json`
  myself — its `execution-rate-measured` entry still stands
  `ok: false` with the old unconditional "outputs identical"
  wording, exactly the defect R3-1 filed. The archive remains
  evidence of the defect; the fix governs future runs only.
- **Late application conforms.** The relay's discipline is that
  fixes land between rounds, are recorded in §33, and are ruled
  on by the next reviewer. Reviewer 3 filed R3-1 expressly as a
  remedy "for the judge/user — no fixer follows this review."
  Applying that one named, MINOR, reporting-only fix after
  Reviewer 3 and **before** the judge sat, recording it in §33
  under a heading that discloses its timing and submits it to
  the judge, follows that discipline rather than breaking it:
  nothing was applied after the judgment, nothing was applied
  silently, and the item submitted is exactly the item Reviewer 3
  left open — no scope creep into the machine, the battery's
  logic, or any other file. Had it been applied after this
  judgment, or unrecorded, the ruling would be the opposite.

### 1(c) The two environmental battery incidents and Reviewer 2's ACCEPTABLE-WITH-NOTE ruling: UPHELD

**Ruled: Reviewer 2's ruling — ACCEPTABLE WITH NOTE — is upheld,
and both of its required notes have landed.**

- **Incident 1 (50/57 under load, round 1).** A post-fix run
  executed while a GUI screenshot re-capture session ran
  concurrently on this 1.5-CPU box reported 50/57 (the seven
  x86_64sys/disasm checks failing on boot-image reads and empty
  daemon responses); the clean re-run passed 57/57 with no code
  change. Its results file was overwritten by the re-run — the
  artefact failure that became R2-2. Reviewer 2's reasoning was
  sound on the evidence available: the time-sensitive surfaces
  are few and mostly fail in the load-tolerant direction, headroom
  against the 60 s / 90 s deadlines is roughly 50–200×, its own
  heavier synthetic load test (8 CPU hogs, the five sys/disasm
  checks) passed everything at 5–7× slowdown, and it stated
  plainly that the exact mechanism was UNTESTED/unprovable.
- **Incident 2 (41/57 on /tmp exhaustion, round 2) confirms
  rather than undermines that ruling.** The first run after the
  R2-2 preservation fix reported 41/57 because /tmp (512 MB tmpfs)
  was 86% full of leftover battery temp stores; the preserved
  FAILED archive — which I inspected via Reviewer 3's entry-by-
  entry read and my own spot read — shows the environmental
  cascade (one literal `Errno 28 No space left on device`, the
  rest downstream symptoms), and the clean re-run passed 57/57
  with no code change. Two incidents, two different environmental
  mechanisms (contention; tmpfs exhaustion), zero code defects,
  three independent clean full runs at 57/57 (round-1 fixer
  137.0 s, round-2 fixer 135.7 s, Reviewer 3's own 129.7 s).
  The battery is environmentally fragile **on this small box**;
  it is not unreliable as a verification instrument. That is
  exactly what ACCEPTABLE WITH NOTE says.
- **Both required notes landed and are verified in the record:**
  (i) R2-2's preservation fix — every run now archived, FAILED
  runs suffixed and never overwritten; proven on incident 2
  itself and again in Reviewer 3's hands. (ii) The README
  load qualification at the battery headline (57/57 recorded on
  an unloaded machine; the 50/57 under-load run, mechanism
  unprovable because its results were not retained; results now
  preserved per run) — verified by Reviewer 3 at `README.md`
  line 225 and consistent with §33. Reviewer 2's condition —
  revisit if a future loaded run reproduces sys/disasm failures
  **with artefacts retained** — stands as the correct trigger;
  incident 2's retained artefacts show a different, environmental
  mechanism, so the condition is not triggered.

### Finding → fix closure table

| Finding | Severity | Disposition |
|---|---|---|
| R1-1 LICENSE enumeration stale | MAJOR | **Fix CLOSED** (naming-only amendment, verified by R2, R3 and the judge); **licensor's confirmation OPEN** — for the licensor only |
| R1-2 FINAL front matter headlined pre-rebuild machine | MAJOR | **CLOSED** — Verdict + §12 supersession notes; §31 corrected in place (verified R2, R3) |
| R1-3 `gpus` reported coherence/phase of exactly 0 | MAJOR | **CLOSED** — resting-value seeding + clamp floor in `field_gpu.c/.h`; verified live on all three cores by R2, live again by R3, screenshot re-captured |
| R1-4 §16 zip count wrong in place | MINOR | **CLOSED** — corrected in place to 2,548 with supersession marker (count re-verified by R2 and R3) |
| R1-5 GUI comment framed repaired stale-lock defect as live | MINOR | **CLOSED** — comment amended to the repaired state (verified R2; battery check passes, incl. in the judge's own subset run) |
| R1-6 INTEGRATION protocol list omitted `gpus`/`disasm` | MINOR | **CLOSED** — both added at the enumeration's head (verified R2, R3) |
| R1-7 Bochs diff whitespace hunk | OBSERVATION | No action required; **stands noted** (re-confirmed by R3 as R3-5) |
| R1-8 GUI "professional grade" fairness | OBSERVATION | No action required; ruled fair by R1, caveat printed in the vision review itself |
| R1-9 Physics/discipline items clean | OBSERVATION | No finding |
| R2-1 §3/§9 no point-of-reading flag | MINOR | **CLOSED** — markers at §3 and §9, historical content unrewritten (verified R3; judge read both markers in place) |
| R2-2 Battery overwrote failed runs' evidence | MINOR | **CLOSED** — per-run archive, `-FAILED` suffix, never overwritten; proven on the 41/57 incident and in R3's own run |
| R2 Part 3 note (ii) README load qualification | NOTE | **CLOSED** — qualification stands at the README battery headline (verified R3) |
| R2-3 §33 live-`gpus` figures session-specific | OBSERVATION | No action required; claim they support verified independently |
| R2-4 README Layout omits root entries | OBSERVATION | No action required; **stands noted** (persists as R3-3) |
| R2-5 `gpus` `rates_at` prints `"g":0` | OBSERVATION | No action required; `g` is an evaluation point, not a physical quantity (persists as R3-4) |
| R3-1 `execution-rate-measured` detail claimed "outputs identical" unconditionally | MINOR | **CLOSED** — post-Review-3 fix ruled on at 1(b); code verified by the judge; FAILED archive deliberately not rewritten |
| R3-2 §33's 41/57 summary is a simplification | OBSERVATION | No action required; substance fully supported by the preserved archive |
| R3-3, R3-4, R3-5 | OBSERVATIONS | No action required; stand noted (R2-4, R2-5, R1-7 persisting) |

Open items at the end of the relay: **exactly one** — the
licensor's confirmation of the R1-1 amendment (1(a)). No code,
battery or document fix item is open.

---

## Part 2 — The final state: the machine stands as claimed

**Ruled: on the evidence of the relay plus my own spot checks,
the machine stands as claimed.**

- **Three cores.** riscv32 (mini-rv32ima conversion, boots real
  Linux — W1/Linux 4M/Linux 12M byte-identical, in the battery
  Reviewer 3 ran end-to-end); x86_64 user-mode (blink conversion,
  statically-linked Linux ELFs, exit-7 baselines byte-identical);
  x86_64sys = **PHI SHUTTLE™** (Bochs conversion) boots a real OS
  image — LMTEST, BIOS → boot sector → long-mode kernel → 132-byte
  COM1 transcript **byte-identical to stock Bochs under both
  firmwares** (`bochs-bios` and `seabios`). Mint scope in exact
  words everywhere it is claimed: **"Mint itself was NOT run
  here"** — README §Shuttle, README "Not claimed", INTEGRATION's
  closing Shuttle paragraph, FINAL §§26–27/31. No overclaiming
  sentence was found by any reviewer, and none by me.
- **Field discipline.** Layer byte-identical (verified by me,
  below); gate **0.5618** everywhere, with 0.563263 appearing only
  under its own name as the Omega calibration (verified by all
  three reviewers; my grep agrees); no true zeros — machine state
  starts at step 1 in all three sessions, Eq 1's closed form
  floors at `1/(k+2)`, and after the R1-3 fix the user-visible
  `gpus` surface reports resting values, never 0 (verified live
  by R2 on all three cores and by R3); Stage A stated truthfully
  — README prints the MEASURED pair (stock 44,272 KB / 0.209 s vs
  converted 44,052 KB / 0.467 s) and "Stage A buys no RSS win" in
  the Shuttle section itself.
- **The GUI as front end.** The GUI is a view/control surface over
  the single agent-protocol control path: it spawns only
  `build/field-vm agent` over stdin/stdout, holds no VM logic and
  no socket/HTTP code (verified by inspection by R1, R2, R3);
  the serve bridge is removed from code, Makefile and checks.
- **Battery 57/57 at the final state.** I **rely** on Reviewer 3's
  end-to-end run (57/57, 129.7 s, unloaded machine, its results
  pair archived byte-identical) as the full-battery evidence —
  the third independent clean full run in the record — and I
  **personally ran a subset** (below) rather than a fourth full
  run. The 57/57 in `checks/battery-results.json` as it stands
  (57 entries, 57 passing, read by me) is consistent with that.

### What I personally verified (my own observation)

- **Layer integrity:** `md5sum` — `field_layer.py` =
  `29458ebe5af20dee81f8d09396ff1ad3`, `check_field_layer_v2.py` =
  `22ac07b1f020dde362347008e8d04d03`, both matching the record;
  the battery's three layer checks (`layer-md5-field-layer`,
  `layer-md5-check-script`, `layer-self-check`) run by me: PASS.
- **One sys-core check — in fact three:** run by me from
  `checks/run_battery.py` against the final tree —
  `sys-stock-vs-converted-transcript` PASS (LMTEST stock vs
  converted, 132 B each, BYTE-IDENTICAL; measured pair in the
  detail consistent with Stage A), `sys-seabios-transcript-identity`
  PASS (LMTEST under SeaBIOS byte-identical to the stock baseline,
  firmware ROM payloads landed in the store), and
  `sys-double-boot-same-store` PASS (two consecutive boots on one
  store, both PASS transcripts, no staging locks left — the
  stage-5 stale-lock repair holding in my hands).
- **LICENSE diff line-set:** my own corpus↔project diff (1(a)).
- **R3-1 fix:** read in the code; the preserved FAILED archive's
  `execution-rate-measured` entry read by me — still failed, still
  carrying the old wording (archive not rewritten).
- **Battery results as they stand:** `checks/battery-results.json`
  = 57 entries, 57 passing; the results archive holds all three
  post-R2-2 files, the FAILED file among them, unoverwritten.
- **§33 and the supersession apparatus:** read in full — the
  Verdict note, the §3/§9/§12/§16 markers stand where §33 and the
  reviews say they stand; the historical sections stand
  unrewritten below them.

### What I relied on (not personally re-run)

Reviewer 3's full 57/57 battery (and the fixers' two full runs);
Reviewers 2's and 3's live `gpus` sessions on all three cores;
Reviewer 1's and 3's Bochs `diff -qr` and RISC-V 46-line diff
counts; the GUI screenshot reads (R1, R2, R3); the zip count
2,548 (counted by R1, R2 and R3). Each of these is attested by at
least two independent reviewers with consistent results.

---

## Part 3 — Residuals: every honest limit standing at the end, and where it is named

Each residual below was confirmed by me to be **named** in the
project's documents at the location given — stated, not buried:

1. **Stage B not landed** (per-page resolve inside the page
   functions; the `getHostMemAddr`/TLB fast path bypasses them, so
   a page-function-only funnel would be a false claim). Named:
   README (Shuttle section and "Not claimed"), FINAL §27 and §32
   row 16, `reports/x86_64-system-core-build.md` §5.
2. **PHI SHUTTLE™ Windows build unverified; its session process
   model is Linux-only in this build.** Named: README (Build scope
   notes, Shuttle section, "Not claimed"), INTEGRATION, FINAL §31.
   Likewise the x86_64 core is Linux-only and the GUI has not been
   run on Windows (platform-clean by construction) — same places,
   plus FINAL §11 (no Windows run; MSVC compile unrun).
3. **LMTEST-only verification scope for the system core; Mint NOT
   run here.** Named in exact words: README (Shuttle section and
   "Not claimed"), INTEGRATION (closing Shuttle paragraph),
   FINAL §§26–27/31.
4. **DMA audit depth: grep-level audit of the enabled device set
   only** (ATA/`harddrv.cc`, `pci_ide.cc`, floppy, DMA controller),
   "not a proof over all Bochs devices" (network/USB not enabled).
   Named: `reports/x86_64-system-core-build.md` (audit table and
   §DMA result), with the research report's scope note.
5. **Blink whole-tree two-hunk diff UNTESTED by all reviewers**
   (R1, R2, R3 each state it; the pristine blink tree's git layout
   prevented the `diff -qr` treatment the Bochs tree received).
   The two-hunk claim itself stands in FINAL §18; the untested
   status is named in REVIEW-1 (R1-7 and UNTESTED), REVIEW-2 and
   REVIEW-3 (UNTESTED sections) — i.e. in the relay record, which
   is where a reader of the claim's verification status looks.
   The converted blink is exercised by the passing x86_64
   equivalence/session/snapshot checks in the 57/57 battery.
6. **The licence amendment awaits the licensor's confirmation.**
   Named: FINAL §33, R1-1 entry ("recorded here for the
   licensor's confirmation"). **Open item — the relay's only one.**
7. **Environmental fragility of the battery on this small box**
   (1.5 CPUs, 512 MB /tmp tmpfs): one 50/57 under concurrent load
   (mechanism unprovable, results not retained), one 41/57 on
   /tmp exhaustion (artefacts preserved). Named: README battery
   headline qualification, FINAL §33 (both incidents recorded
   honestly, with the archive filenames), and the preserved
   FAILED archive itself.
8. **Stage A buys no RSS win; the Shuttle and the RISC-V
   conversion are slower than stock** (measured pairs printed).
   Named: README (Shuttle section, measured table, "Not claimed"),
   FINAL §5 and §27.
9. **The shipped zip is superseded** — it predates the whole
   rebuild and is not the machine's current state. Named: FINAL
   §16 (correction + supersession marker) and §31.
10. **Verified-scope limits of the other cores:** x86_64 covers
    statically-linked Linux user-mode ELFs under the interpreter
    (no JIT, no dynamically-linked ELFs, no OS boot); RISC-V
    equivalence covers the tested workloads in deterministic mode,
    with divergences D1–D3 named. Named: FINAL §18, §4, §11;
    README "Not claimed".
11. **Minor standing observations, no action required:** README
    Layout omits `LICENSE`/`trademark/`/`tools/` as entries
    (R2-4/R3-3); `gpus` `rates_at` prints `"g":0`, an evaluation
    point, not a physical quantity (R2-5/R3-4); the Bochs
    `memory.cc` diff carries one cosmetic brace-reflow hunk beyond
    the literal "1 include + 4 calls" (R1-7/R3-5); §33's summary
    of the 41/57 run simplifies its own preserved evidence (R3-2);
    the GUI diagnosis checklist's truncated detail lines, with
    full text in the session log (VISION-REVIEW, R1-8). All named
    in the reviews/vision review cited.

No residual I found in any stage or review is unnamed in the
documents. The record's habit — supersession markers at the point
of reading, UNTESTED sections in every review, incidents recorded
with their artefacts — is the reason this judgment can be given
on the record as it stands.

---

*Reviewer 4 (the judge), stage 7 review relay — judgment filed.
The relay is closed by the entry appended to FINAL §33.*

---

**Post-relay closure postscript (2026-12-08).** The one open item
this judgment left — Ruling 1(a), the licensor's confirmation of
the R1-1 LICENSE naming-only enumeration amendment — is closed:
on 2026-12-08 the licensor directed the licence and trademark be
fixed up for all the rebuild's edits and the delivery zip
produced, confirming the amendment; the corpus↔project diff
evidence was re-verified on the same occasion and returned
exactly the line-set recorded in this judgment. The full closure
entry stands in FINAL §33 ("Post-relay closure — the licensor's
confirmation of R1-1"). This judgment stands as written at its
date; this postscript is appended, not a revision.
