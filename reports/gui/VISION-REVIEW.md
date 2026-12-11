# FIELD LOOM™ GUI — vision review (stage 4, 2026-12-08)

Reviewer: the stage-4 builder, reviewing its own screenshots.
Subject: `gui/field_loom_gui.py` (single-file tkinter, stdlib only),
driving the resident agent daemon (`build/field-vm agent`) — the
only control surface since the web UI was removed in stage 3.

## Screenshot route (what was actually used)

No xdotool, ImageMagick, scrot, or xwd exists on this machine.
Working route, found and verified: **Xvfb + python-xlib +
Pillow** — the GUI ran under `xvfb-run` (virtual screen
1600x1050x24); a small helper (`Xlib` root-window `get_image` on
the window's own geometry from `winfo_rootx/rooty/width/height`)
converted the X image to a PNG via PIL's `BGRX` raw decoder.
python-xlib was pip-installed into the user site-packages for
this review only; the GUI itself needs nothing beyond the
standard library. Every screenshot below was read back with the
image reader and judged from the pixels, not from the code.

## Captures (all from one scripted session, the final driver run)

| File | State shown |
|---|---|
| `1-diagnosis.png` | Launch: automatic two-pass diagnosis complete — 9 protocol stages + x86_64sys probe rows, all pass; Boot panel idle below |
| `2-linux-session.png` | RISC-V Linux booted (`workloads/Image`), 4M steps run: kernel boot log streaming in the console, State tab populated (pc, cycles, step 3908, coherence 1.000000, emergence 2.542057, phase, gate open) |
| `3-lmtest-session.png` | x86_64sys LMTEST booted and run to the full transcript in the console, ending `LMTEST PASS 228d5a18db560325`; State shows core x86_64sys, exited, 121 pages in field |
| `4-memory-panel.png` | Memory tab after a panel write/read of `deadbeefcafe` @8192 on the W1 session (hex dump + ASCII shown); W1 UART output in the console above |
| `5-raw-command.png` | Raw tab: `{"cmd": "state"}` sent, pretty-printed raw JSON response (pc + register file) |
| `6-gpu-panel.png` | Field GPUs tab: four units with job counts, class routing (eq1/eq2/phase/carrier → units 0–3 with field addresses), digest-job count and the rate surface |
| `7-logs-viewer.png` | Logs tab: past session logs listed, the current session's log open in the read-only pane |

## What changed across iterations, and why

1. **Diagnosis overflow (run 1).** The 13-row checklist, rendered
   at full detail, pushed the Boot panel entirely off the bottom
   of the window — the operator could diagnose but not boot.
   Fixed in two steps: detail lines truncated, then the checklist
   moved into a fixed-height scrolling region inside its panel.
   Final state (shot 1): diagnosis, note line, re-run button and
   the complete Boot panel are all on screen at once.
2. **Stale state across cores (run 3).** After switching from
   RISC-V to x86_64sys, the State tab still showed the RISC-V
   pc/cycles, which the sys core's responses don't carry — a
   wrong readout, worse than none. Boot now clears the state
   panel first (shot 3 shows `—` for pc/cycles, real values for
   what the sys core reports).
3. **The invisible console (runs 1–4, the real bug).** Linux
   runs completed and the session log recorded the UART text,
   yet the console pane stayed empty. Root cause, isolated with
   a minimal reproduction: the guest UART stream begins with a
   **NUL byte**, and a NUL silently truncates a string at the
   Tcl boundary — the entire insert vanished, no error anywhere.
   (The same NULs made the session log read as "binary" to
   grep.) Fix: `uart_text()` now strips NUL and other C0 control
   characters (keeping `\n`, `\t`) once, centrally, so the
   console, the log, and every other surface get clean text.
   Shot 2 shows the result: the full kernel log.
4. **Memory hex dump gutter (run 5).** A short final chunk was
   padded to the full 47-char hex column, leaving its ASCII
   floating far from its bytes. Padding now applies only to
   full 16-byte rows.

## Findings recorded, not fixed here (outside the GUI's remit)

- **Reused field stores fault the system core.** A GUI session
  pointed at the repo-default store worked once, then every
  later x86_64sys boot/probe faulted: the sys core's staging
  directory (`<store>.sys-stage`) keeps a stale Bochs image
  lock, and the next run panics (`Identify: Sector Size of 0`).
  Fresh stores always work. The GUI therefore follows the
  battery/demo pattern — one fresh store per session, under
  `gui/stores/`, kept on disk — and this note is the record of
  why. The underlying stale-lock behaviour is a VM-side wart
  for a later stage.
- **Guest UART at 2M steps is legitimately empty** on the Linux
  image (first output lands between 2M and 4M steps); not a GUI
  defect — verified against the raw protocol responses.

## Addendum (2026-12-08, stage-7 review relay round 1 — R1-3)

`6-gpu-panel.png` was re-captured after the R1-3 fix: the `gpus`
surface no longer reports coherence/phase of exactly 0 for units
that have not served a job class — per-unit last values now start
at the resting values (coherence 1.0; phase = the phi walk's phase
at the resting step, `fm_phase_at(1)` ≈ 4.341574) in
`field_gpu.c`'s context initialisation, and the re-captured panel
shows exactly that (units 0/1/3 at the resting phase, unit 2 at
its served phase value; coherence 1 on all four units). The GUI
itself needed no change — it renders the protocol's values, which
are now correct at the source.

## Honest final assessment

The window reads as one designed surface, not a toolkit demo:
the emblem sits in the header at native colours, the indigo/gold
palette is consistent across panels, tabs, entries and buttons,
type is even, and nothing overlaps or clips at 1320x900. The
diagnosis checklist is the densest element; its detail lines
truncate mid-word in a few rows, which is the one place the
finish is merely good rather than clean — accepted, because the
full detail text is always in the session log. Everything the
protocol can do is reachable, the console is genuinely live,
and the headless verification (17/17, see the stage report)
drove the GUI's own handlers end to end: diagnosis → Linux →
LMTEST PASS → memory write/read → raw command → GPU render →
log written and listed. Verdict: professional grade, shippable
as the stage-4 deliverable; the two findings above are the
honest remainder.
