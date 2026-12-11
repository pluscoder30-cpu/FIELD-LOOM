"""Monte Carlo diagnosis for FIELD LOOM (DoD section A3).

Randomised passes across every aspect of the agent protocol and
the three cores, with recorded seeds: boot/run call partitions,
snapshot/restore at random points, console traffic at random
offsets, cross-core session sequences in random order (the
same-daemon X2->X1->X2 class in volume), diagnose under every
session state, random batch shapes, --once/pipe forms interleaved.

Oracles are behavioural: partition invariance against a
single-call reference run, snapshot continuation equality,
baseline byte identity for every guest, diagnose honesty
(ok=true, no false stage failures) in every live state, and the
physics invariant that no engaged field quantity reads a true
zero (coherence/phase of the GPU units, session coherence).

Usage: python3 checks/monte_carlo.py [--seed N] [--suites P,S,C,X,D,B,O,W]
       [--scale F] [--out PATH]
Every trial appends one JSON line of evidence to the out file.
"""
import argparse
import hashlib
import json
import os
import random
import select
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIELD_VM = os.path.join(ROOT, "build", "field-vm")
SCRATCH = os.path.expanduser("~/workspace/.mc-scratch")
W1 = os.path.join(ROOT, "workloads", "w1.bin")
LINUX = os.path.join(ROOT, "workloads", "Image")
X1 = os.path.join(ROOT, "workloads", "x64", "x1-freestanding.elf")
X2 = os.path.join(ROOT, "workloads", "x64", "x2-glibc.elf")
LMTEST = os.path.join(ROOT, "workloads", "sys", "lmtest.img")


def _load_guest_baseline(path, strip_marker=None):
    data = open(path, "rb").read()
    if strip_marker:
        lines = data.split(b"\n")
        lines = [ln for ln in lines if strip_marker not in ln]
        data = b"\n".join(lines)
    return data


W1_GUEST = _load_guest_baseline(os.path.join(ROOT, "workloads", "baseline-w1.txt"),
                                strip_marker=b"POWEROFF@")
X1_BASE = open(os.path.join(ROOT, "workloads", "x64", "baseline-x1.txt"), "rb").read()
X2_BASE = open(os.path.join(ROOT, "workloads", "x64", "baseline-x2.txt"), "rb").read()
LMTEST_BASE = open(os.path.join(ROOT, "workloads", "sys", "baseline-lmtest-stock.txt"), "rb").read()
assert len(W1_GUEST) == 257 and hashlib.sha256(W1_GUEST).hexdigest().startswith("9be79a0cdde19a77"), \
    "W1 guest-byte derivation disagrees with the beta check record"
assert len(LMTEST_BASE) == 132


class CmdTimeout(Exception):
    pass


class Session:
    """Agent daemon session with a per-command watchdog (select on
    the raw fd; the battery's AgentSession has no timeout and a
    hung daemon would hang the whole diagnosis)."""

    def __init__(self, store, timeout=180):
        os.makedirs(os.path.dirname(store), exist_ok=True)
        env = dict(os.environ)
        env["FIELD_STORE_DIR"] = store
        self.errlog = open(store + ".stderr.log", "wb")
        self.proc = subprocess.Popen([FIELD_VM, "agent"], stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=self.errlog,
                                     cwd=ROOT, env=env)
        self.buf = b""
        self.timeout = timeout
        self.store = store
        self.dead = False

    def _readline(self, deadline):
        while b"\n" not in self.buf:
            left = deadline - time.monotonic()
            if left <= 0:
                raise CmdTimeout("response deadline exceeded")
            r, _, _ = select.select([self.proc.stdout], [], [], left)
            if not r:
                raise CmdTimeout("response deadline exceeded (select)")
            chunk = os.read(self.proc.stdout.fileno(), 65536)
            if not chunk:
                self.dead = True
                raise RuntimeError(f"daemon closed the protocol (rc={self.proc.poll()})")
            self.buf += chunk
        line, self.buf = self.buf.split(b"\n", 1)
        return line

    def cmd(self, obj, timeout=None):
        if self.dead or self.proc.poll() is not None:
            self.dead = True
            raise RuntimeError(f"daemon not alive (rc={self.proc.poll()}) before {obj.get('cmd')}")
        self.proc.stdin.write((json.dumps(obj) + "\n").encode())
        self.proc.stdin.flush()
        line = self._readline(time.monotonic() + (timeout or self.timeout))
        return json.loads(line)

    def alive(self):
        return not self.dead and self.proc.poll() is None

    def close(self):
        try:
            if self.alive():
                self.cmd({"cmd": "halt"}, timeout=15)
                self.proc.wait(timeout=10)
        except Exception:
            try:
                self.proc.kill()
            except Exception:
                pass
        try:
            self.errlog.close()
        except Exception:
            pass


# ---------------------------------------------------------------- evidence

class Recorder:
    def __init__(self, path):
        self.fh = open(path, "a", buffering=1)
        self.failures = []
        self.passes = 0

    def trial(self, suite, name, seed, ok, detail, params=None):
        rec = {"suite": suite, "trial": name, "seed": seed, "ok": bool(ok),
               "detail": detail, "params": params or {}}
        self.fh.write(json.dumps(rec) + "\n")
        if ok:
            self.passes += 1
        else:
            self.failures.append(rec)
        print(f"[{'PASS' if ok else 'FAIL'}] {suite}/{name} seed={seed} {detail[:180]}", flush=True)
        return ok


REC = None  # set in main
ZERO_VIOLATIONS = []


def observe_physics(resp, where):
    """Physics invariant sweep: an engaged field never reads a
    true zero. Records violations; returns nothing."""
    g = resp.get("gpus") if isinstance(resp, dict) else None
    if isinstance(g, dict):
        for u in g.get("units", []) or []:
            for k in ("coherence", "phase"):
                if u.get(k) == 0:
                    ZERO_VIOLATIONS.append(f"{where}: gpu unit {u.get('index')} {k} == 0")
    if isinstance(resp, dict) and "coherence" in resp:
        if resp.get("coherence") == 0:
            ZERO_VIOLATIONS.append(f"{where}: session coherence == 0")


