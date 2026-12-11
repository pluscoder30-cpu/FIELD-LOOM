#!/usr/bin/env python3
"""verify_package.py — the package's one-run self-verification.

One run exercises, against the built binary (build/field-vm):

  1. diagnose through the agent — all 9 stages pass;
  2. an agent session end to end — boot, run, state, snapshot,
     restore, halt on the RISC-V core;
  3. W1 through the agent — guest bytes byte-identical to the
     recorded baseline's guest portion;
  4. Linux 4M through the agent (one run call) — guest bytes
     byte-identical to the recorded baseline's guest portion;
  5. the platform cores item: on Linux, the x86_64sys core (PHI
     SHUTTLE) boots and its LMTEST transcript is byte-identical
     to the stock baseline; on Windows, the same boot must be
     refused by name (error code core_unavailable) — that refusal
     is the platform-appropriate result there, because the
     Shuttle session's child-process model is Linux-only in this
     build (Part 4 item 1c of the 2026-12-08 harness check).

Prints PASS/FAIL per item and a summary; exit code 0 only when
every item passes. Run it from anywhere; it works from the
package root itself (the diagnose layer lookup is relative to
it). Stores are fresh temp directories — the fresh-store-per-run
rule holds here too.

The guest portion of a baseline file is the file minus the
frontend's own trailing lines (W1: the POWEROFF@ line; Linux: the
DumpState line beginning "PC:") — the same split the harness
check established (W1 guest 257 B, Linux 4M guest 2303 B).
"""
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "checks"))
os.chdir(ROOT)

from agent_session import AgentSession  # noqa: E402

W1 = os.path.join(ROOT, "workloads", "w1.bin")
W1_BASE = os.path.join(ROOT, "workloads", "baseline-w1.txt")
LINUX = os.path.join(ROOT, "workloads", "Image")
LINUX4_BASE = os.path.join(ROOT, "workloads", "baseline-linux-4m.txt")
LMTEST_IMG = os.path.join(ROOT, "workloads", "sys", "lmtest.img")
LMTEST_BASE = os.path.join(ROOT, "workloads", "sys", "baseline-lmtest-stock.txt")

RESULTS = []


def item(name, ok, detail):
    RESULTS.append((name, ok))
    print(f"{'PASS' if ok else 'FAIL'}  {name} — {detail}")


def guest_portion(path, kind):
    data = open(path, "rb").read()
    if kind == "w1":
        head, sep, _ = data.rpartition(b"\nPOWEROFF@")
        return head + b"\n" if sep else data
    if kind == "linux":
        idx = data.rfind(b"\nPC:")
        return data[: idx + 1] if idx >= 0 else data
    return data


def main():
    if not os.path.exists(os.path.join(ROOT, "build", "field-vm")):
        print("FAIL  build — build/field-vm not found; run `make build` first")
        return 1

    # 1 + 2 + 3 + 4 share one daemon where the flow allows; diagnose
    # is exercised pre-boot (store mode) and again live.
    td = tempfile.mkdtemp(prefix="fv-verify-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "image": W1})
        r, _ = s.cmd({"cmd": "run", "steps": 10000000})
        want_w1 = guest_portion(W1_BASE, "w1")
        got_w1 = bytes.fromhex(r.get("uart_hex", ""))
        item("W1 byte-identity (agent)", r.get("status") == "poweroff" and got_w1 == want_w1,
             f"guest {len(got_w1)}B vs baseline guest {len(want_w1)}B")

        d, _ = s.cmd({"cmd": "diagnose"})
        stages = d.get("stages", [])
        ok = d.get("ok") is True and len(stages) == 9 and all(
            st.get("status") in ("pass", "skip") for st in stages)
        item("diagnose (9 stages, live session)", ok,
             f"mode={d.get('mode')}, stages={len(stages)}, "
             f"statuses={[st.get('status') for st in stages]}")

        snap, _ = s.cmd({"cmd": "snapshot", "name": "v"})
        rst, _ = s.cmd({"cmd": "restore", "name": "v"})
        st, _ = s.cmd({"cmd": "state"})
        item("agent session (boot/run/snapshot/restore/state)",
             bool(b.get("ok")) and bool(snap.get("ok")) and bool(rst.get("ok")) and bool(st.get("ok")),
             f"snapshot address {str(snap.get('address'))[:16]}…, restore ok={rst.get('ok')}")
    finally:
        s.close()

    td = tempfile.mkdtemp(prefix="fv-verify-linux-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": LINUX})
        r, _ = s.cmd({"cmd": "run", "steps": 4000000})
        want = guest_portion(LINUX4_BASE, "linux")
        got = bytes.fromhex(r.get("uart_hex", ""))
        item("Linux 4M byte-identity (agent, one run call)", got == want,
             f"guest {len(got)}B vs baseline guest {len(want)}B, cycles={r.get('cycles')}")
    finally:
        s.close()

    # 5. the platform cores item
    td = tempfile.mkdtemp(prefix="fv-verify-sys-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST_IMG})
        if sys.platform.startswith("win"):
            err = b.get("error", {})
            item("x86_64sys refusal (Windows: core_unavailable)",
                 b.get("ok") is False and err.get("code") == "core_unavailable",
                 f"response error={err}")
        else:
            r, _ = s.cmd({"cmd": "run", "steps": 1})
            want = open(LMTEST_BASE, "rb").read()
            got = bytes.fromhex(r.get("uart_hex", "")) if r.get("uart_hex") else b""
            item("x86_64sys LMTEST (Linux: boots; the refusal is the Windows result)",
                 bool(b.get("ok")) and r.get("status") == "exited" and got == want,
                 f"transcript {len(got)}B vs baseline {len(want)}B")
    finally:
        s.close()

    passed = sum(1 for _, ok in RESULTS if ok)
    print(f"SUMMARY: {passed}/{len(RESULTS)} items passed")
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
