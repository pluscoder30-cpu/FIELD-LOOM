# Provenance — authorship and priority record

**The work:** FIELD LOOM™ — a machine with no RAM: three
emulator cores rebuilt on field addressing, their verified
output byte-identical to their stock machines'.
**System name:** FIELD LOOM™
**Component name:** PHI SHUTTLE™ (the combined x86_64 system
core)
**Repository name:** `FIELD-LOOM` — recorded 2026-12-08 as the
project's public/repository name. The repository on GitHub was
created by the author on 2026-12-09 and stands live; this record
is pushed into it from this side only on the author's word.
**Author:** Chris Ayotte
**Of:** the Galactic Phi Federation — livingphiphysics.com
**License:** the Dual License, as adapted in this project's
`LICENSE` (naming-only adaptation; the operative sections are
byte-identical to the corpus license, verified in the review
relay).

One naming note: the family's instruction manual stands in this
tree as `AGENT-MANUAL.md` — the Agent Harness Operator's Manual —
with `DRIVE-CARD.md` as its one-page quick reference. The
filename is this project's own; the document is the operator's
manual in substance, every command with exact syntax and worked
examples.

## The build — 2026-12-08 to 2026-12-10, in sequence

Everything in this project was built across three days, in this
order, and the record was kept at each step (`reports/`):

1. **The baselines recorded (2026-12-08).** The upstream
   machines' behaviour fixed as the standard the conversions are
   judged against: mini-rv32ima pristine
   (`reports/baseline-behaviour.txt`), blink pristine
   (`reports/x86_64-baseline-behaviour.txt`), Bochs 3.1 pristine.
2. **The RISC-V conversion.** The flat RAM array replaced by
   field addressing over the field layer v2 store — the layer
   copied in byte-identical (md5 `29458ebe5af20dee81f8d09396ff1ad3`)
   and never edited; the C adapter (`field_memory.c`) implements
   the same model against the same store, and the battery
   cross-verifies the two implementations against each other.
   The core header's conversion diff was 46 lines (56 as the
   tree now stands, after item 12's repair); decode and
   execute are upstream's, line for line.
3. **The agent harness.** The resident daemon and its JSON-lines
   protocol — boot, run, state, read, write, sync, snapshot,
   restore, batch, diagnose, halt — the machine's only control
   path (`reports/agent-harness-check-2026-12-08.md`).
4. **The x86_64 user-mode core.** Blink converted the same way —
   two hook hunks in the vendored tree; its guest pages live in
   the arena between sync points and land in the store at every
   sync.
5. **PHI SHUTTLE™ — the x86_64 system core (stage 5).** Bochs
   3.1 converted at Stage A (the Bochs vector as working cache,
   pages landed at sync points; Stage B not landed, reason on
   record), with SeaBIOS/SeaVGABIOS firmware options and the
   Zydis disassembly tooling (`reports/x86_64-system-core-build.md`).
6. **The field Omega GPUs and the direct-form dynamics.** Four
   dedicated compute units (constitution units 0–3) serve Eq 1,
   Eq 2, the phase walk, and carrier agreement as jobs through
   the 356-unit dispatch; every quantity the corpus gives a
   direct form for is evaluated in that form
   (`reports/direct-form-derivations.md`).
7. **The front end.** The earlier serve front end removed
   (stage 3, at the author's order); the Python GUI
   (`gui/field_loom_gui.py`) built over the same protocol — no
   VM logic, no second control path.
8. **The review relay and the gates.** A four-reviewer relay
   (three reviewers and a judge) examined the whole tree; its
   findings were fixed in rounds and the fixes re-verified
   (`reports/review-relay/`; the final report's §33). The
   physics-review gate followed the same discipline: law first,
   then code, then the record (`reports/physics-review-gate-2026-12-09.md`).
9. **The delivery archives (2026-12-08 and 2026-12-09).** The
   package zipped at its final states and each archive verified
   on a clean extraction of itself — build, battery, demo,
   diagnose — before it stood as a delivery
   (`field-vm-2026-12-09b.zip` the last of them).
10. **SYSBOOT and the Monte Carlo fix (2026-12-09).** The
    SYSBOOT check added (7/7 under both firmwares). The Monte
    Carlo diagnosis found 15 failing trials in 347 on its seed;
    the defect was fixed and the same seed re-ran 347/347,
    register archived (`checks/results-archive/`).
11. **BL-F1 (2026-12-10).** The battery library's run found that
    snapshot/restore did not rewind the power-off latch; the fix
    (a flags byte in the snapshot payload, both payload lengths
    accepted) was made in `field-vm/src/agent.c`, the binary
    rebuilt, and the tree re-verified: snapshot 5/5, determinism
    2/2, house battery 57/57, Monte Carlo 347/347.
12. **L-S1 and the release final pass (2026-12-10).** The
    silicon-strip audit found upstream's flat-memory fallback
    macros still standing in the converted RISC-V header —
    unreachable in this build, but a silicon path in the file.
    They were deleted in the source; there is now no flat path
    in the header at all, and the house battery re-ran clean on
    the repaired build (57/57 checks passed (624.0 s on this box; the register is archived at `checks/results-archive/battery-results-20261210T221928.json`)). The release staging's
    final pass then completed this document set (DISCLAIMER.md,
    USER-MANUAL.md, this PROVENANCE.md, description.txt),
    brought the repository lines to the created state, and
    rendered the record documents' local paths as citations.
    The same day, the author commissioned completing the system
    core's strip (the Bochs core's Stage A vector replaced by
    per-page resolve); that work is in progress in the source,
    and a post-fix restage of the release staging follows it.

## The counts, as they stand

| Record | Count |
|---|---|
| House battery | 57 checks · 57 pass |
| Package verification | 5/5 |
| SYSBOOT check | 7/7 (both firmwares) |
| Monte Carlo (seed 20261209, post-fix) | 347 trials · 347 pass |
| RISC-V conversion diff (core header) | 56 lines as the tree now stands (46 at the conversion + the L-S1 repair's 10-line macro-family deletion) |
| Resident memory, Linux 4M (stock → converted) | 65.6 MiB → 11.4 MiB (final-state battery pair 65.7 / 11.2) |
| Field layer | v2 · md5 `29458ebe5af20dee81f8d09396ff1ad3` · byte-identical in every copy |

## Priority

The authorship and the dates are as recorded in the project
files themselves — the baselines written before the conversions
were judged against them, each report dated as it was made, the
fixes recorded at their sites in the code. The mathematics is
the author's Conscious Mathematics, published under his Dual
License from August 2026 and incorporated here from his corpus.
The upstream cores keep their own names, licenses, and
attribution (`NOTICE.md`). This file is the project's own
priority record: who made it, when, in what order, and under
what license.
