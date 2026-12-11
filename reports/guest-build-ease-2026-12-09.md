# FIELD LOOM™ — guest fix, build part, ease of use (2026-12-09)

The standalone summary of the work directed 2026-12-09 02:14 MST:
fix the Shuttle's guest part as far as it honestly goes here, add
a build part, and make the package easy to build and use from
Windows and from Linux. The full record is §38 of
`reports/FINAL-field-vm-report.md`. Every claim below carries its
evidence class: **run here** (executed and measured in this Linux
environment), **staged** (built/written, with its remaining steps
and proof bar named), or **unverified** (not run; stated plainly).

## Item 1 — the guest part

**Diagnosis (run here).** What blocked a real guest on PHI
SHUTTLE™ was not the converted Bochs device contract (ATA / PIT /
PIC / VGA / PCI are all carried) but the session around it: the
generated machine was LMTEST-shaped — 32 MB RAM hardcoded, disk
geometry hardcoded to LMTEST's 32/16/63, the run's endpoint the
literal line "LMTEST PASS" or the 90 s timeout, and no way to
attach a CD-ROM.

**Stage landed (run here) — the session is generalized.**
`field-vm/src/syscore/sys_session.{h,c}` and the agent's
`x86_64sys` boot grew: `"ram"` (guest RAM in bytes, default
32 MiB, clamped 16 MiB–8 GiB, echoed as `ram_mb`), `"halt_marker"`
(the serial line that ends the run; default "LMTEST PASS"), a
clean child self-exit also ending the run as `exited`, disk
geometry **derived from the staged image's own size** (the
derivation reproduces LMTEST's 32/16/63 exactly, so its generated
configuration is unchanged), and `"media":"cdrom"` (the image
attached as the CD-ROM booted from, and as the hard disk).

**Stage landed (run here) — SYSBOOT, a real boot-chain guest.**
`workloads/sys/` gained a second authored guest: BIOS → MBR
(partition-table parse; EDD with a CHS fallback) → VBR → 16-bit
loader (E820 enumeration, kernel load) → 32-bit entry (paging
over the enumerated RAM) → 64-bit kernel (full PCI function
enumeration, ATA IDENTIFY + a 2048-sector digest read, RTC,
top-of-RAM page test, VGA), ending `SYSBOOT PASS <digest>`.
`checks/check_sysboot.py` — **7/7**: stock Bochs boots it to
PASS; the converted core's transcript is byte-identical to stock
with only the RTC line masked (the guest reads the host wall
clock by design; the line's format and the host date are
validated); the agent boots it under both firmwares with a named
marker; the generated bochsrc carries the derived geometry
(130/16/63 for the 32 MiB image); at `ram: 134217728` the
kernel's enumerated RAMTOP moves to 0x7ff0000 and PASS is
reached.

**Staged — the ISO's second hop.** The session boots
`workloads/sys/sysboot.iso` (ISO 9660 + El Torito hard-disk
emulation; builder beside it): **verified to the first hop** —
both BIOSes boot the disc and run the boot image's MBR (its
sign-on reaches the transcript). The chain's second hop under
emulation does not complete on either BIOS: EDD reads on the
emulated drive are refused, and the CHS fallback load does not
yield the VBR. *Remaining steps:* a probe build that reports the
emulated drive's parameters (INT 13h AH=08h / AH=48h) and the
bytes served at the candidate LBAs; fix the chain's addressing
under emulation (image-absolute vs partition-relative) from that
evidence; re-run the ISO boot. *Proof bar:* the agent boots
`sysboot.iso` with `"media":"cdrom"` to `SYSBOOT PASS` with
status `exited`, under both firmwares. Until that run exists the
ISO boot is first-hop only — not rounded up.

**Staged — a production-kernel guest.** No Linux (or other
production) kernel has been booted in the Loom. The session now
carries what such a boot needs from the harness side (RAM size,
geometry, marker, CD-ROM attach); what it still needs is a
bootloader-bearing image of that class and its run. *Proof bar:*
a bzImage-class image booted through the agent to its own
serial sign-on / login banner, transcript recorded, against the
stock core where the discipline requires identity. Not claimed
in any form until run.

