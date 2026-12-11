"""make agent-demo: the worked agent session from the README,
run live against a throwaway store. Prints the transcript;
the last line is DEMO OK only if every response parsed and the
restore verified."""
import json
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from agent_session import AgentSession  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W1 = os.path.join(ROOT, "workloads", "w1.bin")


def show(sent, resp):
    print(">>>", json.dumps(sent))
    print("<<<", json.dumps(resp)[:300])


def main():
    os.chdir(ROOT)  # the demo's relative image path resolves from the repo root
    td = tempfile.mkdtemp(prefix="fv-demo-")
    s = AgentSession(os.path.join(td, "store"))
    try:
        r, _ = s.cmd({"cmd": "boot", "image": "workloads/w1.bin"})
        show({"cmd": "boot", "image": "workloads/w1.bin"}, r)
        assert r["ok"]

        r, _ = s.cmd({"cmd": "run", "steps": 2000})
        show({"cmd": "run", "steps": 2000}, r)
        assert r["ok"] and r["status"] == "running"
        uart = bytes.fromhex(r["uart_hex"]).decode()
        print("    uart so far:", uart.splitlines()[0], "...")

        r, _ = s.cmd({"cmd": "snapshot", "name": "before-run"})
        show({"cmd": "snapshot", "name": "before-run"}, r)
        assert r["ok"]

        r, _ = s.cmd({"cmd": "batch", "commands": [
            {"cmd": "write", "addr": 8192, "data_hex": "deadbeefcafe"},
            {"cmd": "read", "addr": 8192, "len": 6}]})
        show({"cmd": "batch", "commands": ["write deadbeefcafe @8192", "read @8192"]}, r)
        assert r["results"][1]["data_hex"] == "deadbeefcafe"

        r, _ = s.cmd({"cmd": "run", "steps": 100000})
        show({"cmd": "run", "steps": 100000}, r)
        assert r["status"] == "poweroff"

        r, _ = s.cmd({"cmd": "restore", "name": "before-run"})
        show({"cmd": "restore", "name": "before-run"}, r)
        assert r["ok"] and r["cycles"] == "2000"

        r, _ = s.cmd({"cmd": "read", "addr": 8192, "len": 6})
        show({"cmd": "read", "addr": 8192, "len": 6}, r)
        assert r["data_hex"] == "000000000000", r["data_hex"]
        print("    the write is gone: the restore rolled memory back with the state")
    finally:
        s.close()
    print("DEMO OK")


if __name__ == "__main__":
    main()
