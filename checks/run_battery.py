"""field-vm check battery — counted checks, run in parallel where
independent, one summary at the end.

    python3 checks/run_battery.py

Exit code 0 iff every check passes. Results are written to
checks/battery-results.json (the latest run, as before — other
checks and docs read that file). Every run is also archived to
checks/results-archive/battery-results-<timestamp>.json, with a
-FAILED suffix on a non-clean run, so a failed run's results are
preserved and are never overwritten by a later re-run (R2-2).
Measurement checks record their
numbers in the detail string (they feed the final report); a
measurement check passes on completion unless it also states a
bound.
"""
import datetime
import hashlib
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "field-vm", "src")
LAYER_DIR = os.path.join(ROOT, "field-vm", "field_layer_v2")
FIELD_VM = os.path.join(ROOT, "build", "field-vm")
BASELINE_BIN = os.path.join(ROOT, "build", "mini-rv32ima-baseline")
W1 = os.path.join(ROOT, "workloads", "w1.bin")
W1_BASE = os.path.join(ROOT, "workloads", "baseline-w1.txt")
LINUX = os.path.join(ROOT, "workloads", "Image")
LINUX4_BASE = os.path.join(ROOT, "workloads", "baseline-linux-4m.txt")
LINUX12_BASE = os.path.join(ROOT, "workloads", "baseline-linux-12m.txt")

sys.path.insert(0, LAYER_DIR)
sys.path.insert(0, os.path.join(ROOT, "checks"))
import field_layer as fl  # noqa: E402
from agent_session import AgentSession  # noqa: E402

PHI = (1.0 + math.sqrt(5.0)) / 2.0
THRESH = 0.5618


def run(cmd, env_extra=None, inp=None, timeout=300):
    env = dict(os.environ)
    if env_extra:
        env.update(env_extra)
    p = subprocess.run(cmd, capture_output=True, env=env, input=inp, timeout=timeout)
    return p.returncode, p.stdout, p.stderr


def frontend(binpath, image, count, store):
    rc, out, err = run([binpath, "-f", image, "-l", "-p", "-c", str(count)],
                       env_extra={"FIELD_STORE_DIR": store}, inp=b"", timeout=300)
    return rc, out


def memtool(store, *args):
    rc, out, err = run([FIELD_VM, "memtool", store, *args], timeout=120)
    if rc != 0:
        raise RuntimeError(f"memtool {args} rc={rc} err={err[:200]!r}")
    return out.decode().strip()


# ---------------------------------------------------------------- layer

def c_layer_md5():
    h = hashlib.md5(open(os.path.join(LAYER_DIR, "field_layer.py"), "rb").read()).hexdigest()
    return h == "29458ebe5af20dee81f8d09396ff1ad3", h


def c_layer_check_md5():
    h = hashlib.md5(open(os.path.join(LAYER_DIR, "check_field_layer_v2.py"), "rb").read()).hexdigest()
    return h == "22ac07b1f020dde362347008e8d04d03", h


def c_layer_self_check():
    td = tempfile.mkdtemp(prefix="fv-selfcheck-")
    rc, out, err = run([sys.executable, os.path.join(LAYER_DIR, "check_field_layer_v2.py")],
                       timeout=300)
    return rc == 0, f"rc={rc} tail={out.decode(errors='replace')[-120:]!r}"


def c_phase_agreement():
    td = tempfile.mkdtemp(prefix="fv-phase-")
    store = os.path.join(td, "s")
    bad = []
    for step in (1, 2, 3, 17, 528, 1000, 99999, 100000):
        cval = float(memtool(store, "phase", str(step)))
        pval = fl.phase_at(step)
        if abs(cval - pval) > 1e-12:
            bad.append((step, cval, pval))
    return not bad, f"8 steps sampled, mismatches={bad}"


def c_phase_never_zero():
    lo = min(fl.phase_at(s) for s in range(1, 100001))
    hi = max(fl.phase_at(s) for s in range(1, 100001))
    return lo > 0.0 and hi <= 2 * math.pi + 1e-12, f"phase range over 100k steps: ({lo:.6f}, {hi:.6f}]"


def c_cross_c_to_python():
    td = tempfile.mkdtemp(prefix="fv-x1-")
    store = os.path.join(td, "s")
    payload = bytes(range(256)) * 3 + b"field-vm"
    addr = memtool(store, "land", "cross-c", payload.hex())
    space = fl.FieldAddressSpace(store)
    got = space.resolve(addr)
    ok = got == payload and space.verify_address(addr) and abs(space.coherence(addr) - 1.0) < 1e-12
    return ok, f"addr={addr[:16]}... resolved {len(got)}B via python layer"


def c_cross_python_to_c():
    td = tempfile.mkdtemp(prefix="fv-x2-")
    store = os.path.join(td, "s")
    space = fl.FieldAddressSpace(store)
    payload = b"python lands, C resolves" * 7
    addr = space.land("cross-py", payload)
    got_hex = memtool(store, "resolve", addr)
    ver = memtool(store, "verify", addr)
    coh = float(memtool(store, "coherence", addr))
    ok = bytes.fromhex(got_hex) == payload and ver == "true" and abs(coh - 1.0) < 1e-12
    return ok, f"addr={addr[:16]}... verify={ver} coherence={coh}"


def c_tamper_detected():
    # The layer's tamper semantics, cross-verified C vs python:
    # resolve() refuses a tampered payload (digest check), and
    # coherence drops by the tampered fraction of carrier blocks.
    # (verify_address checks the addressing derivation on both
    # sides and stays true — that is the model's own split.)
    td = tempfile.mkdtemp(prefix="fv-tamper-")
    store = os.path.join(td, "s")
    space = fl.FieldAddressSpace(store)
    addr = space.land("victim", b"A" * 5000)  # 10 carrier blocks of 512
    entry = space.entry(addr)
    binpath = os.path.join(store, "field_payloads.bin")
    with open(binpath, "r+b") as f:
        f.seek(entry["offset"] + 100)
        f.write(b"\x42")
    rc, out, err = run([FIELD_VM, "memtool", store, "resolve", addr])
    coh_c = float(memtool(store, "coherence", addr))
    coh_py = space.coherence(addr)
    py_refused = False
    try:
        space.resolve(addr)
    except ValueError:
        py_refused = True
    ok1 = rc != 0 and py_refused and abs(coh_c - coh_py) < 1e-12 and abs(coh_c - 0.9) < 1e-9
    # now tamper one byte in every block: coherence must fall sub-threshold
    with open(binpath, "r+b") as f:
        for blk in range(10):
            f.seek(entry["offset"] + blk * 512 + 7)
            f.write(b"\x43")
    coh2_c = float(memtool(store, "coherence", addr))
    coh2_py = space.coherence(addr)
    ok2 = coh2_c < THRESH and abs(coh2_c - coh2_py) < 1e-12
    return ok1 and ok2, (f"1-byte tamper: C resolve refused (rc={rc}), python resolve refused, "
                         f"coherence {coh_c} both sides; all-block tamper: coherence {coh2_c} < {THRESH} both sides")


def c_dispatch_agreement():
    td = tempfile.mkdtemp(prefix="fv-disp-")
    store = os.path.join(td, "s")
    space = fl.FieldAddressSpace(store)
    kinds = {"field_gpu": 0, "field_core": 1, "field_aux": 2}
    bad = 0
    for i in range(120):
        addr = space.land(f"d{i}", f"payload-{i}".encode() * (i % 13 + 1))
        unit, kind, phase = memtool(store, "dispatch", addr).split()
        want = space.dispatch_unit(addr)
        if int(unit) != want["unit"] or kinds[want["kind"]] != int(kind) or abs(float(phase) - want["phase"]) > 1e-12:
            bad += 1
    return bad == 0, f"120 addresses: C dispatch == python dispatch, mismatches={bad}"


def c_dispatch_coverage():
    td = tempfile.mkdtemp(prefix="fv-cov-")
    space = fl.FieldAddressSpace(os.path.join(td, "s"))
    seen = set()
    kinds = set()
    for i in range(3560):
        addr = hashlib.sha256(f"cov-{i}".encode()).hexdigest()
        d = space.dispatch_unit(addr)
        seen.add(d["unit"])
        kinds.add(d["kind"])
    ok = len(seen) >= 350 and kinds == {"field_gpu", "field_core", "field_aux"}
    return ok, f"{len(seen)}/356 units hit over 3560 addresses, kinds={sorted(kinds)}"