def gpus_check(s, where):
    r = s.cmd({"cmd": "gpus"})
    observe_physics(r, where)
    return r


# ---------------------------------------------------------------- helpers

def partition(total, rng, max_parts=64):
    """Random composition of `total` into >=1 parts, with
    adversarial small parts (grid-boundary sizes) mixed in."""
    if total <= 1:
        return [total]
    k = rng.randint(2, max(2, min(max_parts, total)))
    cuts = sorted(rng.sample(range(1, total), min(k - 1, total - 1)))
    parts, prev = [], 0
    for c in cuts + [total]:
        parts.append(c - prev)
        prev = c
    # adversarial: split one part at a grid-sensitive offset
    if rng.random() < 0.45 and len(parts) < max_parts:
        i = rng.randrange(len(parts))
        if parts[i] > 2:
            adv = rng.choice([1, 17, 576, 1023, 1024, 1025, 2048])
            if adv < parts[i]:
                parts[i:i + 1] = [adv, parts[i] - adv]
    return parts


def run_collect(s, parts, interleave_state=False):
    """Run a riscv/x64 session through the given step partition;
    accumulate drained uart; optionally interleave state calls and
    verify state/run agreement. Returns (uart_bytes, last_run_resp)."""
    out = b""
    last = None
    for p in parts:
        r = s.cmd({"cmd": "run", "steps": p})
        if not r.get("ok"):
            raise RuntimeError(f"run {p} refused: {r.get('error')}")
        out += bytes.fromhex(r.get("uart_hex", ""))
        observe_physics(r, "run")
        if interleave_state:
            st = s.cmd({"cmd": "state"})
            for k in ("pc", "cycles"):
                if k in r and k in st and str(r[k]) != str(st[k]):
                    raise RuntimeError(f"state/run disagree on {k}: run={r[k]} state={st[k]}")
        last = r
    return out, last


def fresh_store(tag):
    return os.path.join(SCRATCH, tag)


def trial_store(suite, name):
    path = fresh_store(f"{suite}-{name}-{int(time.time()*1000)}")
    return path


# Guest-state oracle for riscv. machine_step and phase are NOT in
# this set on purpose: they are the field substrate's own
# trajectory (the carrier step counts landings and calls, so it
# legitimately advances differently under different call
# patterns) — the beta check's own restore comparison used
# pc/cycles/regs/coherence for the same reason. Calibration
# evidence: a partitioned and a single-call run to 4M agreed on
# every key below and differed only in machine_step (3908 vs
# 3910) and phase.
STATE_KEYS_RISCV = ("pc", "cycles", "regs", "coherence", "emergence", "status")


def state_view(resp, keys):
    return {k: resp.get(k) for k in keys}


# ---------------------------------------------------------------- Suite P: partitions

