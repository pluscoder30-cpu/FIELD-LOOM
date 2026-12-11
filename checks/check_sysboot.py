#!/usr/bin/env python3
"""check_sysboot.py — the SYSBOOT guest-stage verification.

SYSBOOT (workloads/sys/sysboot.img) is the multi-stage boot-chain
guest: MBR (self-relocating, partition-table parsing) -> VBR ->
16-bit loader (E820 enumeration) -> 64-bit kernel (PCI function
enumeration, ATA IDENTIFY + a 2048-sector read digest through the
controller, RTC via CMOS, top-of-RAM pattern test, VGA, PASS
line). It exists to prove the Shuttle session's general-guest
stage of 2026-12-09: derived disk geometry, boot-time guest RAM
("ram"), and a caller-named halt marker ("halt_marker") in place
of the LMTEST-only endpoint.

This check runs, and prints PASS/FAIL per item:

  1. stock Bochs (direct) boots SYSBOOT to its PASS line;
  2. converted Bochs (direct, same configuration) — transcript
     byte-identical to stock, with ONE masked field: the RTC
     line's clock reading (the guest reads the host wall clock
     by design; its format is validated, and its date must be
     the host's date, +/- one day at a midnight straddle);
  3. through the agent (fresh store): boot with
     "halt_marker":"SYSBOOT PASS" — run answers "exited", the
     transcript matches the direct converted run (RTC masked),
     and the staged bochsrc the session generated carries the
     derived geometry + megs the direct runs used;
  4. through the agent with firmware "seabios": run answers
     "exited" with the PASS line (SeaBIOS's own E820/PCI view
     may differ from Bochs BIOS's — no cross-firmware identity
     is claimed);
  5. through the agent with "ram":134217728 (128 MiB): the
     guest's RAMTOP line moves above the 32 MiB value and the
     PASS line is reached — the megs plumbing, guest-visible.

With --write-baseline, item 1's raw stock transcript is recorded
to workloads/sys/baseline-sysboot-stock.txt (the standing
baseline, LMTEST-style) before the comparisons run.

Run from anywhere; stores are fresh temp directories. The
direct runs' bochsrc values (megs 32; geometry derived by the
session's own rule — 63 spt, smallest fitting head count,
cylinders rounded down) are computed here from the image size;
item 3 asserts the session derived the same values.
"""
import os
import re
import signal
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "checks"))

from agent_session import AgentSession  # noqa: E402

IMG = os.path.join(ROOT, "workloads", "sys", "sysboot.img")
BASELINE = os.path.join(ROOT, "workloads", "sys", "baseline-sysboot-stock.txt")
STOCK_BOCHS = os.path.join(ROOT, "build", "bochs-stock", "bochs")
SYS_BOCHS = os.path.join(ROOT, "build", "bochs-sys", "bochs")
BIOS = os.path.join(ROOT, "pristine", "bochs-3.1", "bios", "BIOS-bochs-latest")
VGABIOS = os.path.join(ROOT, "pristine", "bochs-3.1", "bios",
                       "VGABIOS-lgpl", "VGABIOS-lgpl-latest.bin")
MARKER = "SYSBOOT PASS"
RTC_RE = re.compile(rb"RTC \d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}")

RESULTS = []


def item(name, ok, detail):
    RESULTS.append((name, ok))
    print(f"{'PASS' if ok else 'FAIL'}  {name} — {detail}")


def mask_rtc(data):
    return RTC_RE.sub(b"RTC <clock>", data)


def derive_geometry(path):
    sectors = (os.path.getsize(path) + 511) // 512
    for heads in (16, 32, 64, 128, 255):
        cyl = sectors // (heads * 63)
        if 1 <= cyl <= 65535:
            return cyl, heads, 63
    return 65535, 255, 63


def direct_run(bochs, workdir, label):
    cyl, heads, spt = derive_geometry(IMG)
    serial = os.path.join(workdir, f"serial-{label}.txt")
    bochsrc = os.path.join(workdir, f"bochsrc-{label}.txt")
    with open(bochsrc, "w") as f:
        f.write(
            "megs: 32\n"
            "cpu: model=corei7_sandy_bridge_2600k, count=1, "
            "ips=50000000, reset_on_triple_fault=1\n"
            f"romimage: file={BIOS}\n"
            f"vgaromimage: file={VGABIOS}\n"
            "display_library: nogui\n"
            "ata0: enabled=1, ioaddr1=0x1f0, ioaddr2=0x3f0, irq=14\n"
            f"ata0-master: type=disk, path=\"{IMG}\", mode=flat, "
            f"cylinders={cyl}, heads={heads}, spt={spt}\n"
            "boot: disk\n"
            f"com1: enabled=1, mode=file, dev={serial}\n"
            f"log: {os.path.join(workdir, 'bochs-' + label + '.log')}\n"
            "panic: action=ask\n"
            "error: action=report\n")
    env = dict(os.environ)
    env["FIELDVM_SYS_DUMP"] = os.path.join(workdir, f"dump-{label}")
    proc = subprocess.Popen([bochs, "-q", "-f", bochsrc],
                            stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL, env=env)
    data = b""
    deadline = time.time() + 90
    try:
        while time.time() < deadline:
            if os.path.exists(serial):
                data = open(serial, "rb").read()
                idx = data.find(MARKER.encode())
                if idx >= 0 and b"\n" in data[idx:]:
                    break  # the PASS line is complete
            if proc.poll() is not None:
                break
            time.sleep(0.2)
    finally:
        if proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
    if os.path.exists(serial):
        data = open(serial, "rb").read()
    lock = IMG + ".lock"
    if os.path.exists(lock):
        os.remove(lock)
    return data


