"""Drive a field-vm agent daemon over its JSON-lines protocol.

Used by the check battery and the agent demo. One daemon process is
spawned per AgentSession; commands are dicts, responses are parsed
JSON dicts — every response MUST parse, which the callers assert.
"""
import json
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIELD_VM = os.path.join(ROOT, "build", "field-vm")


class AgentSession:
    def __init__(self, store_dir):
        env = dict(os.environ)
        env["FIELD_STORE_DIR"] = store_dir
        self.proc = subprocess.Popen(
            [FIELD_VM, "agent"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            text=True, bufsize=1, env=env)
        self.store_dir = store_dir

    def cmd(self, obj):
        """Send one command; return (parsed_response, wall_seconds)."""
        line = json.dumps(obj)
        t0 = time.monotonic()
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()
        resp_line = self.proc.stdout.readline()
        dt = time.monotonic() - t0
        if not resp_line:
            raise RuntimeError(f"daemon closed the protocol on: {line[:80]}")
        return json.loads(resp_line), dt

    def cmd_raw(self, text):
        """Send a raw line (malformed-input tests); return parsed response."""
        self.proc.stdin.write(text + "\n")
        self.proc.stdin.flush()
        resp_line = self.proc.stdout.readline()
        if not resp_line:
            raise RuntimeError("daemon closed the protocol on raw input")
        return json.loads(resp_line)

    def close(self):
        try:
            resp, _ = self.cmd({"cmd": "halt"})
            self.proc.wait(timeout=10)
            return resp
        except Exception:
            self.proc.kill()
            return None
