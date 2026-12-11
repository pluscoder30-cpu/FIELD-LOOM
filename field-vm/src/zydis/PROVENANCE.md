# Provenance — Zydis (stage 5 combine, rank 3)

Vendored 2026-12-08 for the FIELD LOOM™ agent protocol's `disasm`
trace/diagnose command. Zydis is a trace/diagnose tool only; it is
**not** in any core's execution hot path.

| File | What | Size | SHA-256 |
|---|---|---|---|
| `Zydis.c` | Zydis 4.1.1 amalgamated source (Zydis + Zycore combined) | 11,919,597 B | `3c9e238e27f56f26d100a9715c064356ec4fbb9c598f58fce50ef77a2527e180` |
| `Zydis.h` | Zydis 4.1.1 amalgamated header | 409,550 B | `26920ccfc15f17f3d86c2c5072df4b202eaa4273c34bd6c9f638beb1a1bcb983` |
| `LICENSE` | Upstream MIT licence, byte-identical | 1,122 B | — |

- **Upstream:** zyantific/zydis, release **v4.1.1**,
  https://github.com/zyantific/zydis
- **How the amalgamated distribution was obtained:** the v4.1.1
  release publishes no amalgamated asset, so the two files were
  generated from the pinned v4.1.1 source tree (cloned with its
  `dependencies/zycore` submodule at `0b2432ced0884fd152b471d97ecf0258ff4d859f`)
  using upstream's own generator, `assets/amalgamate.py` — the
  documented way the amalgamated distribution is produced
  (upstream README, "Amalgamated distribution"). The generated
  files are unmodified.
- **Licence: MIT** — `LICENSE` beside the sources; the licence
  text is also embedded at the head of both amalgamated files.
- **Use in this tree:** compiled once into the agent binary and
  called only from the `disasm` protocol command
  (`field-vm/src/disasm.c`), which decodes explicit hex bytes or
  bytes read from a live x86_64 (blink) session's memory.
  Battery check: `disasm-known-instructions`.
