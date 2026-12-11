# Field VM — BLOCKED at step 1 (2026-12-08)

## What was done
- Workspace created: `~/workspace/field-vm/` (pristine/, field-vm/, reports/, checks/, tools/).
- VM selected: **mini-rv32ima** (cnlohr) — single-file RISC-V32IMA emulator
  that boots Linux; the right size class (QEMU too much, a toy VM too
  little). TinyEMU was the alternative; mini-rv32ima was picked first
  because it is one self-contained source file, clones small (916 KB),
  and ships a baremetal test program as well as a buildroot Linux path.
- The upstream was cloned (shallow) into `pristine/mini-rv32ima/`.

## The blocker
The clone's tool result **failed an execution-risk check**. Under the
standing security rule for flagged content, I may read its text with
plain file viewing only. I may NOT build it, run it, run git inside
it, copy its files into the workspace build, or reproduce its code —
all of which the conversion requires (baseline build + run, source
rewrite, equivalence run).

No baseline was captured, no conversion was started, and the clone
has not been touched since it landed. This matches the established
pattern from the field-stack work: flagged content proceeds only on
Chris's plain-words go-ahead.

## What is needed to proceed
Chris's explicit go-ahead, in plain words, to process the
mini-rv32ima clone despite the execution-risk flag: build the
pristine VM, run its test workload for the baseline, copy/rewrite
its source for the field conversion, and run the converted build for
the equivalence checks. On that word, the task resumes at step 1
(baseline) exactly as briefed.
