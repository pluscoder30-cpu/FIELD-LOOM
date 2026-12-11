# Trademark — FIELD LOOM™

**Owner:** Chris Ayotte / Galactic Phi Federation (livingphiphysics.com)
**First use:** 2026-12-08
**Status:** ™ asserted by use from the first-use date. Registration
with CIPO is a separate filing and has **not** been made. The
registered-trademark symbol is not used anywhere in this project
and must not be used unless and until a registration issues.

## The marks

This project carries three marks: the coined system name, the
emblem, and the coined component name PHI SHUTTLE™ for the
combined x86_64 system core. Together they cover the whole of
the work — the virtual machine system, all three of its cores,
the field addressing it runs on, the dispatch constitution,
the agent protocol, the disassembly tooling, and the front end
(the Python GUI).

### 1. FIELD LOOM™ — the system name (wordmark)

The coined name of the field virtual machine itself (repository
`FIELD-LOOM`).

**Rationale.** A loom weaves: warp threads held under tension,
a weft worked through them, and a fabric that exists only because
every thread is held in relation to every other. This machine is
built the same way. Guest memory is not held in the process —
payloads live in the field store, and the process holds only
**addressing**: 256-bit field addresses, one per region or page,
over the byte-identical field layer. The **356-unit constitution**
is the thread set the machine is woven on — four field GPUs, 96
field cores, 256 auxiliary units — and every device transaction,
every dispatch, every state change is worked through it. The
guests that come off this loom — a RISC-V Linux machine and an
x86_64 machine, byte-identical in behaviour to the stock machines
they were converted from — are the fabric: whole computers woven
out of field addressing instead of cut from a flat array of RAM.
*Loom* also keeps the owner's register: the Federation's field
internet is modelled on a woven web, and the machine is woven on
the same principle. The name therefore carries the system's nature
(a machine woven, not assembled) and its foundation (the field)
in two words.

### 2. PHI SHUTTLE™ — the system-core component name (wordmark)

**Owner:** Chris Ayotte / Galactic Phi Federation (livingphiphysics.com)
**First use:** 2026-12-08
**Status:** ™ asserted by use from the first-use date. Registration
with CIPO is a separate filing and has **not** been made. The
registered-trademark symbol is not used for this mark anywhere in
this project and must not be used unless and until a registration
issues.

The coined component name of the combined x86_64 system core
(protocol id `x86_64sys`): the Bochs 3.1 conversion, the
SeaBIOS/SeaVGABIOS firmware options, and the Zydis disassembly
tooling, under one component name.

**Rationale.** On a loom, the shuttle is the one part that passes
through the shed on every pass, carrying the weft thread across
the warp and back — nothing is woven without it crossing. This
core is that part of FIELD LOOM™: every boot passes through it,
and it is what carries the guest across — firmware, disk image
and guest pages are carried from the field store into execution
and carried back to the store at every sync point; it is the
crossing point between the field and a running machine. PHI +
the working part's plain name, in the same register as FIELD
LOOM™. The name names the combination only — Bochs, SeaBIOS and
Zydis keep their own names and attribution everywhere they
appear.

### 3. The emblem (design mark)

`trademark/field-loom-emblem.png` — the project's emblem, used
with the wordmark. It is reproduced as issued: not redrawn, not
cropped, not recoloured.

## The naming decision (recorded 2026-12-08)

The name was settled on 2026-12-08, when the completed machine
was given its trademark, its license, and its repository staging
in one pass. **FIELD LOOM** names the system itself, for the
technical record and the public alike — there is no separate
public name for this project. The repository name `FIELD-LOOM` is
the same name in repository form; it is recorded as the project's
public/repository name. The repository was created by Chris Ayotte
on GitHub on 2026-12-09 and stands live; this record is pushed into
it from this side only on the author's word, and publication
happens only on the author's word.

## What the marks cover

The marks are claimed for the whole of this project and its
outputs, including:

- the virtual machine system and its method — guest machines run
  on field addressing, with payloads resident in the field store
  and the process holding addressing only (the holographic memory
  model), as built in this project;
- all three cores: the RISC-V core converted from mini-rv32ima,
  the x86_64 user-mode core converted from blink, and the
  x86_64 system core PHI SHUTTLE™ (the Bochs 3.1 conversion
  combined with the SeaBIOS/SeaVGABIOS firmware options and the
  Zydis disassembly tooling), each as converted (the conversions,
  the hooks and glue, and the field memory path);
- the firmware payloads as landed and booted by the machine
  (Bochs' own BIOS/VGABIOS and the SeaBIOS/SeaVGABIOS ROMs, as
  field payloads under `sys/firmware/*`);
- the disassembly tooling (the protocol's `disasm` command and
  its Zydis backing, as a trace/diagnose surface);
- the field addressing layer as used here — the byte-identical
  field layer v2 and the C adapter that speaks its store format;
- the 356-unit constitution dispatch, and the four field Omega
  GPU units served through it;
- the field dynamics as applied to machine state — Eq 1 and the
  Eq 2 emergence gate, in their direct forms;
- the agent protocol (`field-vm agent`) and the boot diagnostics;
- the front end — the Python GUI (`gui/field_loom_gui.py`) over the agent protocol;
- the checks and their records (`checks/` — the verification
  battery and its results), the workloads and baselines, the
  tools, and the reports (`reports/` — the final report, the
  baseline records, the x86_64 core evaluation, and the
  direct-form derivations);
- the project name and repository name (`FIELD-LOOM`);
- the emblem, in all sizes and reproductions.

## Usage rules

- On first use in any document, each wordmark carries ™:
  **FIELD LOOM™**, **PHI SHUTTLE™**. Later uses in the same
  document may drop the symbol.
- The wordmark is written in capitals: "FIELD LOOM".
- The emblem is reproduced as issued: not redrawn, not cropped,
  not recoloured.
- The ™ symbol asserts a claim by use. It is not a registration,
  and nothing in this project represents it as one.
- "Field", "virtual machine", and "loom" are descriptive words
  and remain free for anyone's descriptive use; the marks are the
  name and the emblem as wholes.
- Use of the marks in the work itself is governed by the project's
  Dual License (`LICENSE`) as it applies to the Work; the marks
  identify the owner's work and are not licensed away by the
  document license.