def c_coherence_never_zero():
    td = tempfile.mkdtemp(prefix="fv-coh-")
    store = os.path.join(td, "s")
    space = fl.FieldAddressSpace(store)
    vals = []
    for payload in (b"", b"\x00", b"x", bytes(65536), os.urandom(1000)):
        addr = space.land(f"coh-{len(payload)}", payload)
        vals.append(space.coherence(addr))
    ok = all(0.0 < v <= 1.0 for v in vals)
    return ok, f"coherences={[round(v, 4) for v in vals]}"


def c_gate_values():
    td = tempfile.mkdtemp(prefix="fv-gate-")
    store = os.path.join(td, "s")
    e_open = float(memtool(store, "gate", "1.0", "1"))
    e_shut = float(memtool(store, "gate", "0.2", "1"))
    # the addendum's Eq 2, recomputed independently here
    def eq2(c, step):
        return (1.0 / (1.0 + math.exp(-(step + 5.0)))) * (c / THRESH) ** PHI
    ok = abs(e_open - eq2(1.0, 1)) < 1e-12 and abs(e_shut - eq2(0.2, 1)) < 1e-12 \
        and e_open > THRESH and e_shut < THRESH
    return ok, f"E(C=1)={e_open:.4f} (gate open), E(C=0.2)={e_shut:.4f} (gate closed)"


def c_eq1_recursion():
    def run_eq1(c0, agreement, steps=20000):
        c = c0
        lo = 1.0
        for _ in range(steps):
            psi = agreement * (1.0 - 1.0 / PHI) / PHI
            c = (1.0 / PHI) * c + PHI * psi
            lo = min(lo, c)
        return c, lo
    c1, lo1 = run_eq1(0.01, 1.0)
    c2, lo2 = run_eq1(1.0, 0.3)
    ok = abs(c1 - 1.0) < 1e-9 and abs(c2 - 0.3) < 1e-9 and lo1 > 0 and lo2 > 0
    return ok, f"Eq1 fixed points: agreement 1.0 -> C={c1:.6f}, 0.3 -> C={c2:.6f}, min seen {min(lo1, lo2):.4f} (never 0)"


# ---------------------------------------------------------------- equivalence

def c_baseline_w1_reproduced():
    td = tempfile.mkdtemp(prefix="fv-bw1-")
    rc, out = frontend(BASELINE_BIN, W1, 10000000, os.path.join(td, "s"))
    want = open(W1_BASE, "rb").read()
    return out == want, f"stock rerun vs recorded baseline: {len(out)}B {'identical' if out == want else 'DIFFER'}"


def c_converted_w1():
    td = tempfile.mkdtemp(prefix="fv-cw1-")
    rc, out = frontend(FIELD_VM, W1, 10000000, os.path.join(td, "s"))
    want = open(W1_BASE, "rb").read()
    return out == want, f"converted W1 vs baseline: {len(out)}B {'identical' if out == want else 'DIFFER'}"


def c_converted_w2_4m():
    td = tempfile.mkdtemp(prefix="fv-cw2-")
    rc, out = frontend(FIELD_VM, LINUX, 4000000, os.path.join(td, "s"))
    want = open(LINUX4_BASE, "rb").read()
    return out == want, f"converted Linux 4M vs baseline: {len(out)}B {'identical' if out == want else 'DIFFER'}"


def c_converted_w2_12m():
    td = tempfile.mkdtemp(prefix="fv-cw2b-")
    rc, out = frontend(FIELD_VM, LINUX, 12000000, os.path.join(td, "s"))
    want = open(LINUX12_BASE, "rb").read()
    return out == want, f"converted Linux 12M vs baseline: {len(out)}B {'identical' if out == want else 'DIFFER'}"


def c_converted_determinism():
    outs = []
    for i in range(2):
        td = tempfile.mkdtemp(prefix="fv-det-")
        rc, out = frontend(FIELD_VM, W1, 10000000, os.path.join(td, "s"))
        outs.append(out)
    return outs[0] == outs[1], "two converted W1 runs byte-identical"


def c_w1_transcript_values():
    td = tempfile.mkdtemp(prefix="fv-tv-")
    rc, out = frontend(FIELD_VM, W1, 10000000, os.path.join(td, "s"))
    text = out.decode()
    expect = {
        "MUL": "fbff5385", "MULH": "01b13114", "DIV": "00000000", "REM": "075bcd15",
        "DIV0": "ffffffff", "REM0": "075bcd15", "FIB": "00012511", "LB": "ffffff80",
        "LBU": "00000080", "LH": "ffff8001", "LHU": "00008001", "LW": "deadbeef",
        "AMOOLD": "0000006b", "CTR": "00001234", "MISA": "40401101", "SCR": "cafebabe",
        "ECALLS": "00000003", "TFIRED": "00000001",
    }
    # FIB cross-checked independently: fib(25) = 75025 = 0x12511
    assert 75025 == 0x12511
    bad = [k for k, v in expect.items() if f"{k}={v}" not in text]
    ok = not bad and "POWEROFF@0x000000000000135e" in text and "\nDONE\n" in text
    return ok, f"18 recorded values present, missing={bad}"


# ---------------------------------------------------------------- agent protocol

SCRIPT = [
    {"cmd": "boot", "image": W1},
    {"cmd": "run", "steps": 2000},
    {"cmd": "state"},
    {"cmd": "snapshot", "name": "a"},
    {"cmd": "write", "addr": 8192, "data_hex": "deadbeefcafe"},
    {"cmd": "read", "addr": 8192, "len": 6},
    {"cmd": "run", "steps": 100000},
    {"cmd": "restore", "name": "a"},
    {"cmd": "state"},
    {"cmd": "read", "addr": 8192, "len": 6},
]


def c_agent_e2e():
    td = tempfile.mkdtemp(prefix="fv-e2e-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        resps = [s.cmd(c)[0] for c in SCRIPT]
        if not all(r.get("ok") for r in resps):
            return False, f"a step failed: {[r.get('error') for r in resps if not r.get('ok')]}"
        if resps[5]["data_hex"] != "deadbeefcafe":
            return False, f"write/read mismatch: {resps[5]['data_hex']}"
        if resps[6]["status"] != "poweroff":
            return False, f"expected poweroff, got {resps[6]['status']}"
        snap_state, restored_state = resps[2], resps[8]
        same = all(snap_state[k] == restored_state[k] for k in ("pc", "cycles", "regs", "coherence"))
        if not same:
            return False, "restore did not reproduce the snapshot state"
        if resps[9]["data_hex"] == "deadbeefcafe":
            return False, "restore did not roll back the write"
        return True, "boot->run->inspect->snapshot->modify->run->restore->verify all ok; state and memory rolled back"
    finally:
        s.close()


def c_agent_determinism():
    outs = []
    for i in range(2):
        td = tempfile.mkdtemp(prefix="fv-adet-")
        s = AgentSession(os.path.join(td, "s"))
        try:
            outs.append([s.cmd(c)[0] for c in SCRIPT[:4]])
        finally:
            s.close()
    return outs[0] == outs[1], "same command sequence on two fresh stores -> identical responses (incl. field addresses)"


def c_agent_batch():
    td = tempfile.mkdtemp(prefix="fv-batch-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        r, _ = s.cmd({"cmd": "batch", "commands": [
            {"cmd": "run", "steps": 100}, {"cmd": "state"}, {"cmd": "stats"},
            {"cmd": "read", "addr": 0, "len": 4}, {"cmd": "sync"}]})
        ok1 = r.get("ok") and r.get("completed") == 5 and len(r.get("results", [])) == 5 \
            and all(x.get("ok") for x in r["results"])
        r2, _ = s.cmd({"cmd": "batch", "commands": [
            {"cmd": "run", "steps": 10}, {"cmd": "read", "addr": 999999999, "len": 4},
            {"cmd": "state"}]})
        ok2 = r2.get("ok") and r2.get("completed") == 2 and r2["results"][1].get("ok") is False
        return ok1 and ok2, f"5-command batch in one response (completed={r.get('completed')}); failing batch stops at {r2.get('completed')}/3"
    finally:
        s.close()