def rtc_ok(data):
    m = RTC_RE.search(data)
    if not m:
        return False, "no RTC line"
    line = m.group(0).decode()
    date = line[4:14]
    import datetime
    today = datetime.date.today()
    ok_dates = {(today + datetime.timedelta(days=d)).isoformat()
                for d in (-1, 0, 1)}
    return date in ok_dates, f"RTC line '{line}', host date {today}"


def tmp_root():
    # Temp space on the workspace disk, NOT /tmp: a Shuttle
    # session's field store grows past 100 MB (the landed disk
    # image + pages), and /tmp on the build machine is a 512 MB
    # tmpfs — the exhaustion failure is recorded in the final
    # report (SS37). Everything this check makes is removed
    # again at the end.
    d = os.path.join(ROOT, "checks", ".tmp-sysboot")
    os.makedirs(d, exist_ok=True)
    return d


def main():
    write_baseline = "--write-baseline" in sys.argv
    for p in (STOCK_BOCHS, SYS_BOCHS):
        if not os.path.exists(p):
            print(f"FAIL  build — {p} not found; run `make build` first")
            return 1

    workdir = tempfile.mkdtemp(prefix="direct-", dir=tmp_root())

    stock = direct_run(STOCK_BOCHS, workdir, "stock")
    item("stock Bochs boots SYSBOOT to PASS",
         MARKER.encode() in stock and b"SYSBOOT ATAFAIL" not in stock,
         f"transcript {len(stock)}B")
    if write_baseline:
        with open(BASELINE, "wb") as f:
            f.write(stock)
        print(f"  baseline recorded: {BASELINE} ({len(stock)}B)")

    conv = direct_run(SYS_BOCHS, workdir, "sys")
    ok_rtc, rtc_detail = rtc_ok(conv)
    item("converted Bochs transcript == stock (RTC masked)",
         mask_rtc(conv) == mask_rtc(stock) and len(conv) > 0,
         f"converted {len(conv)}B vs stock {len(stock)}B; {rtc_detail}")
    item("RTC line format + host date", ok_rtc, rtc_detail)

    # 3. through the agent, default firmware, named marker
    td = tempfile.mkdtemp(prefix="agent-", dir=tmp_root())
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": IMG,
                      "halt_marker": MARKER})
        r, _ = s.cmd({"cmd": "run", "steps": 1})
        got = bytes.fromhex(r.get("uart_hex", "")) if r.get("uart_hex") else b""
        staged = open(os.path.join(td, "s.sys-stage", "bochsrc.txt")).read()
        cyl, heads, spt = derive_geometry(IMG)
        geom_ok = (f"cylinders={cyl}, heads={heads}, spt={spt}" in staged
                   and "megs: 32" in staged)
        item("agent boot+run (bochs-bios, halt_marker)",
             bool(b.get("ok")) and r.get("status") == "exited"
             and mask_rtc(got) == mask_rtc(conv),
             f"status={r.get('status')}, transcript {len(got)}B, "
             f"marker echoed={b.get('halt_marker')!r}")
        item("session bochsrc carries derived geometry + megs", geom_ok,
             f"expect cylinders={cyl}, heads={heads}, spt={spt}, megs: 32")
    finally:
        s.close()

    # 4. SeaBIOS through the agent
    td = tempfile.mkdtemp(prefix="seabios-", dir=tmp_root())
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": IMG,
                      "firmware": "seabios", "halt_marker": MARKER})
        r, _ = s.cmd({"cmd": "run", "steps": 1})
        got = bytes.fromhex(r.get("uart_hex", "")) if r.get("uart_hex") else b""
        item("agent boot+run (seabios, halt_marker)",
             bool(b.get("ok")) and r.get("status") == "exited"
             and MARKER.encode() in got,
             f"status={r.get('status')}, transcript {len(got)}B")
    finally:
        s.close()

    # 5. guest RAM through the agent: 128 MiB moves RAMTOP
    td = tempfile.mkdtemp(prefix="ram-", dir=tmp_root())
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": IMG,
                      "ram": 134217728, "halt_marker": MARKER})
        r, _ = s.cmd({"cmd": "run", "steps": 1})
        got = bytes.fromhex(r.get("uart_hex", "")) if r.get("uart_hex") else b""
        m = re.search(rb"RAMTOP=([0-9a-f]{8})", got)
        ramtop = int(m.group(1), 16) if m else 0
        item("agent boot+run (ram=128 MiB): RAMTOP moves, PASS reached",
             bool(b.get("ok")) and r.get("status") == "exited"
             and MARKER.encode() in got and ramtop > 0x2000000,
             f"status={r.get('status')}, RAMTOP={ramtop:#x}, "
             f"ram_mb echoed={b.get('ram_mb')}")
    finally:
        s.close()

    passed = sum(1 for _, ok in RESULTS if ok)
    print(f"SUMMARY: {passed}/{len(RESULTS)} items passed")
    import shutil
    shutil.rmtree(tmp_root(), ignore_errors=True)
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    sys.exit(main())
