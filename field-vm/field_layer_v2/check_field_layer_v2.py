"""Coordinator self-check for field layer v2 — run once before fan-out.

Exercises: landing/resolution, dynamic addressing (same name+payload
at a later epoch gets a different address), live agreement
(verify_address, incl. from a fresh instance), the dynamic binary
waveform (round-trip; identical bits still advance in phase; no zero
phase anywhere), carrier shape + coherence (intact = 1.0; tampered
store measures sub-threshold), dispatch across 356 units, spacing,
and the cross-process persistence gate.
"""
import json
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__))))
import field_layer as fl

failures = []


def check(name, ok, detail=""):
    print(f"[{'PASS' if ok else 'FAIL'}] {name} {detail}")
    if not ok:
        failures.append(name)


def _raises(fn):
    try:
        fn()
        return False
    except ValueError:
        return True


td = tempfile.mkdtemp(prefix="field-layer-v2-check-")
store = os.path.join(td, "store")
space = fl.FieldAddressSpace(store)

# landing / resolution
a1 = space.land("alpha", b"hello field")
check("resolve round-trip", space.resolve(a1) == b"hello field")
check("address is 256-bit hex", len(a1) == 64 and all(c in "0123456789abcdef" for c in a1))

# dynamic addressing: same name + payload, later epoch -> different address
a2 = space.land("alpha", b"hello field")
check("dynamic: same payload lands at a new address", a2 != a1)
check("dynamic: both resolve", space.resolve(a2) == b"hello field")

# live agreement
check("verify_address (same instance)", space.verify_address(a1) and space.verify_address(a2))
space2 = fl.FieldAddressSpace(store)
check("verify_address (fresh instance, live agreement)", space2.verify_address(a1))

# the waveform: no zero, always moving, round-trips
phases = fl.waveform_phases([0, 0, 0, 1, 1, 0, 1])
check("waveform round-trip", fl.waveform_bits(phases) == [0, 0, 0, 1, 1, 0, 1])
check("waveform never at zero phase", all(0.0 < p <= 2.0 * 3.141592653589793 for p in phases))
check("identical bits still advance (dynamic)", phases[0] != phases[1] != phases[2])
check("phase_at rejects step 0", _raises(lambda: fl.phase_at(0)))
aw = space.land_waveform("bits", [1, 0, 1, 1, 0])
decoded = fl.waveform_bits(json.loads(space.resolve(aw).decode("utf-8")))
check("land_waveform round-trip", decoded == [1, 0, 1, 1, 0])

# carrier + coherence
big = bytes(range(256)) * 40  # 10240 bytes, 20 carrier blocks
a3 = space.land("big", big)
check("carrier shape recorded", len(space.carrier_shape(a3)) == 20)
check("coherence intact == 1.0", space.coherence(a3) == 1.0)
check("is_coherent intact", space.is_coherent(a3))
entry = space.entry(a3)
pfile = os.path.join(store, "field_payloads.bin")
with open(pfile, "r+b") as fh:  # corrupt the second half of a3's blocks
    fh.seek(entry["offset"] + 5120)
    fh.write(b"\xff" * 5120)
c = space.coherence(a3)
check("coherence tampered < 1.0 and > 0", 0.0 < c < 1.0, f"(measured {c:.3f})")
check("is_coherent tampered is False", not space.is_coherent(a3))
check("threshold is his number", fl.COHERENCE_THRESHOLD == 0.5618)

# dispatch + spacing + phi
d = space.dispatch_unit(a1)
check("dispatch within constitution", 0 <= d["unit"] < 356 and d["of_total"] == 356 and d["phase"] > 0.0)
check("phi foundation", abs(fl.PHI - 1.618033988749895) < 1e-12)
check("spacing is 24 KB/TB", fl.ADDRESS_SPACING_BYTES_PER_TB == 24 * 1024)

# persistence gate, cross-process
code = (
    "import sys; sys.path.insert(0, %r); import field_layer as fl;"
    "s = fl.FieldAddressSpace(%r);"
    "print(s.resolve(%r) == b'hello field');"
    "print(s.verify_address(%r))"
) % (os.path.dirname(os.path.abspath(__file__)), store, a1, a1)
out = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True)
check("persistence gate cross-process", out.stdout.split() == ["True", "True"], out.stderr.strip()[:120])

print()
print("FAILURES:", failures if failures else "none")
sys.exit(1 if failures else 0)
