# DRIVE CARD — FIELD LOOM™ in one page

The quick reference. The README is the book; `AGENT-MANUAL.md` is
the full operator's manual; this card is what you keep open while
driving.

**The one rule that prevents most confusion: a fresh field store
for every run.** Set `FIELD_STORE_DIR` to a new directory per
session (the examples use `./store-run1`); a reused store is a
different, supported mode — but a fresh one is the baseline every
recorded result was measured against.

## Build (one command per platform)

```sh
./build.sh            # Linux / macOS — checks prerequisites, builds, verifies
build-windows.cmd     # Windows (MinGW-w64) — same shape; not yet run on Windows
```

Success ends with `BUILD OK` (the build runs the package
verification itself). `./build.sh battery` runs the full
57-check battery instead.

## Start the agent

```sh
./field-loom.sh                   # launcher: package root + fresh store, agent live
./field-loom.sh gui               # the desktop GUI
export FIELD_STORE_DIR=$PWD/store-run1
./build/field-vm agent            # resident: one JSON command per line
./build/field-vm agent --once '{"cmd":"diagnose"}'   # one-shot
```

Run from the package root — `diagnose` finds the field layer by
its path relative to here.

## The exact commands, per core

Boot (one per session; a second boot replaces the session):

```json
{"cmd":"boot","image":"workloads/w1.bin"}
{"cmd":"boot","image":"workloads/Image","ram":67108864}
{"cmd":"boot","core":"x86_64","image":"workloads/x64/x2-glibc.elf"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/lmtest.img"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/lmtest.img","firmware":"seabios"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/sysboot.img","halt_marker":"SYSBOOT PASS"}
{"cmd":"boot","core":"x86_64sys","image":"workloads/sys/sysboot.img","ram":134217728,"halt_marker":"SYSBOOT PASS"}
```

Shuttle boot extras: `"ram"` (bytes; default 32 MiB),
`"halt_marker"` (the serial line that ends the run; default
`"LMTEST PASS"`), `"media":"cdrom"` (boot an ISO — first hop
verified, see AGENT-MANUAL §5). Disk geometry is derived from
the image; nothing to configure.

Run / state / snapshot / diagnose / halt (same on every core):

```json
{"cmd":"run","steps":1000000}
{"cmd":"state"}
{"cmd":"snapshot","name":"s1"}
{"cmd":"restore","name":"s1"}
{"cmd":"diagnose"}
{"cmd":"gpus"}
{"cmd":"stats"}
{"cmd":"read","addr":8192,"len":16}
{"cmd":"write","addr":8192,"data_hex":"deadbeefcafe"}
{"cmd":"halt"}
```

Shuttle console (x86_64sys only — type at the guest, read it back):

```json
{"cmd":"console_input","data":"root\r"}
{"cmd":"run"}
{"cmd":"console_read","offset":0,"len":4096}
```

One-shot with several steps — `batch` carries them in one call:

```sh
./build/field-vm agent --once '{"cmd":"batch","commands":[{"cmd":"boot","image":"workloads/w1.bin"},{"cmd":"run","steps":10000000},{"cmd":"state"}]}'
```

## The GUI

```sh
python3 gui/field_loom_gui.py
```

Same store rule: the GUI uses the store under its own session
directory; its log lands in `gui/logs/`.

## If it looks wrong

- `diagnose` first — nine stages, each names what it found.
- `LAYER_NOT_FOUND` from diagnose: you are not running from the
  package root.
- A Shuttle boot that will not start on Windows is the build
  refusing by name (`core_unavailable`): the Shuttle is
  Linux-only in this build.
- Verify the whole package in one run: `python3 checks/verify_package.py`
