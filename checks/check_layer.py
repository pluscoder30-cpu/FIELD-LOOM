"""make convert-check: the layer-integrity gate on its own —
md5s of the byte-identical layer copy, its own self-check, and a
C/Python phase agreement sample through memtool."""
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAYER_DIR = os.path.join(ROOT, "field-vm", "field_layer_v2")
FIELD_VM = os.path.join(ROOT, "build", "field-vm")
sys.path.insert(0, LAYER_DIR)
import field_layer as fl  # noqa: E402

fails = []
for name, want in (("field_layer.py", "29458ebe5af20dee81f8d09396ff1ad3"),
                   ("check_field_layer_v2.py", "22ac07b1f020dde362347008e8d04d03")):
    got = hashlib.md5(open(os.path.join(LAYER_DIR, name), "rb").read()).hexdigest()
    print(f"[{'PASS' if got == want else 'FAIL'}] md5 {name} = {got}")
    if got != want:
        fails.append(name)

rc = subprocess.run([sys.executable, os.path.join(LAYER_DIR, "check_field_layer_v2.py")]).returncode
print(f"[{'PASS' if rc == 0 else 'FAIL'}] layer self-check rc={rc}")
if rc != 0:
    fails.append("self-check")

store = os.path.join(tempfile.mkdtemp(prefix="fv-cc-"), "s")
for step in (1, 528, 100000):
    out = subprocess.run([FIELD_VM, "memtool", store, "phase", str(step)],
                         capture_output=True, text=True).stdout.strip()
    ok = abs(float(out) - fl.phase_at(step)) < 1e-12
    print(f"[{'PASS' if ok else 'FAIL'}] phase agreement step {step}: C={out} python={fl.phase_at(step)}")
    if not ok:
        fails.append(f"phase-{step}")

print("convert-check:", "OK" if not fails else f"FAILED {fails}")
sys.exit(1 if fails else 0)