## Item 2 — the build part

- `build.sh` (Linux/macOS) — **run here**: checks each
  prerequisite by name (make, gcc, g++, python3, zlib) and
  prints the exact install command per distro family (apt /
  dnf / pacman / apk) or `xcode-select --install` on macOS;
  builds; runs `checks/verify_package.py` as the build's own
  proof; `./build.sh battery` runs the full battery instead.
  Ends `BUILD OK`. The macOS path is the same Makefile build,
  **unverified** on macOS hardware.
- `build-windows.cmd` (Windows, MinGW-w64) — **written,
  unverified**: prerequisite check with the exact MSYS2 steps
  (`pacman -S mingw-w64-ucrt-x86_64-gcc
  mingw-w64-ucrt-x86_64-zlib`, UCRT64 bin on PATH), then the
  same source set and flags the verified Linux build uses
  (disasm/Zydis, the blink objects, the field-vm binary with
  `shim_windows.c`, `-lm -pthread -lz`), then the package
  verification, whose Windows item expects the Shuttle's
  `core_unavailable` refusal. It has **not been run on
  Windows**; it is labelled so in its own header, the manual,
  and the README. *Proof bar:* a run on a Windows machine
  ending in the verification's pass, with the Shuttle refusal
  as the cores item's result.
- The manual gained the build section (§2: prerequisites per
  platform, the one command, what success looks like) and the
  new boot parameters (§4) and guest state (§5, §10);
  DRIVE-CARD.md and README.md carry the one-command build and
  the launchers.

Footprint honesty: the build itself is a few minutes of ordinary
gcc/g++ work and well under the 1 GB design line of Chris's
machine; the Shuttle *guest* RAM is a boot parameter, not a
build cost.

## Item 3 — ease-of-use research, applied and rested

Sources consulted (web, read-only): the Bochs project's
packaging page (pkg.so); a CLI install-script pattern write-up
(reemus.dev); the `bin` portable-binary manager (marcosnils/bin,
GitHub); MSYS2 / MinGW-w64 install guides (msys2.org's Python
page; the networkupstools MSYS2 document).

Applied: one build script per platform with named prerequisite
checks and exact install commands (the install-script pattern);
portable-zip distribution with launchers that cd to the package
root and take a fresh store per run (`field-loom.sh`,
`field-loom.cmd` — the shell one **run here**: invoked from
outside the tree it entered the package root, created its fresh
store, and the agent answered a live `diagnose` — layer
integrity pass; the `.cmd` is **written, unverified**, like
the Windows build); the `python` vs `python3` pitfall on
Windows named in the scripts; per-distro install lines instead
of a generic "install a compiler".

Rested, with reasons: package-manager manifests (winget / brew /
apt packages) and prebuilt release binaries — this package's
distribution form is the source zip Chris carries; a manifest or
a binary release is a publishing step for a later word, not
something this pass invents.

## Battery and delivery

- Standing battery on the final tree: **57/57** (135.9 s,
  archived `checks/results-archive/battery-results-20261209T093654.json`).
  One earlier run under a filled /tmp came back 41/57 with
  "No space left on device" — the §37-named tmpfs fragility of
  this box, environmental, recorded in §38.
- `checks/verify_package.py`: **5/5**. `checks/check_sysboot.py`:
  **7/7**.
- New delivery archive: `field-vm-2026-12-09b.zip` (the
  2026-12-09 archive stays untouched as the prior delivery),
  verified from a clean extraction on the workspace disk:
  `./build.sh` → BUILD OK; battery **57/57** in the copy;
  `check_sysboot.py` **7/7** in the copy. (The copy's battery
  flaked twice on Shuttle checks while /tmp leaked temp stores
  from failed runs — landing writes failing into a filling
  512 MB tmpfs; with /tmp cleaned it passes in full, the same
  environmental class §37 recorded. The failing checks pass
  standalone in the copy.)
