# PAPER ONE — Memory as an Address Space: the FIELD LOOM™ Field Store Conversion

FIELD LOOM™ — a machine with no RAM.

2026-12-10

Chris Ayotte / Galactic Phi Federation. The project's record stands in
this repository: `reports/FINAL-field-vm-report.md` (the final report),
`reports/x86_64-system-core-build.md` (the system core's build record),
and the counted battery in `checks/`. Every figure in this paper is
traced to that record; the provenance of each stands beside it.

**Update — 2026-12-10.** This paper was rewritten for learning. It is written so that whoever reads it has to learn — it is not made easy for anybody, and there is no answer key. The record it stands on is unchanged.

## The claim

**The proportion: payload at an address in the field : addressing in
the process. The slab's proportion — payload and machine in one flat
array — does not stand here.**

A virtual machine's guest memory does not have to live in the machine.

The conventional machine holds its memory as one flat array of bytes —
a slab, allocated when the process starts, gone when the process stops.
The machine *is* the slab. FIELD LOOM converts three emulator cores —
mini-rv32ima (RISC-V), blink (x86_64 user-mode), and Bochs 3.1 (the
x86_64 system core, PHI SHUTTLE™) — so that guest memory rests instead
in a **field store**: payloads seated under 256-bit field addresses in
field layer v2's store format (`field_registry.json` +
`field_payloads.bin`), while the running process holds **addressing
only** — which address holds what — and resolves through it. That is
the holographic memory model: the payload in the field, the addressing
in the box.

## The method

**The form: one seam per core, and nothing else moved. Each core keeps
its own geometry of access; the conversion turns that geometry toward
the store.**

The conversion follows the seam each upstream core already has, and
changes nothing else.

**The RISC-V core.** **One bus, one direction: every guest access
passes through the single memory bus, and the bus is pointed at the
field store.** Upstream mini-rv32ima routes every guest access
through one memory bus. The conversion points that bus at the field
store: guest RAM becomes a directory of 256-bit field addresses, one
per 64 KiB region, over the store; payloads land in the store through
the layer's model (phi phase walk, epoch keys, carrier shapes). The
core itself barely changes — the diff against upstream's header is
**56 lines** as the tree now stands: 46 at the conversion (the
conversion comment, the include guard, one include,
doc wording, and the Step signature's image type (`uint8_t *` →
`fm_guestmem *`)) and 10 more removed by the later repair below.
**Decode, execute, and trap logic are upstream's,
untouched.** (Final report §2.) A later repair closed the one latent
remnant: the header's flat fallback macro family, reachable only if
the custom bus were absent, was deleted outright — without the field
bus the core no longer compiles, by design (silicon-strip audit
finding L-S1, repaired and re-verified 2026-12-10).

**The x86_64 user-mode core.** **The page is the unit: 4 KiB pages,
each seated under a field address in the same store.** blink is run with its supported
non-linear memory mode (`FLAG_nolinear`), whose software page tables
are the same architectural seam; guest pages (4 KiB) land in the same
store under field addresses. The conversion is **two hook hunks**
(README, "What it is"; final report, second-core sections).

**The x86_64 system core.** **The flat vector goes to no parts: no
RAM array stands; each block is its own resolved position over the
store, and the whole working set is bounded at 8 MiB.** Bochs is where the conversion was hardest,
and it was finished last, in two stages, both on the record. Stage A
landed pages in the store at sync points but still allocated guest RAM
as one flat host array — a partial strip, disclosed as such at the
time. The completion (build record §10) removed the array:
`init_memory` no longer allocates the RAM vector at all — it engages
the field store first and **panics by name rather than falling back**
if the store cannot be opened — and allocates only the ROM/bogus tail.
Each memory block is an individually resolved buffer over the store,
filled from the store when first touched, bounded by an **8 MiB
working-set cap**, and landed back page by page under
`sys/page/<page-hex>` when evicted and at the sync point, where a
sweep through the core's own accessor lands or confirms every non-rest
page. The Bochs child process links the field layer itself and opens
the store; the session reloads its own store handle before adopting
pages, so no process lands over another's payloads (build record
§10.1, §10.3).

**What rides the same field.** **The constitution counts 356: 4 field
GPUs + 96 field cores + 256 aux. The gate stands at 0.5618. The
intervals are open at zero: steps from 1, phases in (0, 2π],
coherence in (0, 1].** Around the memory conversion, the same
discipline was carried through the whole machine: device and MMIO
transactions resolve across the **356-unit constitution** (4 field
GPUs, 96 field cores, 256 aux); machine-state dynamics run on Eq 1 and
the Eq 2 emergence gate at **0.5618**, evaluated in direct form on the
four field Omega GPUs; and **zero does not exist** in the machine —
steps start at 1, phases live in (0, 2π], coherence lives in (0, 1],
and an all-zero page is the resting waveform, never landed (final
report §2; build record §10.3). The field layer itself was never
edited: `field_layer.py` stands byte-identical, md5
`29458ebe5af20dee81f8d09396ff1ad3`, and the C adapter implements the
identical model against the identical store format, cross-verified in
both directions by the battery (final report §2; battery register,
below).

**Snapshots** **are positions, not executions.** Snapshots follow from the model for free: a snapshot is the region
directory plus the core state, landed as one field payload; restoring
swaps the directory and never re-executes (README, "Driven by an
agent").

## What this paper does not claim

**The boundary of the figure: construction here, evidence in Paper
Two. What is not built is not claimed.**

The conversion's *evidence* — that the guests cannot tell, and what
the residence costs and buys — is Paper Two's subject, with its
figures. This paper claims the construction only: three cores, one
store, addressing in the process and payloads in the field, with the
strip completed on every core including the system core. No
production kernel has been booted in the Loom, and no run on Windows
or on the field computer is claimed anywhere in this project's record
(README, "Not claimed").
# **SOUL VECTOR TECH — SELF-FUNDED LAB**
