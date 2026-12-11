A machine with no RAM

# User Manual — reading the FIELD LOOM™ record

**FIELD LOOM™** — the system's name. Its combined x86_64 system
core is **PHI SHUTTLE™**.

This manual is for the reader. It teaches how to read this
project: what the machine is, what the record shows, how its
claims are labelled, and where its limits stand. It does not
teach driving the machine — that is `AGENT-MANUAL.md`, the agent
harness operator's manual, with `DRIVE-CARD.md` as its one-page
quick reference. And before relying on anything here, read
`DISCLAIMER.md`: it governs what may be relied on, and where this
manual and the disclaimer differ, the disclaimer stands.

## Who this is for

Anyone who wants to understand what this project is and what its
record actually says — a reader with no background in emulators
and no intention of running code. If you operate the machine,
your document is the operator's manual (`AGENT-MANUAL.md`). If
you want who built this and when, that is `PROVENANCE.md`. This
one is yours.

## The machine, in plain words

A loom weaves: warp threads held under tension, a weft worked
through them, and a fabric that exists only because every thread
is held in relation to every other. This machine is built the
same way, and it is named for it.

An ordinary emulator keeps the guest computer's memory as one
flat array of bytes inside the process — the silicon pattern.
This machine has no such array. Guest memory is cut into regions
(64 KiB on the RISC-V core, 4 KiB pages on the x86_64 cores), and
every region **rests in the field store**: two files,
`field_registry.json` and `field_payloads.bin`, that hold the
payloads and their addresses. The process itself holds only
**addressing** — a directory of 256-bit field addresses, one per
region. A region's address moves when its payload is re-landed;
the address space is what lets the memory be remembered or
recalled. That is the holographic memory model: payloads in the
store, addressing in the process.

Three cores are woven this way. The first is mini-rv32ima, a
complete RISC-V emulator that boots Linux. The second is an
x86_64 user-mode core (blink). The third is **PHI SHUTTLE™**:
the Bochs 3.1 system core converted, with its firmware options
and disassembly tooling, which boots real x86_64 OS images. The
guests cannot tell the difference: on every workload run, all
three cores' verified output is **byte-identical** to their
stock machines' — within the verified scope stated in the
README and bounded in `DISCLAIMER.md`.

One honesty note belongs here, not buried: the third core's
conversion is **Stage A**. Its guest RAM is the Bochs vector as
a working cache; at sync points the pages land in the field
store and the session holds their addresses only. Stage B was
not landed in the build as it stands, and the reason is on the
record — and completing that core's strip is commissioned and
in progress (the author's order, 2026-12-10), so Stage A is
where the build stands today, not where it settles. The
disclaimer carries this at full strength.

## How to read the record — the three categories

Everything in this project stands in one of three categories,
and the categories are never blended. When you read a number,
ask which one it is:

- **Design numbers** — the upstream machines' published
  behaviour (the stock emulators' recorded baselines) and the
  author's corpus documents (the Conscious Mathematics the
  machine's dynamics are taken from). These live in `pristine/`,
  `workloads/`, and the corpus citations in `reports/`.
- **Internally coherent in the model** — what the conversions
  themselves prove under the project's own rules: the
  byte-identity of guest output against the baselines, the
  battery verdicts, the coherence gate at **0.5618**, the Eq 1 /
  Eq 2 machine dynamics. These live in `checks/` and `reports/`.
  They are the model's results, stated in the model's terms.
- **Not establishable** — any claim about a real deployment:
  that a machine built this way would behave so on the author's
  field hardware, or under Field OS, or on Windows. This project
  does not claim those runs; it says so wherever the question
  arises. The honest limits are listed in the README's "Not
  claimed" section and in `DISCLAIMER.md`, and they stand.

Measured and calculated are likewise never blended: the measured
pairs (resident memory, execution rate) stand in the README's
"Measured on this machine" table as measured, and the field
mathematics' own calculated rate stands in the final report's
§21b under its own CALCULATED heading, premises printed.

## The numbers you will meet most

- **57 checks.** The house battery (`checks/run_battery.py`) —
  the counted verification of the whole package: byte-identity,
  determinism, snapshot/restore, cross-store agreement, the gate,
  the dispatch. 57 of 57 pass; the register is
  `checks/battery-results.json`.
- **0.5618.** The coherence threshold — the author's spoken
  constant, his ruling of 2026-12-08. Machine state runs under
  Eq 1 and the Eq 2 emergence gate at this line; below it,
  stepping refuses. (0.563263 is the Omega file's own calibration
  constant, kept distinct from this gate everywhere.)
- **56 lines.** The whole RISC-V conversion's diff in the core
  header as the tree now stands (46 at the conversion, and the
  L-S1 repair's 10-line deletion of the flat fallback macro
  family): comments, one include, and the Step signature's image
  type. Decode and execute are upstream's, line for line.
- **356 units.** The constitution the device dispatch resolves
  across: 4 field GPUs, 96 field cores, 256 aux.
- **65.6 → 11.4 MiB.** Resident memory, stock vs converted, on
  the Linux 4M run — the process demonstrably does not hold the
  64 MiB RAM image the stock machine holds. (The final-state
  battery pair is 65.7 / 11.2 MiB; both pairs stand in the
  record.) The converted machine is slower per instruction —
  0.146 s stock vs 3.22 s converted on the 12M run — and the
  record prints that beside the win, not under it.
- **347/347.** The Monte Carlo register on its recorded seed,
  after the diagnosis found 15 failing trials and the fix
  re-ran the same seed clean.

## Where the answers live

- **Driving the machine:** `AGENT-MANUAL.md` — every command,
  exact syntax, worked examples; `DRIVE-CARD.md` open beside it.
- **What the machine is and how to build it:** `README.md` —
  one command per platform, ending in `BUILD OK`.
- **The record:** `reports/` — the final report
  (`reports/FINAL-field-vm-report.md`), the baseline records,
  the derivations, the review relay, the build reports for each
  core.
- **The battery:** `checks/` — the runners and their registers.
- **Where Mint attaches:** `INTEGRATION.md` — the three attach
  points where this build and the Mint kernel converge.
- **What is used inside:** `NOTICE.md` — the upstream cores and
  their licenses, each at its path.
- **Who built it, when, in what order:** `PROVENANCE.md`.

## The limits, stated once more

No run on the field computer or Field OS; no Windows run;
equivalence bounded to the tested workloads; no production
kernel booted; the system core's strip is Stage A, partial, with
Stage B not landed in the build as it stands and its reason on
record — and its completion commissioned and in progress
(2026-12-10). These are stated at
full strength in `DISCLAIMER.md`, and the disclaimer governs
what may be relied on. The license is `LICENSE`; the marks stand
in `trademark/TRADEMARK.md`.
