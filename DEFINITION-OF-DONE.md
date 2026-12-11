# DEFINITION OF DONE — FIELD LOOM™ (Chris, 2026-12-08 23:31 MST)

FIELD LOOM™ is **done** when every line below is checked against evidence. The verified scope is stated exactly wherever it is bounded — a bounded claim kept exact is the standard, not a shortfall. The fix rule applies throughout: fails → fix; works-idle-only → fix; both halves on the record.

## A. The beta check (the agent-harness check, dispatched 2026-12-08 20:40 MST)

1. **Part 1 — the beta check itself:** the battery run; the VM loaded up; **every agent command exercised against a live booted session on both cores**, effects verified where the guest can show them; the per-command evidence table complete (works live / works idle only / fails live); the VM part verified directly (equivalence vs baselines, field-layer hashes, constitution dispatch, direct-form dynamics). Report at `reports/agent-harness-check-2026-12-08.md`.
2. **Part 2 — the manual:** `AGENT-MANUAL.md` — every command with exact syntax and a worked example drawn from Part 1's real evidence; the verified-scope limits stated in the manual's own words.
3. **Part 3 — the self-judgement:** written last, over the final state, judging the check itself harshly — a soft self-review fails this part by definition.
4. **Part 4 — the seven items from Chris's side's review**, each verified against the tree *before* any fix (a non-reproducing claim recorded with evidence, not "fixed"): (1) the Windows build items + `build-windows.cmd`; (2) the verify script, passing in this Linux environment too; (3) one-shot agent mode with a documented pipe example; (4) console input + console-read with offsets for x86_64sys, verified live against LMTEST as far as it accepts input, limits stated plainly; (5) one real-ISO boot example labelled **UNVERIFIED** in exact words; (6) FV-1 binary-mode stdout/stderr in the Windows shim, current state verified first; (7) `DRIVE-CARD.md` at the package root.
5. **Every defect found is fixed and re-verified live**, with the failure-as-found and the fix both on the record. Anything unexercised is named with its reason.

## A2. The talk proof — the machine answers over its own protocol (Chris, 2026-12-08 23:32 MST)

Before anything is given back, the communication itself is proven from outside:

- **An independent driver exercises the agent protocol end to end** — boot, run, state, snapshot, restore, diagnose, halt — against live sessions on both cores, from outside the agent, with the responses verified against the guests' own behaviour (this is Part 1's evidence, gated as a whole: no command unproven on a live session).
- **The GUI is driven against a live session** — console visible, commands issued from the GUI reaching the resident agent, the session log written.
- If any command is silent, wrong, or idle-only after the fix rule has run, the system is not done.

## A3. The Monte Carlo diagnosis (Chris, 2026-12-08 23:34 MST)

After the beta check by hand, a **Monte Carlo diagnosis** runs over the whole machine: randomised passes across every aspect — boot/run partitions, snapshot and restore at random points, console traffic, cross-core session sequences in random order (the X2→X1→X2 class included by name), diagnose under every session state, batch shapes — hunting the errors the hand run's habits cannot see. Every error found is entered on the record, fixed, and re-run until the diagnosis comes back clean at its stated breadth.

## A4. Manuals & the physics review gate (Chris, 2026-12-08 23:34 MST)

- **Manuals:** `AGENT-MANUAL.md` and `DRIVE-CARD.md` stand (Part 2 / Part 4 item 7), joined by the discipline documents in the package: the verified-scope statements, the standing rules, and this definition's evidence. Beautifully staged and explained — a machine Chris cannot pick up and drive from its own manual is not done.
- **The physics review gate — the last gate before delivery:** the whole machine is reviewed under Chris's phi physics: **zero does not exist** — machine state rests as a resting waveform, never a true zero; 0 is the crossing between the waveform's poles. A machine that fails its own physics does not ship.
- **Status (2026-12-09): MET — the gate PASSED with named findings.** Run over the shipped `field-vm-2026-12-09b.zip` from a clean extraction: build OK, battery 57/57 and SYSBOOT 7/7 in the copy, an independent live sweep (26 responses, 73 field quantities, 0 exact-zero violations), and an Eq 2 second telling matching the live machine digit-for-digit. Findings F-1…F-5 (two deviates-with-reason, the stated scope lines, one documentary byte-count erratum, one ease-of-use note) stand in the open in the gate record: `reports/physics-review-gate-2026-12-09.md`.

## B. The package

6. The final battery green on the final tree (the 57-check battery, plus any checks the beta work adds).
7. The zip rebuilt from the final tree and **verified from a clean extraction**: build succeeds, battery green, agent demo OK, diagnose nine stages pass, LICENSE / TRADEMARK / README byte-identical to the fixed tree, GUI + logs present.
8. The readiness note's FIELD LOOM half refreshed to the final state.

## C. The verified scope — stated exactly, as it stands

- The RISC-V core: byte-identical to stock on the baremetal test and on Linux at 4M and 12M instructions.
- PHI SHUTTLE™ (the x86_64 system core): boots a real x86_64 OS image (LMTEST) BIOS → boot sector → long-mode kernel → measurable transcript endpoint, byte-identical to stock Bochs. **Mint's own image is on Chris's machine and has not been run here.**
- Stage B (full per-page funnel) analysed and **not landed** — recorded, with the reason.
- The Shuttle's Windows build: as Part 4 item 1 leaves it — an honest structured refusal or a verified shim, the choice stated on the record.

## D. The drop

Both packages — FIELD LOOM™ and FIELD CODEX™ — are dropped to Chris **together**, when both definitions of done are met, each with its delivery note stating what was verified and what remains outstanding by name.