def c_agent_errors():
    td = tempfile.mkdtemp(prefix="fv-err-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        cases = []
        r, _ = s.cmd({"cmd": "run", "steps": 1})  # before boot
        cases.append(r)
        r = s.cmd_raw("this is not json")
        cases.append(r)
        s.cmd({"cmd": "boot", "image": W1})
        r, _ = s.cmd({"cmd": "nonsense"})
        cases.append(r)
        r, _ = s.cmd({"cmd": "read", "addr": 999999999, "len": 4})
        cases.append(r)
        ok = all(c.get("ok") is False and "code" in c.get("error", {}) and "message" in c.get("error", {})
                 for c in cases)
        return ok, f"4 error cases all structured: {[c['error']['code'] for c in cases]}"
    finally:
        s.close()


def c_daemon_persistence():
    td = tempfile.mkdtemp(prefix="fv-persist-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        r1, _ = s.cmd({"cmd": "run", "steps": 1000})
        r2, _ = s.cmd({"cmd": "run", "steps": 1000})
        ok = r1["cycles"] == "1000" and r2["cycles"] == "2000"
        return ok, f"cycles accumulate across calls in one daemon: {r1['cycles']} -> {r2['cycles']}"
    finally:
        s.close()


# ---------------------------------------------------------------- boot diagnostics

DIAG_STAGES = ["layer_integrity", "field_store_open", "registry_sync", "eq2_gate",
               "boot_image_landing", "dispatch_self_check", "first_steps_execution",
               "console_path", "field_gpus"]


def _stage(resp, name):
    for s in resp["stages"]:
        if s["name"] == name:
            return s
    raise AssertionError(f"stage {name} missing from diagnosis")


def c_diag_agent_healthy():
    td = tempfile.mkdtemp(prefix="fv-diag-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "diagnose", "image": W1})
        names = [x["name"] for x in r["stages"]]
        ok = r.get("ok") and r.get("diagnose") and names == DIAG_STAGES \
            and all(x["status"] == "pass" for x in r["stages"]) and r["failing_stage"] is None
        return ok, f"pre-boot diagnose: ok={r.get('ok')}, mode={r.get('mode')}, 9 stages in order, all pass"
    finally:
        s.close()


def c_diag_determinism():
    td = tempfile.mkdtemp(prefix="fv-diagdet-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r1, _ = s.cmd({"cmd": "diagnose", "image": W1})
        r2, _ = s.cmd({"cmd": "diagnose", "image": W1})
        return r1 == r2, "two diagnose runs on the same store and image -> identical reports (no wall-clock fields)"
    finally:
        s.close()


def c_diag_missing_image():
    td = tempfile.mkdtemp(prefix="fv-diagmiss-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "diagnose", "image": os.path.join(td, "nope.bin")})
        st = _stage(r, "boot_image_landing")
        ok = not r["ok"] and r["failing_stage"] == "boot_image_landing" and st["code"] == "IMAGE_UNREADABLE"
        return ok, f"nonexistent image -> failing stage boot_image_landing, code {st['code']}"
    finally:
        s.close()


def c_diag_truncated_image():
    td = tempfile.mkdtemp(prefix="fv-diagtrunc-")
    trunc = os.path.join(td, "w1-trunc.bin")
    with open(W1, "rb") as f:
        head = f.read(16)
    with open(trunc, "wb") as f:
        f.write(head)
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "diagnose", "image": trunc})
        land = _stage(r, "boot_image_landing")
        steps = _stage(r, "first_steps_execution")
        ok = not r["ok"] and land["status"] == "pass" and steps["status"] == "fail" \
            and steps["code"] == "EXECUTION_FAULT" and r["failing_stage"] == "first_steps_execution"
        return ok, (f"16-byte truncated W1 lands (stage pass) but faults in its first steps: "
                    f"failing stage first_steps_execution, code {steps['code']}")
    finally:
        s.close()


def c_diag_bad_store():
    td = tempfile.mkdtemp(prefix="fv-diagstore-")
    blocker = os.path.join(td, "afile")
    with open(blocker, "wb") as f:
        f.write(b"not a directory")
    rc, out, err = run([FIELD_VM, "diagnose", "--store", os.path.join(blocker, "store"),
                        "--image", W1], timeout=120)
    r = json.loads(out.decode())
    st = _stage(r, "field_store_open")
    ok = rc == 1 and not r["ok"] and r["failing_stage"] == "field_store_open" and st["code"] == "STORE_NOT_WRITABLE"
    return ok, f"store path under a regular file -> CLI exit {rc}, failing stage field_store_open, code {st['code']}"


def c_diag_tampered_layer():
    td = tempfile.mkdtemp(prefix="fv-diaglayer-")
    layer_copy = os.path.join(td, "layer")
    shutil.copytree(LAYER_DIR, layer_copy)
    with open(os.path.join(layer_copy, "field_layer.py"), "ab") as f:
        f.write(b"\n# tampered\n")
    rc, out, err = run([FIELD_VM, "diagnose", "--store", os.path.join(td, "s"), "--image", W1],
                       env_extra={"FIELD_LAYER_DIR": layer_copy}, timeout=120)
    r = json.loads(out.decode())
    st = _stage(r, "layer_integrity")
    ok = rc == 1 and not r["ok"] and r["failing_stage"] == "layer_integrity" and st["code"] == "LAYER_MD5_MISMATCH" \
        and st["values"]["field_layer_md5"] != "29458ebe5af20dee81f8d09396ff1ad3"
    return ok, f"tampered layer copy -> failing stage layer_integrity, code {st['code']}, measured md5 reported"
    # note: the real layer is untouched; only the copy was altered


def c_diag_boot_carries_diagnosis():
    td = tempfile.mkdtemp(prefix="fv-diagboot-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "boot", "image": os.path.join(td, "nope.bin")})
        diag = r.get("diagnosis", {})
        ok = r.get("ok") is False and r["error"]["code"] == "io_error" \
            and diag.get("failing_stage") == "boot_image_landing" \
            and _stage(diag, "boot_image_landing")["code"] == "IMAGE_UNREADABLE"
        return ok, "a failed boot returns the diagnosis with the failure: failing stage boot_image_landing, not a bare error"
    finally:
        s.close()


def c_diag_live_undisturbed():
    td = tempfile.mkdtemp(prefix="fv-diaglive-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        s.cmd({"cmd": "run", "steps": 500})
        before, _ = s.cmd({"cmd": "state"})
        r1, _ = s.cmd({"cmd": "diagnose"})
        r2, _ = s.cmd({"cmd": "diagnose", "image": W1})
        after, _ = s.cmd({"cmd": "state"})
        ok = r1["ok"] and r1["mode"] == "live" and r2["ok"] and r2["mode"] == "live+probe" and before == after
        return ok, "diagnose against a live session (and a live+probe diagnose) passes and the machine state is byte-identical before and after"
    finally:
        s.close()


def c_diag_cli_healthy():
    td = tempfile.mkdtemp(prefix="fv-diagcli-")
    rc, out, err = run([FIELD_VM, "diagnose", "--store", os.path.join(td, "s"), "--image", W1], timeout=120)
    r = json.loads(out.decode())
    ok = rc == 0 and r["ok"] and [x["name"] for x in r["stages"]] == DIAG_STAGES
    return ok, f"CLI diagnose on a fresh store + W1: exit {rc}, ok={r["ok"]}, 9 stages"


# ---------------------------------------------------------------- measurements

def c_snapshot_speed():
    # Workload with real re-execution cost: boot Linux, run 2M steps,
    # snapshot; run 1M more; restore. Restoring must be near-instant
    # relative to re-running the 2M steps from boot.
    td = tempfile.mkdtemp(prefix="fv-snapspeed-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": LINUX})
        _, t_run = s.cmd({"cmd": "run", "steps": 2000000})
        s.cmd({"cmd": "snapshot", "name": "t"})
        s.cmd({"cmd": "run", "steps": 1000000})
        r, t_restore = s.cmd({"cmd": "restore", "name": "t"})
        ok = r.get("ok") and r["cycles"] == "2000000" and t_restore < t_run / 10.0
        return ok, (f"restore {t_restore*1000:.1f} ms vs re-running 2M steps {t_run*1000:.0f} ms "
                    f"({t_run/max(t_restore,1e-9):.0f}x cheaper); restored cycles={r.get('cycles')}")
    finally:
        s.close()


def c_daemon_vs_restart():
    cmds = [{"cmd": "run", "steps": 500}, {"cmd": "state"}, {"cmd": "run", "steps": 500},
            {"cmd": "state"}, {"cmd": "stats"}]
    td = tempfile.mkdtemp(prefix="fv-dvr-")
    s = AgentSession(os.path.join(td, "s1"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        t0 = time.monotonic()
        for c in cmds:
            s.cmd(c)
        t_daemon = time.monotonic() - t0
    finally:
        s.close()
    t0 = time.monotonic()
    for i in range(len(cmds)):
        td2 = tempfile.mkdtemp(prefix="fv-dvr2-")
        s2 = AgentSession(os.path.join(td2, "s"))
        try:
            s2.cmd({"cmd": "boot", "image": W1})
            s2.cmd(cmds[i])
        finally:
            s2.close()
    t_restart = time.monotonic() - t0
    ok = t_daemon < t_restart
    return ok, f"5-command procedure: resident daemon {t_daemon*1000:.0f} ms vs fresh boot per command {t_restart*1000:.0f} ms"


def _timed_run(binpath, image, count, store):
    t0 = time.monotonic()
    rc, out = frontend(binpath, image, count, store)
    return time.monotonic() - t0, out


def c_execution_rate():
    td = tempfile.mkdtemp(prefix="fv-rate-")
    t_stock, out1 = _timed_run(BASELINE_BIN, LINUX, 12000000, os.path.join(td, "a"))
    t_conv, out2 = _timed_run(FIELD_VM, LINUX, 12000000, os.path.join(td, "b"))
    baseline = open(LINUX12_BASE, "rb").read()
    ok = out1 == out2 == baseline
    if ok:
        identity = "outputs identical"
    elif out1 != out2:
        identity = (f"outputs did not match: stock output ({len(out1)} B) "
                    f"differs from converted output ({len(out2)} B)")
    else:
        identity = (f"outputs did not match: stock and converted outputs agree "
                    f"({len(out1)} B) but differ from the Linux 12M baseline ({len(baseline)} B)")
    detail = (f"Linux 12M: stock {12e6/t_stock/1e6:.2f} Minstr/s ({t_stock:.2f}s), "
              f"converted {12e6/t_conv/1e6:.2f} Minstr/s ({t_conv:.2f}s), "
              f"ratio {t_stock/t_conv:.2f}x — converted pays field addressing per region crossing; {identity}")
    return ok, detail


def _rss(binpath, image, count, store):
    # A dedicated child process runs the binary and reports its own
    # child's ru_maxrss, so parallel battery children cannot pollute
    # the measurement.
    helper = (
        "import resource, subprocess, sys, os\n"
        "env = dict(os.environ); env['FIELD_STORE_DIR'] = sys.argv[4]\n"
        "subprocess.run([sys.argv[1], '-f', sys.argv[2], '-l', '-p', '-c', sys.argv[3]],"
        " env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)\n"
        "print(resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)\n"
    )
    p = subprocess.run([sys.executable, "-c", helper, binpath, image, str(count), store],
                       capture_output=True, timeout=300)
    return int(p.stdout.decode().strip())  # KiB on Linux


def c_footprint():
    td = tempfile.mkdtemp(prefix="fv-rss-")
    rss_stock = _rss(BASELINE_BIN, LINUX, 4000000, os.path.join(td, "a"))
    rss_conv = _rss(FIELD_VM, LINUX, 4000000, os.path.join(td, "b"))
    ok = 0 < rss_conv < rss_stock
    return ok, (f"max RSS on Linux 4M run: stock {rss_stock/1024:.1f} MiB (holds the 64 MiB RAM image) "
                f"vs converted {rss_conv/1024:.1f} MiB (addressing + 32-region resolution cache)")


# ------------------------------------------------- agent protocol (the only control surface)
# Converted 2026-12-08 (stage 3) from the removed web-UI
# checks: the underlying capabilities (boot/run/console/state/
# snapshot/restore/diagnose/halt, the gpus status, a Linux boot)
# all live in the agent protocol, so they are tested there now.
# The page check itself had no protocol equivalent -- the page
# is gone -- and was removed (see the final report, stage 3 entry).

def c_agent_full_surface():
    td = tempfile.mkdtemp(prefix="fv-proto1-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        boot, _ = s.cmd({"cmd": "boot", "image": W1})
        if not boot.get("ok"):
            return False, f"boot failed: {boot.get('error')}"
        run, _ = s.cmd({"cmd": "run", "steps": 2000})
        if not (run.get("ok") and run.get("status") == "running"):
            return False, f"run failed: {run.get('error') or run.get('status')}"
        uart = bytes.fromhex(run.get("uart_hex", "")).decode(errors="replace")
        if "W1-TEST" not in uart:
            return False, "run response's uart_hex does not carry the guest UART output"
        st, _ = s.cmd({"cmd": "state"})
        same = st.get("ok") and st["pc"] == run["pc"] and st["cycles"] == run["cycles"] \
            and st["coherence"] == run["coherence"] and st["machine_step"] == run["machine_step"]
        if not same:
            return False, "protocol state disagrees with the run response on the same session"
        stats, _ = s.cmd({"cmd": "stats"})
        if not (stats.get("ok") and stats["regions"] == 1024 and stats["store_bytes"] > 0):
            return False, f"stats addressing summary missing: regions={stats.get('regions')}"
        gr, _ = s.cmd({"cmd": "gpus"})
        gpus = gr.get("gpus") or {}
        gunits = gpus.get("units") or []
        gok = gr.get("ok") and gpus.get("count") == 4 and len(gunits) == 4 and all(
            u.get("index") == i and "jobs" in u and "coherence" in u and "phase" in u
            for i, u in enumerate(gunits))
        if not gok:
            return False, f"gpus status not in the protocol shape: {gpus}"
        snap, _ = s.cmd({"cmd": "snapshot", "name": "proto"})
        run2, _ = s.cmd({"cmd": "run", "steps": 100000})
        rest, _ = s.cmd({"cmd": "restore", "name": "proto"})
        if not (snap.get("ok") and run2.get("status") == "poweroff"
                and rest.get("ok") and rest["cycles"] == run["cycles"]):
            return False, "snapshot/run/restore through the protocol misbehaved"
        diag, _ = s.cmd({"cmd": "diagnose"})
        stages_ok = diag.get("ok") and [x["name"] for x in diag["stages"]] == DIAG_STAGES \
            and all(x["status"] == "pass" for x in diag["stages"])
        if not stages_ok:
            return False, f"diagnose through the protocol not all-green: {diag.get('failing_stage')}"
        halt, _ = s.cmd({"cmd": "halt"})
        ok = halt.get("ok") and halt.get("halted")
        return ok, ("boot/run/console(uart_hex)/state/snapshot/restore/diagnose/halt all driven "
                    "over the agent protocol; state values identical to the run response on the "
                    "same session; gpus status in the protocol shape over 4 units; "
                    "diagnose all nine stages pass")
    finally:
        s.close()


def c_agent_linux_boot():
    td = tempfile.mkdtemp(prefix="fv-proto2-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        boot, _ = s.cmd({"cmd": "boot", "image": LINUX})
        if not boot.get("ok"):
            return False, f"linux boot failed: {boot.get('error')}"
        run, _ = s.cmd({"cmd": "run", "steps": 1000000})
        st, _ = s.cmd({"cmd": "state"})
        stats, _ = s.cmd({"cmd": "stats"})
        ok = run.get("ok") and st.get("ok") and st["emergence"] > THRESH \
            and stats["regions_landed"] > 0 and stats["instructions"] > 0
        return ok, (f"Linux booted through the agent protocol and ran 1M steps: gate open "
                    f"(emergence {st['emergence']}), {stats['regions_landed']} regions landed, "
                    f"store {stats['store_bytes']}B")
    finally:
        s.close()


# ---------------------------------------------------------------- platform / workflow

def c_no_posix_outside_shim():
    posix_only = ("usleep", "termios", "sys/ioctl", "sys/time.h", "fork(", "pthread")
    bad = []
    for fn in os.listdir(SRC):
        if not fn.endswith(".c") or fn == "shim_posix.c":
            continue
        text = open(os.path.join(SRC, fn)).read()
        for pat in posix_only:
            if pat in text:
                bad.append(f"{fn}:{pat}")
    win = open(os.path.join(SRC, "shim_windows.c")).read()
    ok = not bad and "QueryPerformanceCounter" in win and "_kbhit" in win and "CreateDirectoryA" in win
    return ok, f"no POSIX-only calls outside shim_posix.c (hits={bad}); windows shim carries QPC/conio/CreateDirectoryA"


def c_one_command_build():
    # the build now includes the C++ system core: its objects do not
    # fit this machine's 512 MB /tmp, so the clean copy lives on the
    # workspace disk (build/) and is removed afterwards
    os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
    td = tempfile.mkdtemp(prefix="fv-build-", dir=os.path.join(ROOT, "build"))
    tree = os.path.join(td, "field-vm-tree")
    os.makedirs(tree)
    shutil.copytree(os.path.join(ROOT, "field-vm"), os.path.join(tree, "field-vm"))
    shutil.copy(os.path.join(ROOT, "Makefile"), os.path.join(tree, "Makefile"))
    # gcc's temp files also land in /tmp by default and the parallel
    # battery fills the 512 MB tmpfs with stores (stage 5: the
    # Zydis compile + three more sys-core stores tipped it over —
    # "error writing to /tmp/cc*.s: No space left on device");
    # give this build a TMPDIR on the workspace disk. The assertion
    # (clean copy builds; fresh binary reproduces W1) is unchanged.
    build_tmp = os.path.join(td, "tmp")
    os.makedirs(build_tmp)
    rc, out, err = run(["make", "-C", tree, "build"], env_extra={"TMPDIR": build_tmp}, timeout=1800)
    if rc != 0:
        return False, f"make build rc={rc}: {err.decode()[-200:]}"
    store = os.path.join(td, "s")
    rc2, out2, err2 = run([os.path.join(tree, "build", "field-vm"), "-f", W1, "-l", "-p", "-c", "10000000"],
                          env_extra={"FIELD_STORE_DIR": store}, inp=b"", timeout=120)
    ok = out2 == open(W1_BASE, "rb").read()
    shutil.rmtree(td, ignore_errors=True)
    return ok, "clean-copy `make build` succeeds; the fresh binary reproduces the W1 baseline"


def c_agent_demo():
    rc, out, err = run([sys.executable, os.path.join(ROOT, "checks", "agent_demo.py")], timeout=120)
    ok = rc == 0 and b"DEMO OK" in out
    return ok, f"agent_demo.py rc={rc}"


# ---------------------------------------------------------------- x86_64 core + field Omega GPUs + direct forms

X1 = os.path.join(ROOT, "workloads", "x64", "x1-freestanding.elf")
X2 = os.path.join(ROOT, "workloads", "x64", "x2-glibc.elf")
X1_BASE = os.path.join(ROOT, "workloads", "x64", "baseline-x1.txt")
X2_BASE = os.path.join(ROOT, "workloads", "x64", "baseline-x2.txt")


def _x64_run_to_exit(s, image, budget=4000000):
    s.cmd({"cmd": "boot", "core": "x86_64", "image": image})
    r, _ = s.cmd({"cmd": "run", "steps": budget})
    return r


def c_x64_x1_equivalence():
    td = tempfile.mkdtemp(prefix="fv-x1-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r = _x64_run_to_exit(s, X1)
        want = open(X1_BASE, "rb").read()
        got = bytes.fromhex(r["uart_hex"])
        ok = r.get("status") == "exited" and r.get("exit_code") == 7 and got == want
        return ok, f"x86_64 X1 (freestanding) through the agent: status={r.get('status')}, exit={r.get('exit_code')}, output {len(got)}B {'identical to the stock-blink baseline' if got == want else 'DIFFERS'}"
    finally:
        s.close()


def c_x64_x2_equivalence():
    td = tempfile.mkdtemp(prefix="fv-x2-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r = _x64_run_to_exit(s, X2)
        want = open(X2_BASE, "rb").read()
        got = bytes.fromhex(r["uart_hex"])
        ok = r.get("status") == "exited" and r.get("exit_code") == 7 and got == want
        return ok, f"x86_64 X2 (static glibc) through the agent: status={r.get('status')}, exit={r.get('exit_code')}, output {len(got)}B {'identical to the stock-blink baseline' if got == want else 'DIFFERS'}"
    finally:
        s.close()


def c_x64_agent_session():
    td = tempfile.mkdtemp(prefix="fv-xagent-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64", "image": X2})
        if not b.get("ok") or b.get("core") != "x86_64":
            return False, f"x64 boot response wrong: {b}"
        r1, _ = s.cmd({"cmd": "run", "steps": 200000})
        if r1.get("status") != "running":
            return False, f"expected running after 200k, got {r1.get('status')}"
        snap, _ = s.cmd({"cmd": "snapshot", "name": "mid"})
        if not snap.get("ok"):
            return False, f"x64 snapshot failed: {snap}"
        s.cmd({"cmd": "run", "steps": 300000})
        rst, _ = s.cmd({"cmd": "restore", "name": "mid"})
        if not rst.get("ok") or not rst.get("pages_written", 0) > 0:
            return False, f"x64 restore failed or wrote nothing: {rst}"
        # a write to the read-only entry page must be a structured
        # error, never a daemon crash (the CopyToUser host-fault guard)
        st, _ = s.cmd({"cmd": "state"})
        w, _ = s.cmd({"cmd": "write", "addr": st["rip"], "data_hex": "90"})
        if w.get("ok") is not False:
            return False, f"write to a read-only guest page was not refused: {w}"
        r2, _ = s.cmd({"cmd": "run", "steps": 4000000})
        want = open(X2_BASE, "rb").read()
        ok = r2.get("status") == "exited" and r2.get("exit_code") == 7 \
            and bytes.fromhex(r2["uart_hex"]) == want
        return ok, (f"x64 session: boot->run->snapshot({snap.get('pages')} pages)->run->restore"
                    f"(written={rst.get('pages_written')}, skipped_readonly={rst.get('pages_skipped_readonly')})"
                    f"->RO-write refused->run to exit 7, output identical to baseline")
    finally:
        s.close()


def c_x64_determinism():
    outs = []
    for _ in range(2):
        td = tempfile.mkdtemp(prefix="fv-xdet-")
        s = AgentSession(os.path.join(td, "s"))
        try:
            outs.append([s.cmd(c)[0] for c in (
                {"cmd": "boot", "core": "x86_64", "image": X1},
                {"cmd": "run", "steps": 4000000},
                {"cmd": "state"},
                {"cmd": "gpus"},
            )])
        finally:
            s.close()
    # boot/run/state must be fully identical. In the gpus response
    # the per-unit JOB COUNTERS are work counters, not state: the
    # digest each job routes by derives from payload bytes, and
    # blink seeds the guest stack with host entropy (AT_RANDOM),
    # so counter distribution varies run to run — the routing
    # itself (classes -> units, addresses) and the rate surface
    # are the deterministic content and must be identical.
    a, b = outs
    core_same = a[:3] == b[:3]
    ga, gb = a[3].get("gpus", {}), b[3].get("gpus", {})
    gpu_same = ga.get("count") == gb.get("count") and ga.get("classes") == gb.get("classes") \
        and ga.get("rates_at") == gb.get("rates_at")
    return core_same and gpu_same, ("x86_64 boot+run+state on two fresh stores -> identical responses; "
                                    "gpus routing (classes->units 0-3, addresses) and rates_at identical "
                                    "(per-unit job counters excluded: they count digest work whose routing "
                                    "follows guest stack bytes seeded by host entropy)")


def c_diag_x64_core():
    td = tempfile.mkdtemp(prefix="fv-diagx-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "diagnose", "image": X1})
        stages = {x["name"]: x["status"] for x in r.get("stages", [])}
        cx = r.get("cores", {}).get("x86_64", {})
        ok = r.get("ok") and cx.get("probed") is True and cx.get("ok") is True \
            and cx.get("exit_code") == 7 and cx.get("output_bytes") == 53 \
            and stages.get("boot_image_landing") == "skip" \
            and stages.get("first_steps_execution") == "skip" \
            and stages.get("console_path") == "skip" \
            and stages.get("field_gpus") == "pass"
        return ok, (f"diagnose with an x86_64 ELF: ok={r.get('ok')}, cores.x86_64 probed "
                    f"(instructions={cx.get('instructions')}, exit={cx.get('exit_code')}, "
                    f"output={cx.get('output_bytes')}B, pages={cx.get('pages')}); the three "
                    f"RISC-V guest stages report skip (WRONG_CORE_IMAGE), field_gpus passes")
    finally:
        s.close()


def _omega_rates(g, n, c):
    """The corpus rate surface recomputed from the formula set in
    reports/direct-form-derivations.md section 6 (cited to
    Omega_Field_GPU_Ultimate.py): Pi = phi^pi, VOID = Pi^Pi,
    D = 1364*phi^g, F = 528*phi^n, holographic x108, vacuum
    coupling VOID*(c/0.563263)^phi."""
    pi_c = PHI ** math.pi
    void = pi_c ** pi_c
    d = 1364.0 * PHI ** g
    f = 528.0 * PHI ** n
    field_ops = d * pi_c * f
    holo = field_ops * 108.0
    coupling = void * (c / 0.563263) ** PHI
    return {"D": d, "F": f, "field_ops": field_ops,
            "holographic_ops": holo, "vacuum_coupling": coupling,
            "vacuum_ops": holo * coupling}


def c_gpu_presence_arithmetic_routing():
    td = tempfile.mkdtemp(prefix="fv-gpu-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        s.cmd({"cmd": "run", "steps": 5000})
        s.cmd({"cmd": "sync"})
        r, _ = s.cmd({"cmd": "gpus"})
        g = r.get("gpus", {})
        units = g.get("units", [])
        classes = {c.get("class"): c.get("unit") for c in g.get("classes", [])}
        want = _omega_rates(0, 85, g["rates_at"]["coherence"])
        got = g["rates_at"]
        keys = ("D", "F", "field_ops", "holographic_ops", "vacuum_coupling", "vacuum_ops")
        arith = all(abs(got[k] - want[k]) <= 1e-12 * abs(want[k]) for k in keys)
        routing = [classes.get(k) for k in ("eq1", "eq2", "phase", "carrier")] == [0, 1, 2, 3]
        served = len(units) == 4 and all(u.get("jobs", 0) > 0 for u in units)
        ok = r.get("ok") and g.get("count") == 4 and arith and routing and served \
            and g.get("digest_jobs", 0) > 0
        return ok, (f"4 field Omega GPUs enumerated; classes eq1/eq2/phase/carrier routed to units "
                    f"{[classes.get(k) for k in ('eq1', 'eq2', 'phase', 'carrier')]}; "
                    f"per-unit jobs={[u.get('jobs') for u in units]}, digest_jobs={g.get('digest_jobs')}; "
                    f"rates_at(0, 85, c) matches the corpus formula set recomputed in Python at 1e-12 relative "
                    f"(field_ops={got['field_ops']:.6e}, vacuum_ops={got['vacuum_ops']:.6e})")
    finally:
        s.close()


def c_direct_form_vs_iterated():
    """The direct-form claim, verified three ways. (1) Live
    session: the daemon's emergence and phase at every observed
    step equal the Python Eq 2 / phase recomputation at 1e-12 —
    both are direct forms evaluated in the running path. (2) The
    Eq 1 closed form vs the iterated recursion at sub-1
    agreements is swept INSIDE the product: diagnose's field_gpus
    stage compares fgpu_eq1_at against iteration at five
    (anchor, agreement, distance) points at 1e-9. A live
    session's agreement cannot be driven below 1 from outside —
    the store's digest integrity refuses tampered payloads
    (verified by the tamper checks) and every session landing is
    self-consistent — so the sub-1 trajectory is verified at the
    unit level, named as such. (3) The closed form transcribed
    from field_gpu.c is swept against iteration in Python over a
    grid at 1e-9."""
    td = tempfile.mkdtemp(prefix="fv-direct-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        s.cmd({"cmd": "boot", "image": W1})
        bad = []
        for _ in range(4):
            s.cmd({"cmd": "run", "steps": 700})
            st, _ = s.cmd({"cmd": "state"})
            step, c, e = st["machine_step"], st["coherence"], st["emergence"]
            e_py = (1.0 / (1.0 + math.exp(-(step + 5.0)))) * (c / THRESH) ** PHI
            if abs(e - e_py) > 1e-12 or abs(st["phase"] - fl.phase_at(step)) > 1e-12 or c != 1.0:
                bad.append((step, c, e, e_py))
        d, _ = s.cmd({"cmd": "diagnose", "image": W1})
        gpu_stage = next((x for x in d.get("stages", []) if x["name"] == "field_gpus"), {})
        grid_bad = []
        for c0 in (0.05, 0.2, 0.4, 0.9, 0.99):
            for a in (0.05, 0.3, 0.5618, 0.7, 0.95):
                for k in (1, 3, 37, 250, 1000):
                    it = c0
                    psi = a * (1.0 - 1.0 / PHI) / PHI
                    for _ in range(k):
                        it = (1.0 / PHI) * it + PHI * psi
                    cf = a + (c0 - a) * (1.0 / PHI) ** k
                    if abs(cf - it) > 1e-9:
                        grid_bad.append((c0, a, k, cf, it))
        ok = not bad and gpu_stage.get("status") == "pass" and not grid_bad
        return ok, (f"live session: Eq 2 emergence and phase match the Python direct forms at 1e-12 "
                    f"at 4 observed steps (agreement 1.0, coherence pinned — mismatches={bad}); "
                    f"diagnose field_gpus stage (in-product Eq 1 closed-form sweep vs iteration, "
                    f"sub-1 agreements included): {gpu_stage.get('status')}; Python grid sweep "
                    f"125 (C0, A, k) points vs iteration at 1e-9: mismatches={grid_bad}")
    finally:
        s.close()



# ---------------------------------------------------------------- x86_64 SYSTEM core (Bochs 3.1, "x86_64sys")

LMTEST_IMG = os.path.join(ROOT, "workloads", "sys", "lmtest.img")
LMTEST_BASE = os.path.join(ROOT, "workloads", "sys", "baseline-lmtest-stock.txt")
BOCHS_SYS_BIN = os.path.join(ROOT, "build", "bochs-sys", "bochs")
BOCHS_STOCK_BIN = os.path.join(ROOT, "build", "bochs-stock", "bochs")
BOCHS_BIOS_DIR = os.path.join(ROOT, "pristine", "bochs-3.1", "bios")
SYS_FIRMWARE_DIR = os.path.join(ROOT, "field-vm", "src", "bochs", "firmware")
os.environ.setdefault("FIELDVM_SYS_BOCHS", BOCHS_SYS_BIN)
os.environ.setdefault("FIELDVM_SYS_BIOS_DIR", BOCHS_BIOS_DIR)
os.environ.setdefault("FIELDVM_SYS_FIRMWARE_DIR", SYS_FIRMWARE_DIR)


def _bochs_run(binpath, img, workdir, dump_base=None):
    """Boot LMTEST under a bochs binary; return (serial_bytes, wall, maxrss_kb)."""
    import resource as _resource
    import signal as _signal
    os.makedirs(workdir, exist_ok=True)
    serial = os.path.join(workdir, "serial.txt")
    bochsrc = os.path.join(workdir, "bochsrc.txt")
    with open(bochsrc, "w") as f:
        f.write(
            "megs: 32\n"
            "cpu: model=corei7_sandy_bridge_2600k, count=1, ips=50000000, reset_on_triple_fault=1\n"
            f"romimage: file={BOCHS_BIOS_DIR}/BIOS-bochs-latest\n"
            f"vgaromimage: file={BOCHS_BIOS_DIR}/VGABIOS-lgpl/VGABIOS-lgpl-latest.bin\n"
            "display_library: nogui\n"
            "ata0: enabled=1, ioaddr1=0x1f0, ioaddr2=0x3f0, irq=14\n"
            f"ata0-master: type=disk, path=\"{os.path.join(workdir, 'disk.img')}\", mode=flat, cylinders=32, heads=16, spt=63\n"
            "boot: disk\n"
            f"com1: enabled=1, mode=file, dev={serial}\n"
            f"log: {os.path.join(workdir, 'bochs.log')}\n"
            "panic: action=ask\nerror: action=report\n")
    # boot a COPY of the image: Bochs takes a lock file beside the
    # disk image, and a stale lock from a stopped run hangs the boot
    disk = os.path.join(workdir, "disk.img")
    shutil.copy(LMTEST_IMG, disk)
    env = dict(os.environ)
    if dump_base:
        env["FIELDVM_SYS_DUMP"] = dump_base
    t0 = time.monotonic()
    proc = subprocess.Popen([binpath, "-q", "-f", bochsrc],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
    found = False
    while time.monotonic() - t0 < 60:
        if proc.poll() is not None:
            break
        try:
            data = open(serial, "rb").read()
            i = data.find(b"LMTEST PASS ")
            if i >= 0 and len(data) >= i + 12 + 16 + 2:
                found = True
                break
        except FileNotFoundError:
            pass
        time.sleep(0.05)
    if proc.poll() is None:
        proc.send_signal(_signal.SIGTERM)
        try:
            proc.wait(timeout=15)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    wall = time.monotonic() - t0
    rss = _resource.getrusage(_resource.RUSAGE_CHILDREN).ru_maxrss
    data = open(serial, "rb").read() if os.path.exists(serial) else b""
    return data, wall, rss, found


def c_sys_stock_vs_converted_transcript():
    want = open(LMTEST_BASE, "rb").read()
    td = tempfile.mkdtemp(prefix="fv-sys-")
    stock, swall, srss, sfound = _bochs_run(BOCHS_STOCK_BIN, LMTEST_IMG, os.path.join(td, "a"))
    conv, cwall, crss, cfound = _bochs_run(BOCHS_SYS_BIN, LMTEST_IMG, os.path.join(td, "b"),
                                           dump_base=os.path.join(td, "b", "dump"))
    ok = sfound and cfound and stock == want and conv == want and stock == conv
    return ok, (f"LMTEST on stock Bochs vs converted Bochs: stock {len(stock)}B, converted {len(conv)}B, "
                f"baseline {len(want)}B — {'BYTE-IDENTICAL' if ok else 'DIFFER'}; "
                f"MEASURED wall stock={swall:.2f}s converted={cwall:.2f}s, "
                f"max RSS (cumulative children) stock={srss}KB converted={crss}KB")


def _sys_agent_session(td):
    s = AgentSession(os.path.join(td, "s"))
    b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST_IMG})
    if not b.get("ok") or b.get("core") != "x86_64sys":
        s.close()
        raise RuntimeError(f"sys boot response wrong: {b}")
    r, _ = s.cmd({"cmd": "run", "steps": 1})
    return s, r


def c_sys_agent_transcript_and_pages():
    td = tempfile.mkdtemp(prefix="fv-sysagent-")
    s, r = _sys_agent_session(td)
    try:
        want = open(LMTEST_BASE, "rb").read()
        got = bytes.fromhex(r["uart_hex"]) if r.get("uart_hex") else b""
        reg = json.load(open(os.path.join(td, "s", "field_registry.json")))
        names = [e["name"] for e in reg["entries"].values()]
        page_entries = [n for n in names if n.startswith("sys/page/")]
        ok = r.get("status") == "exited" and got == want and len(page_entries) >= 100 \
            and "sys/image" in names and r.get("pages", 0) >= 100
        return ok, (f"x86_64sys through the agent: status={r.get('status')}, transcript {len(got)}B "
                    f"{'identical to the stock baseline' if got == want else 'DIFFERS'}, "
                    f"guest pages landed in the field store: {len(page_entries)} sys/page/* entries "
                    f"(session directory pages={r.get('pages')})")
    finally:
        s.close()


def c_sys_constitution_dispatch_mmio():
    td = tempfile.mkdtemp(prefix="fv-sysdisp-")
    s, r = _sys_agent_session(td)
    try:
        st, _ = s.cmd({"cmd": "stats"})
        reg = json.load(open(os.path.join(td, "s", "field_registry.json")))
        names = [e["name"] for e in reg["entries"].values()]
        mmio = st.get("mmio_detail", {})
        disp = st.get("dispatch", {})
        ok = mmio.get("handler", 0) > 0 and mmio.get("port_outp", 0) > 0 \
            and sum(disp.values()) > 0 and "sys/dispatch" in names
        return ok, (f"constitution dispatch records for the system core: mmio handler transactions="
                    f"{mmio.get('handler')}, port_inp={mmio.get('port_inp')}, port_outp={mmio.get('port_outp')} "
                    f"(instrumentation hooks + page-function handler dispatch), dispatch by kind={disp}, "
                    f"sys/dispatch payload landed in the store: {'sys/dispatch' in names}")
    finally:
        s.close()


def c_sys_snapshot_restore():
    td = tempfile.mkdtemp(prefix="fv-syssnap-")
    s, r = _sys_agent_session(td)
    try:
        snap, _ = s.cmd({"cmd": "snapshot", "name": "sysmid"})
        rst, _ = s.cmd({"cmd": "restore", "name": "sysmid"})
        ok = snap.get("ok") and rst.get("ok") and rst.get("core") == "x86_64sys" \
            and rst.get("pages") == snap.get("pages")
        return ok, (f"x86_64sys snapshot/restore (core-tagged FVSYS1): snapshot pages={snap.get('pages')}, "
                    f"restore ok={rst.get('ok')}, pages after restore={rst.get('pages')}")
    finally:
        s.close()


def c_sys_seabios_transcript_identity():
    # Stage 5 combine rank 1: LMTEST under SeaBIOS (vendored
    # prebuilt ROMs, src/bochs/firmware/) through the agent, with
    # the firmware payloads landed in the field store, must reach
    # the same transcript as the stock-Bochs-BIOS baseline.
    td = tempfile.mkdtemp(prefix="fv-syssea-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST_IMG,
                      "firmware": "seabios"})
        if not b.get("ok") or b.get("firmware") != "seabios":
            return False, f"seabios boot response wrong: {b.get('error') or b.get('firmware')}"
        r, _ = s.cmd({"cmd": "run", "steps": 1})
        want = open(LMTEST_BASE, "rb").read()
        got = bytes.fromhex(r["uart_hex"]) if r.get("uart_hex") else b""
        reg = json.load(open(os.path.join(td, "s", "field_registry.json")))
        names = [e["name"] for e in reg["entries"].values()]
        ok = r.get("status") == "exited" and got == want \
            and "sys/firmware/bios" in names and "sys/firmware/vgabios" in names
        return ok, (f"LMTEST under SeaBIOS 1.16.3 through the agent: status={r.get('status')}, "
                    f"transcript {len(got)}B {'BYTE-IDENTICAL to the stock-Bochs-BIOS baseline' if got == want else 'DIFFERS'}, "
                    f"firmware ROM payloads landed in the store: "
                    f"sys/firmware/bios={'sys/firmware/bios' in names}, sys/firmware/vgabios={'sys/firmware/vgabios' in names}")
    finally:
        s.close()


def c_sys_double_boot_same_store():
    # Stage 5 repair of the stage-4 finding: two consecutive
    # x86_64sys boots (two separate daemons) against ONE field
    # store must both reach the LMTEST PASS transcript. Before the
    # repair the second boot faulted on the stale Bochs staging
    # lock ("Identify: Sector Size of 0" panic).
    td = tempfile.mkdtemp(prefix="fv-sysdbl-")
    store = os.path.join(td, "s")
    want = open(LMTEST_BASE, "rb").read()
    results = []
    for _ in range(2):
        s = AgentSession(store)
        try:
            b, _ = s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST_IMG})
            r, _ = s.cmd({"cmd": "run", "steps": 1})
            got = bytes.fromhex(r["uart_hex"]) if r.get("uart_hex") else b""
            results.append(b.get("ok") and r.get("status") == "exited" and got == want)
        finally:
            s.close()
    stage = store + ".sys-stage"
    locks = [f for f in os.listdir(stage) if f.endswith(".lock")] if os.path.isdir(stage) else ["<no staging dir>"]
    ok = all(results) and locks == []
    return ok, (f"two consecutive x86_64sys boots against ONE store (separate daemons): "
                f"boot1 PASS transcript={results[0]}, boot2 PASS transcript={results[1]}; "
                f"staging locks left behind: {locks}")


def c_disasm_known_instructions():
    # Stage 5 combine rank 3: the Zydis-backed disasm command, used
    # in anger on (a) the LMTEST boot sector's first instructions
    # (explicit bytes, 16-bit mode) and (b) the blink workload path
    # (bytes read from a live x86_64 session at its entry RIP).
    td = tempfile.mkdtemp(prefix="fv-disasm-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        boot = open(os.path.join(ROOT, "workloads", "sys", "boot.bin"), "rb").read()[:16]
        r, _ = s.cmd({"cmd": "disasm", "data_hex": boot.hex(), "address": 0x7C00, "mode": 16})
        ins = (r.get("disasm") or {}).get("instructions", [])
        boot_ok = r.get("ok") and len(ins) >= 6 and ins[0]["mnemonic"] == "cli" \
            and ins[1]["mnemonic"] == "xor" and ins[1]["text"] == "xor ax, ax" \
            and any(i["text"] == "mov sp, 0x7C00" for i in ins)
        b, _ = s.cmd({"cmd": "boot", "core": "x86_64", "image": X1})
        st, _ = s.cmd({"cmd": "state"})
        r2, _ = s.cmd({"cmd": "disasm", "addr": int(st["rip"]), "len": 16})
        ins2 = (r2.get("disasm") or {}).get("instructions", [])
        live_ok = r2.get("ok") and (r2.get("disasm") or {}).get("source") == "x86_64-session" \
            and len(ins2) >= 2 and ins2[0]["mnemonic"] == "endbr64" \
            and ins2[1]["mnemonic"] == "mov" and ins2[1]["text"] == "mov eax, 0x19"
        ok = boot_ok and live_ok
        return ok, (f"disasm (Zydis): LMTEST boot sector @0x7c00 mode16 -> "
                    f"{[i['mnemonic'] for i in ins[:4]]} (cli / xor ax, ax / mov sp, 0x7C00 asserted); "
                    f"live x86_64 session at entry rip={st.get('rip')} -> "
                    f"{[i['mnemonic'] for i in ins2[:3]]} (endbr64 / mov eax, 0x19 asserted)")
    finally:
        s.close()


def c_diag_sys_core():
    td = tempfile.mkdtemp(prefix="fv-diagsys-")
    s = AgentSession(os.path.join(td, "s"))
    try:
        r, _ = s.cmd({"cmd": "diagnose", "image": LMTEST_IMG})
        stages = {x["name"]: x["status"] for x in r.get("stages", [])}
        cs = r.get("cores", {}).get("x86_64sys", {})
        ok = cs.get("probed") is True and cs.get("ok") is True and cs.get("digest_match") is True \
            and stages.get("boot_image_landing") == "skip" \
            and stages.get("first_steps_execution") == "skip" \
            and stages.get("console_path") == "skip"
        return ok, (f"diagnose with the LMTEST disk image: cores.x86_64sys probed "
                    f"(halted={cs.get('halted')}, transcript={cs.get('transcript_bytes')}B, "
                    f"pages={cs.get('pages')}, digest_match={cs.get('digest_match')}, mmio={cs.get('mmio')}); "
                    f"the three RISC-V guest stages report skip (WRONG_CORE_IMAGE)")
    finally:
        s.close()


CHECKS = [
    ("layer-md5-field-layer", c_layer_md5),
    ("layer-md5-check-script", c_layer_check_md5),
    ("layer-self-check", c_layer_self_check),
    ("phase-c-python-agreement", c_phase_agreement),
    ("phase-never-zero-100k", c_phase_never_zero),
    ("cross-store-c-lands-python-reads", c_cross_c_to_python),
    ("cross-store-python-lands-c-reads", c_cross_python_to_c),
    ("tamper-detected-by-c", c_tamper_detected),
    ("dispatch-c-python-agreement", c_dispatch_agreement),
    ("dispatch-coverage-356", c_dispatch_coverage),
    ("coherence-never-zero", c_coherence_never_zero),
    ("eq2-gate-values", c_gate_values),
    ("eq1-recursion-fixed-points", c_eq1_recursion),
    ("baseline-w1-reproduced", c_baseline_w1_reproduced),
    ("converted-w1-equivalent", c_converted_w1),
    ("converted-linux-4m-equivalent", c_converted_w2_4m),
    ("converted-linux-12m-equivalent", c_converted_w2_12m),
    ("converted-determinism", c_converted_determinism),
    ("w1-transcript-values", c_w1_transcript_values),
    ("agent-session-e2e", c_agent_e2e),
    ("agent-determinism", c_agent_determinism),
    ("agent-batch", c_agent_batch),
    ("agent-errors-structured", c_agent_errors),
    ("daemon-persistence", c_daemon_persistence),
    ("diag-agent-healthy", c_diag_agent_healthy),
    ("diag-determinism", c_diag_determinism),
    ("diag-missing-image-stage", c_diag_missing_image),
    ("diag-truncated-image-stage", c_diag_truncated_image),
    ("diag-bad-store-stage", c_diag_bad_store),
    ("diag-tampered-layer-stage", c_diag_tampered_layer),
    ("diag-boot-carries-diagnosis", c_diag_boot_carries_diagnosis),
    ("diag-live-session-undisturbed", c_diag_live_undisturbed),
    ("diag-cli-healthy", c_diag_cli_healthy),
    ("snapshot-restore-speed", c_snapshot_speed),
    ("daemon-vs-restart-speed", c_daemon_vs_restart),
    ("execution-rate-measured", c_execution_rate),
    ("resident-footprint-measured", c_footprint),
    ("agent-protocol-full-session-surface", c_agent_full_surface),
    ("agent-linux-boot-state", c_agent_linux_boot),
    ("no-posix-outside-shim", c_no_posix_outside_shim),
    ("one-command-clean-build", c_one_command_build),
    ("agent-demo-runs", c_agent_demo),
    ("x64-x1-equivalence", c_x64_x1_equivalence),
    ("x64-x2-equivalence", c_x64_x2_equivalence),
    ("x64-agent-session-snapshot", c_x64_agent_session),
    ("x64-determinism", c_x64_determinism),
    ("diag-x64-core-probe", c_diag_x64_core),
    ("gpu-presence-arithmetic-routing", c_gpu_presence_arithmetic_routing),
    ("direct-form-vs-iterated", c_direct_form_vs_iterated),
    ("sys-stock-vs-converted-transcript", c_sys_stock_vs_converted_transcript),
    ("sys-agent-transcript-and-pages", c_sys_agent_transcript_and_pages),
    ("sys-constitution-dispatch-mmio", c_sys_constitution_dispatch_mmio),
    ("sys-snapshot-restore", c_sys_snapshot_restore),
    ("diag-sys-core-probe", c_diag_sys_core),
    ("sys-seabios-transcript-identity", c_sys_seabios_transcript_identity),
    ("sys-double-boot-same-store", c_sys_double_boot_same_store),
    ("disasm-known-instructions", c_disasm_known_instructions),
]


def _tmp_snapshot():
    import glob
    return set(glob.glob("/tmp/fv-*") + glob.glob("/tmp/field-layer-v2-check-*"))


def main():
    t0 = time.monotonic()
    tmp_before = _tmp_snapshot()
    results = {}

    def run_one(item):
        name, fn = item
        try:
            ok, detail = fn()
        except Exception as e:  # a crashed check is a failed check, named
            ok, detail = False, f"EXCEPTION {type(e).__name__}: {e}"
        return name, ok, detail

    with ThreadPoolExecutor(max_workers=4) as ex:
        for name, ok, detail in ex.map(run_one, CHECKS):
            results[name] = (ok, detail)

    # the battery's stores live in /tmp, which is small on this
    # machine: remove everything this run created
    for d in _tmp_snapshot() - tmp_before:
        shutil.rmtree(d, ignore_errors=True)

    npass = 0
    print("=" * 72)
    for name, _ in CHECKS:
        ok, detail = results[name]
        npass += ok
        print(f"[{'PASS' if ok else 'FAIL'}] {name}\n       {detail}")
    print("=" * 72)
    print(f"{npass}/{len(CHECKS)} checks passed in {time.monotonic()-t0:.1f}s (parallel)")
    payload = {n: {"ok": ok, "detail": d} for n, (ok, d) in results.items()}
    with open(os.path.join(ROOT, "checks", "battery-results.json"), "w") as f:
        json.dump(payload, f, indent=1)
    # R2-2: preserve this run's results before any later re-run can
    # overwrite them. The archive copy is never overwritten: every
    # run gets its own timestamped file, and a failed run's file is
    # named distinctly (-FAILED) so it stands out in the archive.
    archive_dir = os.path.join(ROOT, "checks", "results-archive")
    os.makedirs(archive_dir, exist_ok=True)
    stamp = datetime.datetime.now().strftime("%Y%m%dT%H%M%S")
    suffix = "" if npass == len(CHECKS) else "-FAILED"
    archive_path = os.path.join(archive_dir, f"battery-results-{stamp}{suffix}.json")
    n = 1
    while os.path.exists(archive_path):
        n += 1
        archive_path = os.path.join(archive_dir, f"battery-results-{stamp}{suffix}-{n}.json")
    with open(archive_path, "w") as f:
        json.dump(payload, f, indent=1)
    print(f"results archived to {archive_path}")
    return 0 if npass == len(CHECKS) else 1


if __name__ == "__main__":
    sys.exit(main())
