# Notice

**FIELD LOOM™** — the field virtual machine. A project of
Chris Ayotte, Galactic Phi Federation (livingphiphysics.com).
First use and this record: 2026-12-08. *(This notice was added
at release staging, 2026-12-10, in the form of the shield
project's standing NOTICE; the project's own documents are
otherwise as they stand.)*

- **License.** This work is under the Dual License — see
  `LICENSE` in this directory. Read it before any use.
- **Trademarks.** "FIELD LOOM" and "PHI SHUTTLE", and the emblem
  at `trademark/field-loom-emblem.png`, are trademarks of
  Chris Ayotte / Galactic Phi Federation, asserted by use — see
  `trademark/TRADEMARK.md`. ™ is a claim by use, not a
  registration; the registered-trademark symbol is neither used
  nor implied.

## Used inside this work

FIELD LOOM is built on the Licensor's own field work — the
byte-identical field layer v2, the 356-unit constitution
dispatch, and the field Omega GPUs — and converts three upstream
emulator cores, each retained in pristine form under `pristine/`
with its own license file, and each keeping its own name and
attribution everywhere it appears:

- **mini-rv32ima** — the RISC-V core's upstream. Copyright
  (c) 2022 CNLohr, MIT License (`pristine/mini-rv32ima/LICENSE`;
  the upstream license text also stands at
  `field-vm/src/UPSTREAM-LICENSE`). Converted at `field-vm/src/`
  — upstream decode/execute line for line; the RISC-V diff is
  56 lines as the tree now stands (46 at the conversion; the
  L-S1 repair's deletion of the flat fallback macro family
  accounts for the rest).
- **blink** — the x86_64 user-mode core's upstream, by Justin
  Alexander Roberts Tunney (jart). ISC License
  (`pristine/blink/LICENSE`). Vendored and converted at
  `field-vm/src/blink/` (two hook hunks).
- **Bochs 3.1** — the x86_64 system core's upstream, released
  under the GNU Lesser General Public License v2.1
  (`pristine/bochs-3.1/LICENSE`). Converted at
  `field-vm/src/bochs/` as the system core whose component name
  is PHI SHUTTLE™.
- **SeaBIOS 1.16.3 and SeaVGABIOS** — LGPL-3 firmware, carried
  as prebuilt ROM payloads at `field-vm/src/bochs/firmware/`,
  alongside Bochs' own BIOS/VGABIOS payloads; either firmware's
  payloads land in the field store at boot.
- **Zydis 4.1.1** — MIT, amalgamated at `field-vm/src/zydis/`;
  backs the agent protocol's `disasm` command only, in no core's
  hot path.

Upstream projects keep their own names, licenses, and
attribution. What is the Licensor's — the conversions, the field
addressing, the constitution, the dynamics, the protocol, and
the front end — is the Work, under the Dual License (`LICENSE`).