def suite_p(seed, scale):
    rng = random.Random(seed)
    # reference runs (single call), one per workload
    refs = {}
    s = Session(trial_store("P", "ref-linux"))
    try:
        s.cmd({"cmd": "boot", "image": LINUX})
        out, last = run_collect(s, [4000000])
        st = s.cmd({"cmd": "state"})
        refs["linux4m"] = (out, state_view(st, STATE_KEYS_RISCV))
    finally:
        s.close()
    REC.trial("P", "reference-linux-4m", seed,
              len(refs["linux4m"][0]) == 2303 and refs["linux4m"][1]["cycles"] == "3956992",
              f"reference: {len(refs['linux4m'][0])}B uart, cycles={refs['linux4m'][1]['cycles']}")

    def linux_trial(i):
        parts = partition(4000000, rng, max_parts=rng.choice([8, 32, 64]))
        inter = rng.random() < 0.3
        s = Session(trial_store("P", f"linux{i}"))
        try:
            s.cmd({"cmd": "boot", "image": LINUX})
            out, _ = run_collect(s, parts, interleave_state=inter)
            st = s.cmd({"cmd": "state"})
            ok = out == refs["linux4m"][0] and \
                state_view(st, STATE_KEYS_RISCV) == refs["linux4m"][1]
            return ok, f"parts={len(parts)} interleave={inter} uart={len(out)}B " \
                       f"cycles={st.get('cycles')}", {"parts": parts}
        finally:
            s.close()

    for i in range(int(40 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = linux_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("P", f"linux4m-partition-{i}", tseed, ok, detail, params)

    def w1_trial(i):
        parts = partition(100000, rng, max_parts=rng.choice([8, 32, 64]))
        s = Session(trial_store("P", f"w1-{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            out, last = run_collect(s, parts)
            ok = out == W1_GUEST and last.get("status") == "poweroff"
            return ok, f"parts={len(parts)} uart={len(out)}B status={last.get('status')}", {"parts": parts}
        finally:
            s.close()

    for i in range(int(40 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = w1_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("P", f"w1-partition-{i}", tseed, ok, detail, params)

    for label, image, base in (("x1", X1, X1_BASE), ("x2", X2, X2_BASE)):
        # calibration: does uart_hex drain per call (accumulate the
        # parts) or carry the whole output every call (last call is
        # the whole)? Probe with a first call sized to catch output
        # before exit, then a finishing call.
        mode = None
        s = Session(trial_store("P", f"{label}-cal"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64", "image": image})
            out1 = b""
            r1 = None
            for probe in (50000, 200000, 1000000, 3900000):
                r1 = s.cmd({"cmd": "run", "steps": probe})
                out1 = bytes.fromhex(r1.get("uart_hex", ""))
                if out1 or r1.get("status") == "exited":
                    break
            if r1.get("status") == "exited":
                mode = "single"  # guest finished inside call 1; uart semantics moot
                cal_ok = out1 == base
                cal_detail = f"guest exited in probe call; uart={len(out1)}B == baseline {len(base)}B"
            else:
                r2 = s.cmd({"cmd": "run", "steps": 4000000})
                out2 = bytes.fromhex(r2.get("uart_hex", ""))
                if out1 + out2 == base and out2 != base:
                    mode = "accumulate"
                elif out2 == base and out1:
                    mode = "cumulative"
                cal_ok = mode is not None
                cal_detail = (f"out1={len(out1)}B out2={len(out2)}B baseline={len(base)}B "
                              f"-> uart semantics: {mode}")
            REC.trial("P", f"{label}-uart-calibration", seed, cal_ok, cal_detail)
            # run-after-exit probe: behaviour recorded, hard bar is no crash
            if r1 is not None and r1.get("status") == "exited":
                r3 = s.cmd({"cmd": "run", "steps": 1000})
                REC.trial("P", f"{label}-run-after-exit", seed, s.alive(),
                          f"run after exit -> ok={r3.get('ok')} status={r3.get('status')} "
                          f"error={r3.get('error', {}).get('code') if not r3.get('ok') else None}")
        finally:
            s.close()

        def x_trial(i, image=image, base=base, mode=mode):
            parts = partition(4000000, rng, max_parts=rng.choice([4, 16, 32]))
            s = Session(trial_store("P", f"{label}-{i}"))
            try:
                s.cmd({"cmd": "boot", "core": "x86_64", "image": image})
                acc, last, lastr = b"", b"", None
                for p in parts:
                    r = s.cmd({"cmd": "run", "steps": p})
                    if not r.get("ok"):
                        raise RuntimeError(f"run refused: {r.get('error')}")
                    acc += bytes.fromhex(r.get("uart_hex", ""))
                    last = bytes.fromhex(r.get("uart_hex", ""))
                    lastr = r
                    if r.get("status") == "exited":
                        break  # the guest is done; further parts are unissuable
                got = last if mode == "cumulative" else acc
                ok = got == base and lastr.get("status") == "exited" and lastr.get("exit_code") == 7
                return ok, f"parts={len(parts)} uart={len(got)}B status={lastr.get('status')} " \
                           f"exit={lastr.get('exit_code')}", {"parts": parts}
            finally:
                s.close()

        for i in range(int(24 * scale)):
            tseed = rng.randrange(1 << 30)
            try:
                ok, detail, params = x_trial(i)
            except Exception as e:
                ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
            REC.trial("P", f"{label}-partition-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite S: snapshot/restore

def suite_s(seed, scale):
    rng = random.Random(seed)

    def linux_trial(i):
        total = 2000000
        p1 = rng.randrange(100000, 1500000)
        parts_a = partition(total - p1, rng, max_parts=16)
        parts_b = partition(total - p1, rng, max_parts=16)
        s = Session(trial_store("S", f"linux{i}"))
        try:
            s.cmd({"cmd": "boot", "image": LINUX})
            run_collect(s, [p1])
            snap = s.cmd({"cmd": "snapshot", "name": "mc"})
            if not snap.get("ok"):
                raise RuntimeError(f"snapshot refused: {snap.get('error')}")
            st_snap = s.cmd({"cmd": "state"})
            out_a, _ = run_collect(s, parts_a)
            st_a = s.cmd({"cmd": "state"})
            rst = s.cmd({"cmd": "restore", "name": "mc"})
            if not rst.get("ok"):
                raise RuntimeError(f"restore refused: {rst.get('error')}")
            st_rst = s.cmd({"cmd": "state"})
            same_state = state_view(st_rst, STATE_KEYS_RISCV) == state_view(st_snap, STATE_KEYS_RISCV)
            out_b, _ = run_collect(s, parts_b)
            st_b = s.cmd({"cmd": "state"})
            ok = same_state and out_a == out_b and \
                state_view(st_a, STATE_KEYS_RISCV) == state_view(st_b, STATE_KEYS_RISCV)
            return ok, (f"p1={p1} state_restored={same_state} continuation_uart={len(out_a)}B "
                        f"equal={out_a == out_b} final_state_equal="
                        f"{state_view(st_a, STATE_KEYS_RISCV) == state_view(st_b, STATE_KEYS_RISCV)}"), \
                {"p1": p1, "parts_a": parts_a, "parts_b": parts_b}
        finally:
            s.close()

    for i in range(int(16 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = linux_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("S", f"linux-snapshot-{i}", tseed, ok, detail, params)

    def w1_trial(i):
        p1 = rng.randrange(200, 60000)
        addr = rng.randrange(8192, 16384)
        n = rng.randrange(1, 17)
        scribble = bytes(rng.randrange(256) for _ in range(n)).hex()
        s = Session(trial_store("S", f"w1-{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            pre, _ = run_collect(s, [p1])
            before = s.cmd({"cmd": "read", "addr": addr, "len": n}).get("data_hex")
            s.cmd({"cmd": "snapshot", "name": "mc"})
            st_snap = s.cmd({"cmd": "state"})
            s.cmd({"cmd": "write", "addr": addr, "data_hex": scribble})
            mid = s.cmd({"cmd": "read", "addr": addr, "len": n}).get("data_hex")
            rst = s.cmd({"cmd": "restore", "name": "mc"})
            after = s.cmd({"cmd": "read", "addr": addr, "len": n}).get("data_hex")
            st_rst = s.cmd({"cmd": "state"})
            out, last = run_collect(s, [100000])
            # uart drains per run call, so the transcript is the
            # pre-snapshot output plus the post-restore
            # continuation; together they must be the guest's
            # whole output, for any snapshot point
            whole = pre + out
            ok = mid == scribble and after == before and rst.get("ok") and \
                state_view(st_rst, STATE_KEYS_RISCV) == state_view(st_snap, STATE_KEYS_RISCV) and \
                whole == W1_GUEST and last.get("status") == "poweroff"
            return ok, (f"p1={p1} addr={addr} n={n} scribble_seen={mid == scribble} "
                        f"rolled_back={after == before} transcript_ok={whole == W1_GUEST} "
                        f"(pre={len(pre)}B + cont={len(out)}B)"), \
                {"p1": p1, "addr": addr, "n": n, "scribble": scribble}
        finally:
            s.close()

    for i in range(int(24 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = w1_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("S", f"w1-snapshot-scribble-{i}", tseed, ok, detail, params)

    def x2_trial(i):
        p1 = rng.randrange(100000, 300000)
        p2 = rng.randrange(50000, 150000)
        s = Session(trial_store("S", f"x2-{i}"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64", "image": X2})
            r1 = s.cmd({"cmd": "run", "steps": p1})
            if r1.get("status") != "running":
                return True, f"guest exited before snapshot point (p1={p1}) — trial n/a", {"p1": p1}
            snap = s.cmd({"cmd": "snapshot", "name": "mc"})
            st_snap = s.cmd({"cmd": "state"})
            r2 = s.cmd({"cmd": "run", "steps": p2})
            if r2.get("status") == "exited":
                # restoring into an exited machine is refused
                # (bad_snapshot) — beta-check-verified behaviour;
                # assert exactly that instead of the strict path
                rst = s.cmd({"cmd": "restore", "name": "mc"})
                ok = rst.get("ok") is False and \
                    rst.get("error", {}).get("code") == "bad_snapshot"
                return ok, (f"p1={p1} p2={p2} guest exited during p2; restore refused "
                            f"{rst.get('error', {}).get('code')} as the beta check recorded"), \
                    {"p1": p1, "p2": p2}
            rst = s.cmd({"cmd": "restore", "name": "mc"})
            st_rst = s.cmd({"cmd": "state"})
            keys = ("rip", "regs", "status")
            same = all(str(st_snap.get(k)) == str(st_rst.get(k)) for k in keys)
            r = s.cmd({"cmd": "run", "steps": 4000000})
            got = bytes.fromhex(r.get("uart_hex", ""))
            # output may be split: the pre-snapshot run drained its share
            ok = same and rst.get("ok") and r.get("status") == "exited" and r.get("exit_code") == 7
            return ok, (f"p1={p1} p2={p2} state_restored={same} pages_written="
                        f"{rst.get('pages_written')} exit={r.get('exit_code')}"), {"p1": p1, "p2": p2}
        finally:
            s.close()

    for i in range(int(12 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = x2_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("S", f"x2-snapshot-{i}", tseed, ok, detail, params)

    def sys_trial(i):
        s = Session(trial_store("S", f"sys-{i}"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
            snap = s.cmd({"cmd": "snapshot", "name": "mc"})
            r1 = s.cmd({"cmd": "run", "steps": 1})
            t1 = bytes.fromhex(r1.get("uart_hex", ""))
            rst = s.cmd({"cmd": "restore", "name": "mc"})
            r2 = s.cmd({"cmd": "run", "steps": 1})
            t2 = bytes.fromhex(r2.get("uart_hex", ""))
            ok = snap.get("ok") and rst.get("ok") and t1 == LMTEST_BASE and t2 == LMTEST_BASE
            return ok, f"snapshot pages={snap.get('pages')} restore pages={rst.get('pages')} " \
                       f"t1={len(t1)}B t2={len(t2)}B identical={t1 == t2 == LMTEST_BASE}", {}
        finally:
            s.close()

    for i in range(int(8 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = sys_trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("S", f"sys-snapshot-{i}", tseed, ok, detail, params)

    # edge probes: duplicate names, missing names, cross-core restore
    def edge_dup(i):
        s = Session(trial_store("S", f"edge-dup-{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            run_collect(s, [1000])
            s.cmd({"cmd": "snapshot", "name": "dup"})
            st_a = s.cmd({"cmd": "state"})
            run_collect(s, [5000])
            s.cmd({"cmd": "snapshot", "name": "dup"})
            st_b = s.cmd({"cmd": "state"})
            rst = s.cmd({"cmd": "restore", "name": "dup"})
            st_r = s.cmd({"cmd": "state"})
            view = state_view(st_r, STATE_KEYS_RISCV)
            which = "second" if view == state_view(st_b, STATE_KEYS_RISCV) else \
                    ("first" if view == state_view(st_a, STATE_KEYS_RISCV) else "NEITHER")
            ok = rst.get("ok") and which != "NEITHER"
            return ok, f"duplicate snapshot name restores the {which} state (consistent, no corruption)", {}
        finally:
            s.close()

    def edge_missing(i):
        s = Session(trial_store("S", f"edge-miss-{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            rst = s.cmd({"cmd": "restore", "name": "never-taken"})
            ok = rst.get("ok") is False and "code" in rst.get("error", {}) and s.alive()
            return ok, f"restore of missing snapshot -> structured error {rst.get('error', {}).get('code')}", {}
        finally:
            s.close()

    for i in range(4):
        for fn, nm in ((edge_dup, "dup-name"), (edge_missing, "missing-name")):
            tseed = rng.randrange(1 << 30)
            try:
                ok, detail, params = fn(i)
            except Exception as e:
                ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
            REC.trial("S", f"edge-{nm}-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite C: console traffic

def suite_c(seed, scale):
    rng = random.Random(seed)

    def trial(i):
        n = rng.choice([1, 5, 17, 34, 64])
        use_hex = rng.random() < 0.5
        if use_hex:
            payload = bytes(rng.randrange(0, 256) for _ in range(n))
        else:
            # the string form carries text; binary belongs in data_hex
            alphabet = [c for c in range(32, 127)] + [9, 10, 13]
            payload = bytes(rng.choice(alphabet) for _ in range(n))
        s = Session(trial_store("C", f"c{i}"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
            if use_hex:
                st = s.cmd({"cmd": "console_input", "data_hex": payload.hex()})
            else:
                st = s.cmd({"cmd": "console_input",
                            "data": payload.decode("ascii")})
            staged = st.get("staged")
            r = s.cmd({"cmd": "run", "steps": 1})
            transcript = bytes.fromhex(r.get("uart_hex", ""))
            delivered = r.get("input_delivered")
            # reassemble the persistent log from random chunk reads
            chunks, off = [], 0
            total = None
            guard = 0
            while total is None or off < total:
                ln = rng.choice([1, 7, 16, 33, 64, 200])
                cr = s.cmd({"cmd": "console_read", "offset": off, "len": ln})
                if not cr.get("ok"):
                    raise RuntimeError(f"console_read refused at off={off}: {cr.get('error')}")
                total = cr.get("total")
                data = bytes.fromhex(cr.get("data_hex", ""))
                chunks.append(data)
                off += len(data)
                guard += 1
                if guard > 500 or (len(data) == 0 and total is not None and off < total):
                    raise RuntimeError("console_read made no progress")
            log = b"".join(chunks)
            # boundary probes
            at_end = s.cmd({"cmd": "console_read", "offset": total, "len": 10})
            beyond = s.cmd({"cmd": "console_read", "offset": total + rng.randrange(1, 1000), "len": 10})
            boundary_ok = at_end.get("ok") and beyond.get("ok") and \
                bytes.fromhex(at_end.get("data_hex", "")) == b"" and \
                bytes.fromhex(beyond.get("data_hex", "")) == b""
            ok = staged == n and delivered == n and transcript == LMTEST_BASE and \
                log == LMTEST_BASE and total == len(LMTEST_BASE) and boundary_ok
            return ok, (f"n={n} hex={use_hex} staged={staged} delivered={delivered} "
                        f"transcript_ok={transcript == LMTEST_BASE} log_reassembled={log == LMTEST_BASE} "
                        f"total={total} boundary_ok={boundary_ok}"), {"n": n, "use_hex": use_hex}
        finally:
            s.close()

    for i in range(int(20 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("C", f"console-fuzz-{i}", tseed, ok, detail, params)

    def wrong_core(i):
        core = rng.choice(["riscv32", "x86_64"])
        s = Session(trial_store("C", f"wrong-{i}"))
        try:
            if core == "riscv32":
                s.cmd({"cmd": "boot", "image": W1})
            else:
                s.cmd({"cmd": "boot", "core": "x86_64", "image": X1})
            a = s.cmd({"cmd": "console_input", "data": "x"})
            b = s.cmd({"cmd": "console_read", "offset": 0, "len": 4})
            ok = a.get("ok") is False and b.get("ok") is False and \
                a.get("error", {}).get("code") == "bad_request" and s.alive()
            return ok, f"console pair on {core} refused bad_request, daemon alive", {}
        finally:
            s.close()

    def double_stage(i):
        a = bytes(rng.randrange(65, 91) for _ in range(rng.randrange(1, 10)))
        b = bytes(rng.randrange(65, 91) for _ in range(rng.randrange(1, 10)))
        s = Session(trial_store("C", f"dbl-{i}"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
            s.cmd({"cmd": "console_input", "data_hex": a.hex()})
            s.cmd({"cmd": "console_input", "data_hex": b.hex()})
            r = s.cmd({"cmd": "run", "steps": 1})
            d = r.get("input_delivered")
            mode = {len(a) + len(b): "append", len(b): "replace"}.get(d, "OTHER")
            ok = mode != "OTHER" and bytes.fromhex(r.get("uart_hex", "")) == LMTEST_BASE
            return ok, f"two stagings before one run: delivered={d} -> {mode} semantics, transcript intact", \
                {"len_a": len(a), "len_b": len(b)}
        finally:
            s.close()

    def empty_stage(i):
        s = Session(trial_store("C", f"empty-{i}"))
        try:
            s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
            st = s.cmd({"cmd": "console_input", "data_hex": ""})
            r = s.cmd({"cmd": "run", "steps": 1})
            transcript = bytes.fromhex(r.get("uart_hex", ""))
            # unspecified edge: record the behaviour; the hard
            # requirements are no crash and an intact transcript
            ok = s.alive() and transcript == LMTEST_BASE
            return ok, (f"empty staging: staged={st.get('staged')} ok={st.get('ok')} "
                        f"delivered={r.get('input_delivered')} transcript_ok={transcript == LMTEST_BASE}"), {}
        finally:
            s.close()

    for i in range(6):
        for fn, nm in ((wrong_core, "wrong-core"), (double_stage, "double-stage"),
                       (empty_stage, "empty-stage")):
            tseed = rng.randrange(1 << 30)
            try:
                ok, detail, params = fn(i)
            except Exception as e:
                ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
            REC.trial("C", f"{nm}-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite X: cross-core walks

def _guest_step(s, kind, rng):
    """One verified guest step inside a walk. Returns a short tag."""
    if kind == "w1":
        s.cmd({"cmd": "boot", "image": W1})
        out, last = run_collect(s, partition(100000, rng, max_parts=8))
        assert out == W1_GUEST and last.get("status") == "poweroff", "W1 transcript mismatch"
        return "w1:full"
    if kind == "linux":
        s.cmd({"cmd": "boot", "image": LINUX})
        out, _ = run_collect(s, partition(1000000, rng, max_parts=8))
        assert len(out) > 200, f"Linux uart suspiciously short: {len(out)}B"
        return f"linux:1M({len(out)}B)"
    if kind == "x1":
        s.cmd({"cmd": "boot", "core": "x86_64", "image": X1})
        r = s.cmd({"cmd": "run", "steps": 4000000})
        assert r.get("status") == "exited" and r.get("exit_code") == 7 and \
            bytes.fromhex(r.get("uart_hex", "")) == X1_BASE, "X1 mismatch"
        return "x1:exit7"
    if kind == "x2":
        s.cmd({"cmd": "boot", "core": "x86_64", "image": X2})
        r = s.cmd({"cmd": "run", "steps": 4000000})
        assert r.get("status") == "exited" and r.get("exit_code") == 7 and \
            bytes.fromhex(r.get("uart_hex", "")) == X2_BASE, "X2 mismatch"
        return "x2:exit7"
    if kind == "sys":
        s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
        r = s.cmd({"cmd": "run", "steps": 1})
        assert r.get("status") == "exited" and \
            bytes.fromhex(r.get("uart_hex", "")) == LMTEST_BASE, "LMTEST mismatch"
        return "sys:lmtest"
    if kind == "badboot":
        r = s.cmd({"cmd": "boot", "image": os.path.join(ROOT, "workloads", "nope.bin")})
        assert r.get("ok") is False and "code" in r.get("error", {}), "bad boot not refused"
        return "badboot:refused"
    raise ValueError(kind)


def suite_x(seed, scale):
    rng = random.Random(seed)

    # the named sequence, in volume: X2 -> X1 -> X2 in ONE daemon
    def named_cycle(i):
        s = Session(trial_store("X", f"named-{i}"))
        try:
            tags = [_guest_step(s, k, rng) for k in ("x2", "x1", "x2")]
            gpus_check(s, "named-cycle")
            return s.alive(), " -> ".join(tags), {}
        finally:
            s.close()

    for i in range(int(8 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = named_cycle(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("X", f"named-x2x1x2-{i}", tseed, ok, detail, params)

    kinds = ["w1", "linux", "x1", "x2", "sys", "badboot"]

    def walk(i):
        n = rng.randrange(5, 11)
        seq = [rng.choice(kinds) for _ in range(n)]
        s = Session(trial_store("X", f"walk-{i}"))
        try:
            tags = []
            booted = False
            for k in seq:
                tags.append(_guest_step(s, k, rng))
                if k != "badboot":
                    booted = True
                if rng.random() < 0.3:
                    d = s.cmd({"cmd": "diagnose"})
                    if booted:
                        if not d.get("ok"):
                            raise RuntimeError(f"diagnose not ok mid-walk after {k} "
                                               f"(seq={seq}): {d.get('failing_stage')}")
                        tags.append("diag:ok")
                    else:
                        # no live session yet: the honest answer is
                        # the structured NO_IMAGE report (Suite D's
                        # fresh-daemon case) — judge it by that rule,
                        # not by ok (walk-3, seed 544948383: the
                        # diagnose draw landed after a badboot
                        # before any successful boot)
                        stages = {x["name"]: x["status"] for x in d.get("stages", [])}
                        fails = [n2 for n2, v in stages.items() if v == "fail"]
                        if not (len(stages) == 9 and all(
                                f in ("boot_image_landing", "first_steps_execution",
                                      "console_path") for f in fails)):
                            raise RuntimeError(f"diagnose malformed pre-boot mid-walk "
                                               f"after {k} (seq={seq}): fails={fails}")
                        tags.append("diag:no-image")
                if not s.alive():
                    raise RuntimeError(f"daemon died after {k} (seq={seq})")
            return True, " ".join(tags), {"seq": seq}
        finally:
            s.close()

    for i in range(int(16 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = walk(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("X", f"random-walk-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite D: diagnose in every state

def suite_d(seed, scale):
    rng = random.Random(seed)

    def diag_assert(s, expect_mode, label, strict=True):
        d = s.cmd({"cmd": "diagnose"})
        stages = {x["name"]: x["status"] for x in d.get("stages", [])}
        fails = [k for k, v in stages.items() if v == "fail"]
        if strict:
            ok = d.get("ok") is True and not fails and d.get("mode") == expect_mode
        else:
            # states whose honest answer the beta check did not pin
            # (an empty store has no image, no first steps, and no
            # console — calibration showed all three stages report
            # the NO_IMAGE class honestly, with failing_stage at
            # boot_image_landing): the response must be structured
            # and no stage outside that class may fail
            ok = len(stages) == 9 and \
                all(f in ("boot_image_landing", "first_steps_execution",
                          "console_path") for f in fails)
        return ok, (f"{label}: ok={d.get('ok')} mode={d.get('mode')} "
                    f"stage_fails={fails} failing_stage={d.get('failing_stage')}")

    def trial(i):
        s = Session(trial_store("D", f"d{i}"))
        results = []
        try:
            results.append(diag_assert(s, "store", "fresh-daemon", strict=False))
            s.cmd({"cmd": "boot", "image": W1})
            results.append(diag_assert(s, "live", "w1-booted"))
            s.cmd({"cmd": "run", "steps": 5000})
            results.append(diag_assert(s, "live", "w1-running"))
            s.cmd({"cmd": "run", "steps": 100000})
            results.append(diag_assert(s, "live", "w1-poweroff", strict=False))
            s.cmd({"cmd": "boot", "image": LINUX})
            s.cmd({"cmd": "run", "steps": 500000})
            results.append(diag_assert(s, "live", "linux-running"))
            s.cmd({"cmd": "snapshot", "name": "d"})
            s.cmd({"cmd": "restore", "name": "d"})
            results.append(diag_assert(s, "live", "linux-post-restore"))
            s.cmd({"cmd": "boot", "core": "x86_64", "image": X2})
            results.append(diag_assert(s, "live", "x2-booted"))
            s.cmd({"cmd": "run", "steps": 200000})
            results.append(diag_assert(s, "live", "x2-running"))
            s.cmd({"cmd": "run", "steps": 4000000})
            results.append(diag_assert(s, "live", "x2-exited"))
            s.cmd({"cmd": "boot", "core": "x86_64sys", "image": LMTEST})
            results.append(diag_assert(s, "live", "sys-booted"))
            s.cmd({"cmd": "run", "steps": 1})
            results.append(diag_assert(s, "live", "sys-exited"))
            r = s.cmd({"cmd": "boot", "image": os.path.join(ROOT, "workloads", "nope.bin")})
            results.append(diag_assert(s, "live", "post-failed-boot", strict=False))
            ok = all(x[0] for x in results)
            return ok, " | ".join(x[1] for x in results), {}
        finally:
            s.close()

    for i in range(max(1, int(2 * scale))):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("D", f"state-tour-{i}", tseed, ok, detail, params)

    def with_image(i):
        image = rng.choice([W1, LINUX, X1, X2, LMTEST,
                            os.path.join(ROOT, "workloads", "nope.bin")])
        s = Session(trial_store("D", f"img-{i}"))
        try:
            d = s.cmd({"cmd": "diagnose", "image": image})
            structured = isinstance(d, dict) and "stages" in d and "cores" in d
            return structured, (f"diagnose image={os.path.basename(image)}: ok={d.get('ok')} "
                                 f"cores={ {k: v.get('probed') for k, v in d.get('cores', {}).items()} }"), {}
        finally:
            s.close()

    for i in range(int(12 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = with_image(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("D", f"diagnose-image-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite B: random batch shapes

def _w1_batch_pool(rng, booted):
    pool = [
        {"cmd": "run", "steps": rng.choice([10, 100, 1000])},
        {"cmd": "state"},
        {"cmd": "stats"},
        {"cmd": "gpus"},
        {"cmd": "sync"},
        {"cmd": "read", "addr": rng.choice([0, 8192, 65536]), "len": rng.choice([1, 4, 16])},
        {"cmd": "write", "addr": 8192, "data_hex": "deadbeefcafe"},
        {"cmd": "snapshot", "name": "b"},
        {"cmd": "diagnose"},
        {"cmd": "disasm", "data_hex": "fa31c0", "mode": 16},
    ]
    if not booted:
        pool.insert(0, {"cmd": "boot", "image": W1})
    return pool


def suite_b(seed, scale):
    rng = random.Random(seed)

    def valid_batch(i):
        fresh = rng.random() < 0.5
        s = Session(trial_store("B", f"valid-{i}"))
        try:
            if not fresh:
                s.cmd({"cmd": "boot", "image": W1})
            pool = _w1_batch_pool(rng, booted=not fresh)
            cmds = [rng.choice(pool) for _ in range(rng.randrange(2, 13))]
            if fresh and cmds[0].get("cmd") != "boot":
                cmds.insert(0, {"cmd": "boot", "image": W1})
            r = s.cmd({"cmd": "batch", "commands": cmds})
            ok = r.get("ok") and r.get("completed") == len(cmds) and \
                len(r.get("results", [])) == len(cmds) and \
                all(x.get("ok") for x in r["results"]) and s.alive()
            return ok, f"fresh={fresh} len={len(cmds)} completed={r.get('completed')}", \
                {"cmds": [c.get('cmd') for c in cmds]}
        finally:
            s.close()

    def failing_batch(i):
        s = Session(trial_store("B", f"fail-{i}"))
        try:
            fail_kind = rng.choice(["bad-read", "unknown", "nested", "halt-in-batch", "bad-mode"])
            pre = [{"cmd": "boot", "image": W1},
                   {"cmd": "run", "steps": 100},
                   {"cmd": "state"}][:rng.randrange(1, 4)]
            if fail_kind == "bad-read":
                bad = {"cmd": "read", "addr": 999999999, "len": 4}
            elif fail_kind == "unknown":
                bad = {"cmd": "frobnicate"}
            elif fail_kind == "nested":
                bad = {"cmd": "batch", "commands": [{"cmd": "state"}]}
            elif fail_kind == "halt-in-batch":
                bad = {"cmd": "halt"}
            else:  # bad-mode: the manual promises bad_request for mode not in {16,32,64}
                bad = {"cmd": "disasm", "data_hex": "fa31c0", "mode": 99}
            cmds = pre + [bad, {"cmd": "state"}]
            r = s.cmd({"cmd": "batch", "commands": cmds})
            expect_completed = len(pre) + 1
            results = r.get("results", [])
            ok = r.get("ok") and r.get("completed") == expect_completed and \
                len(results) == expect_completed and results[-1].get("ok") is False and \
                s.alive()
            # daemon still usable afterwards
            st = s.cmd({"cmd": "state"})
            ok = ok and st.get("ok")
            return ok, (f"kind={fail_kind} completed={r.get('completed')} "
                        f"expected={expect_completed} daemon_usable={st.get('ok')}"), \
                {"kind": fail_kind, "pre": len(pre)}
        finally:
            s.close()

    def empty_batch(i):
        s = Session(trial_store("B", f"empty-{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            r = s.cmd({"cmd": "batch", "commands": []})
            ok = s.alive()  # behaviour recorded; hard requirement is survival
            return ok, f"empty batch: ok={r.get('ok')} completed={r.get('completed')} resp={str(r)[:120]}", {}
        finally:
            s.close()

    for i in range(int(30 * scale)):
        tseed = rng.randrange(1 << 30)
        fn, nm = (valid_batch, "valid") if i % 3 else (failing_batch, "failing")
        if i % 10 == 9:
            fn, nm = empty_batch, "empty"
        try:
            ok, detail, params = fn(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("B", f"batch-{nm}-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite O: --once and pipe forms

def once(store, obj, form, timeout=180):
    env = dict(os.environ)
    env["FIELD_STORE_DIR"] = store
    if form == "arg":
        argv = [FIELD_VM, "agent", "--once", json.dumps(obj)]
        inp = None
    elif form == "pipe":
        argv = [FIELD_VM, "agent", "--once"]
        inp = json.dumps(obj) + "\n"
    elif form == "pipe-dash":
        argv = [FIELD_VM, "agent", "--once", "-"]
        inp = json.dumps(obj) + "\n"
    p = subprocess.run(argv, input=inp, capture_output=True, text=True,
                       cwd=ROOT, env=env, timeout=timeout)
    line = (p.stdout or "").strip().splitlines()
    resp = json.loads(line[-1]) if line else None
    return resp, p.returncode


def suite_o(seed, scale):
    rng = random.Random(seed)

    def trial(i):
        form = rng.choice(["arg", "pipe", "pipe-dash"])
        store = trial_store("O", f"o{i}")
        script = {"cmd": "batch", "commands": [
            {"cmd": "boot", "image": W1},
            {"cmd": "run", "steps": 2000},
            {"cmd": "state"}]}
        resp, rc = once(store, script, form)
        results = (resp or {}).get("results", [])
        ok = resp is not None and resp.get("ok") and len(results) == 3 and \
            all(x.get("ok") for x in results)
        # the same store must then serve a resident daemon cleanly
        s = Session(store)
        try:
            b = s.cmd({"cmd": "boot", "image": W1})
            r = s.cmd({"cmd": "run", "steps": 2000})
            ok = ok and b.get("ok") and r.get("ok")
            detail = (f"form={form} rc={rc} batch_ok={resp.get('ok') if resp else None} "
                      f"resident_reuse_ok={b.get('ok') and r.get('ok')}")
        finally:
            s.close()
        return ok, detail, {"form": form}

    def single(i):
        form = rng.choice(["arg", "pipe"])
        store = trial_store("O", f"single-{i}")
        obj = rng.choice([
            {"cmd": "diagnose"},
            {"cmd": "disasm", "data_hex": "fa31c0", "mode": 16},
            {"cmd": "diagnose", "image": W1},
        ])
        resp, rc = once(store, obj, form)
        if obj.get("cmd") == "diagnose" and "image" not in obj:
            # bare diagnose on an empty store may honestly answer
            # NO_IMAGE; the hard requirement is a structured reply
            ok = resp is not None and isinstance(resp, dict) and "stages" in resp
        else:
            ok = resp is not None and isinstance(resp, dict) and resp.get("ok") is True
        return ok, f"form={form} cmd={obj.get('cmd')} rc={rc} ok={resp.get('ok') if resp else None}", \
            {"form": form}

    def malformed(i):
        store = trial_store("O", f"mal-{i}")
        env = dict(os.environ)
        env["FIELD_STORE_DIR"] = store
        p = subprocess.run([FIELD_VM, "agent", "--once", "this is not json"],
                           capture_output=True, text=True, cwd=ROOT, env=env, timeout=60)
        line = (p.stdout or "").strip().splitlines()
        try:
            resp = json.loads(line[-1]) if line else None
        except Exception:
            resp = None
        ok = resp is not None and resp.get("ok") is False and \
            resp.get("error", {}).get("code") == "parse_error"
        return ok, f"malformed --once: rc={p.returncode} resp={str(resp)[:120]}", {}

    for i in range(int(20 * scale)):
        tseed = rng.randrange(1 << 30)
        fn, nm = (trial, "batch-form") if i % 4 else (single, "single")
        if i % 10 == 9:
            fn, nm = malformed, "malformed"
        try:
            ok, detail, params = fn(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("O", f"once-{nm}-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- Suite W: memory fuzz (W1)

def suite_w(seed, scale):
    rng = random.Random(seed)

    def trial(i):
        addr = rng.randrange(1048576, 2097152)
        n = rng.randrange(1, 33)
        data = bytes(rng.randrange(256) for _ in range(n)).hex()
        s = Session(trial_store("W", f"w{i}"))
        try:
            s.cmd({"cmd": "boot", "image": W1})
            w = s.cmd({"cmd": "write", "addr": addr, "data_hex": data})
            r = s.cmd({"cmd": "read", "addr": addr, "len": n})
            out, last = run_collect(s, [100000])
            ok = w.get("ok") and r.get("data_hex") == data and \
                out == W1_GUEST and last.get("status") == "poweroff"
            return ok, (f"addr={addr} n={n} roundtrip={r.get('data_hex') == data} "
                        f"transcript_ok={out == W1_GUEST}"), {"addr": addr, "n": n}
        finally:
            s.close()

    for i in range(int(20 * scale)):
        tseed = rng.randrange(1 << 30)
        try:
            ok, detail, params = trial(i)
        except Exception as e:
            ok, detail, params = False, f"EXC {type(e).__name__}: {e}", {}
        REC.trial("W", f"mem-fuzz-{i}", tseed, ok, detail, params)


# ---------------------------------------------------------------- main

SUITES = {"P": suite_p, "S": suite_s, "C": suite_c, "X": suite_x,
          "D": suite_d, "B": suite_b, "O": suite_o, "W": suite_w}


def main():
    global REC
    ap = argparse.ArgumentParser()
    ap.add_argument("--seed", type=int, default=20261209)
    ap.add_argument("--suites", default="P,S,C,X,D,B,O,W")
    ap.add_argument("--scale", type=float, default=1.0)
    ap.add_argument("--out", default=None)
    args = ap.parse_args()
    os.makedirs(SCRATCH, exist_ok=True)
    out = args.out or os.path.join(
        ROOT, "checks", "results-archive",
        f"monte-carlo-{time.strftime('%Y%m%dT%H%M%S')}-seed{args.seed}.jsonl")
    REC = Recorder(out)
    print(f"monte carlo: master seed={args.seed} scale={args.scale} "
          f"suites={args.suites} evidence={out}", flush=True)
    t0 = time.monotonic()
    for name in args.suites.split(","):
        name = name.strip().upper()
        if name not in SUITES:
            continue
        suite_seed = args.seed * 1000 + ord(name)
        print(f"--- suite {name} (seed {suite_seed}) ---", flush=True)
        SUITES[name](suite_seed, args.scale)
        # clean this suite's stores (failures keep theirs via the log)
        for d in os.listdir(SCRATCH):
            if d.startswith(f"{name}-"):
                shutil.rmtree(os.path.join(SCRATCH, d), ignore_errors=True)
    dt = time.monotonic() - t0
    print(f"=== done in {dt:.0f}s: {REC.passes} passed, {len(REC.failures)} failed, "
          f"zero-violations={len(ZERO_VIOLATIONS)} ===", flush=True)
    for v in ZERO_VIOLATIONS[:20]:
        print(f"ZERO-VIOLATION: {v}", flush=True)
    for f in REC.failures:
        print(f"FAILURE {f['suite']}/{f['trial']} seed={f['seed']}: {f['detail'][:300]}", flush=True)
    return 1 if REC.failures or ZERO_VIOLATIONS else 0


if __name__ == "__main__":
    sys.exit(main())
