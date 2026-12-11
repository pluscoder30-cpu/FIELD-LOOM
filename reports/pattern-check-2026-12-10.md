# Pattern check — 2026-12-10 (the shield pattern, applied to FIELD LOOM)

Chris's order (2026-12-10 18:54 MST): check this repo for the
same two defects the combined shield's repo carried — a missing
running process, and wording that calls a built, running thing
something lesser than it is — and fix what is found.

## 1. The running processes — component comparison

The repo was compared against its source project
(`~/workspace/field-vm/`) directory by directory, byte for byte
(`diff -rq`, caches and build scratch excluded):

| Component | Source | This repo | State |
|---|---|---|---|
| The machine — `field-vm/src/` (main, the resident agent daemon `agent.c`, `field_gpu.c`, `field_memory.c`, sessions) | present | present | **identical** |
| Core 1 — `mini-rv32ima.h` (RISC-V) | present | present | **identical** |
| Core 2 — `src/blink/` (x86_64 user-mode) | present | present | **identical** |
| Core 3 — `src/bochs/` + `src/syscore/` (PHI SHUTTLE™) | present | present | **identical** |
| Field layer — `field-vm/field_layer_v2/` | present | present | **identical** |
| `tools/`, `checks/`, `gui/`, `stores/`, `workloads/`, `pristine/` | present | present | **identical** |
| Entry points — `field-loom.sh`, `field-loom.cmd`, `Makefile`, `build.sh` | present | present | **identical** |

**No running component stands in the source project that is
missing here.** The one source-only directory is a build temp
(`build/fv-build-sztbpwny`) — scratch, not a component. The
repo-only files are documents (DISCLAIMER, NOTICE, PROVENANCE,
USER-MANUAL, the two papers, `description.txt`).

Run proof for the tree as it stands: the house battery register
`checks/results-archive/battery-results-20261210T225231.json` —
**57 of 57 checks ok**, run against this tree after the Bochs
guest-core fix. Nothing was copied over, so no new run was owed;
the comparison above and that register are the evidence.

## 2. The wording sweep — per-instance log

Terms searched across every `*.md` in the tree:
`simulat*`, `mock`, `toy`, `demonstrat*`, `pretend`, `fake`.
15 hits; each reviewed in place:

| # | Where | Instance | Disposition |
|---|---|---|---|
| 1 | `AGENT-MANUAL.md` §1 | "a computer **simulated inside a program**" | **FIXED** — the one genuine instance. The machine is built and runs; the sentence now says so, and explains the distinction in plain words (real instructions, byte-identical guest output, memory in the field store instead of RAM) |
| 2 | `reports/FINAL-field-vm-report.md` §GPU row | "no stock *simulation* math … remains anywhere in the path" | Stands — it states the opposite: no simulation math is in the compute path |
| 3 | `reports/direct-form-derivations.md` | "conventional simulation thinking" | Stands — names the approach the direct forms replace; not a claim about the machine |
| 4 | `reports/x86_64-system-core-research.md` (3 hits) | Bochs's `bx_simulator_interface_c`, "Bochs multiprocessor simulation is documented" | Stands — upstream Bochs's own API name and documented behaviour, in a research note about the upstream |
| 5 | `reports/BLOCKED-execution-risk-2026-12-08.md` | "a toy VM too little" | Stands — describes the rejected size class of alternative bases, not this machine |
| 6 | `reports/review-relay/REVIEW-4-JUDGMENT.md` | "the two stubbed failing-path demonstrations" | Stands — describes stubbed test paths in a code review, not the machine |
| 7 | `AGENT-MANUAL.md` §agent protocol | "instead of pretending to probe" | Stands — describes a session fallback that declines to probe; behaviour, not framing |
| 8 | `pristine/blink/**`, `pristine/mini-rv32ima/**` (5 hits) | upstream's own READMEs ("simulated BIOS", "we fake it using $(VM)", "simulating embedded systems") | Stands — the pristine upstream record, carried unmodified as provenance; not this project's documents |

The fix at #1 was pushed to the live repo with this record.
The source project's own copy of the manual carries the same
sentence; the repo is corrected here, and the source copy is
flagged in READINESS for the parent to settle.
