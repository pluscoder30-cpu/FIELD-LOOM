#!/usr/bin/env python3
"""FIELD LOOM(TM) — desktop console for the field virtual machine.

LAUNCH
------
Build the VM first (from the repository root):

    make build

Then:

    python3 gui/field_loom_gui.py          # Linux
    python  gui\\field_loom_gui.py          # Windows

Python standard library only (tkinter + subprocess + json). No
install, no sockets of its own: this window is a view/control
surface on the resident agent daemon (`build/field-vm agent`,
JSON lines over stdin/stdout) — the same protocol the check
battery drives. There is no second control path and no VM logic
in this file; every action below is one protocol command.

Every session writes a complete timestamped log into gui/logs/,
and runs its daemon against a fresh per-session field store under
gui/stores/ (kept on disk afterwards), matching how the check
battery drives the protocol.
"""

import json
import os
import queue
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import font as tkfont
from tkinter import ttk

# ---------------------------------------------------------------- paths

GUI_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(GUI_DIR)
LOG_DIR = os.path.join(GUI_DIR, "logs")
EMBLEM = os.path.join(ROOT, "trademark", "field-loom-emblem.png")

if os.name == "nt":
    AGENT_BIN = os.path.join(ROOT, "build", "field-vm.exe")
    if not os.path.exists(AGENT_BIN):
        AGENT_BIN = os.path.join(ROOT, "build", "field-vm")
else:
    AGENT_BIN = os.path.join(ROOT, "build", "field-vm")

DEFAULT_IMAGES = {
    "riscv32": os.path.join("workloads", "Image"),
    "x86_64": os.path.join("workloads", "x64", "x2-glibc.elf"),
    "x86_64sys": os.path.join("workloads", "sys", "lmtest.img"),
}
RISCV_IMAGE = DEFAULT_IMAGES["riscv32"]
SYS_IMAGE = DEFAULT_IMAGES["x86_64sys"]

# ---------------------------------------------------------------- palette
# Deep indigo + gold, from the emblem family (trademark/).

BG = "#141433"
PANEL = "#1B1B40"
PANEL_ALT = "#21214A"
INSET = "#0D0D24"
BORDER = "#3B3B6E"
GOLD = "#C9A227"
GOLD_LT = "#E3B341"
TEXT = "#F2EAD8"
MUTED = "#ABA5CC"
FAINT = "#7E79A6"
PASS = "#93CF8A"
FAIL = "#E8836B"
SKIP = "#8B86A8"

GATE = 0.5618


def pick_font(root, families, size, weight="normal"):
    """First available family from the stack, else Tk's default."""
    try:
        available = set(tkfont.families(root))
    except tk.TclError:
        available = set()
    for fam in families:
        if fam in available:
            return tkfont.Font(root=root, family=fam, size=size, weight=weight)
    return tkfont.Font(root=root, size=size, weight=weight)


# ---------------------------------------------------------------- logging

class SessionLog:
    """One timestamped log file per GUI session, kept across runs."""

    def __init__(self):
        os.makedirs(LOG_DIR, exist_ok=True)
        stamp = time.strftime("%Y%m%d-%H%M%S")
        self.path = os.path.join(LOG_DIR, "field-loom-%s.log" % stamp)
        self._fh = open(self.path, "a", encoding="utf-8", buffering=1)
        self.write("SESSION", "FIELD LOOM GUI session started")
        self.write("SESSION", "agent binary: %s" % AGENT_BIN)

    def write(self, kind, text):
        ts = time.strftime("%H:%M:%S")
        for line in str(text).splitlines() or [""]:
            try:
                self._fh.write("[%s] %-8s %s\n" % (ts, kind, line))
            except (OSError, ValueError):
                pass

    def close(self):
        try:
            self.write("SESSION", "GUI session ended")
            self._fh.close()
        except OSError:
            pass


# ---------------------------------------------------------------- agent link

class AgentLink:
    """The resident agent daemon: JSON lines over pipes, nothing else.

    Commands are written from the caller's thread (a pipe write of
    one line is quick); responses are read on a daemon thread and
    matched FIFO to the callbacks registered by send(). The UI
    thread never blocks on the daemon: callbacks are invoked from
    the GUI's `after` poll loop.
    """

    def __init__(self, log, on_dead):
        self.log = log
        self.on_dead = on_dead
        self.proc = None
        self.alive = False
        self._resp_q = queue.Queue()
        self._pending = []            # FIFO of (sent_obj, callback)
        self._lock = threading.Lock()
        self.stderr_path = None

    def start(self):
        """Spawn the daemon. Returns an error string, or None."""
        if not os.path.isfile(AGENT_BIN):
            msg = ("agent binary not found: %s\n"
                   "Build it first, from the repository root:  make build"
                   % AGENT_BIN)
            self.log.write("AGENT", msg)
            return msg
        env = dict(os.environ)
        if "FIELD_STORE_DIR" not in env:
            # One field store per GUI session, under gui/stores/ —
            # the same per-session pattern the check battery and the
            # agent demo use (one AgentSession, one store). This is
            # the GUI's chosen session hygiene, not a workaround for
            # a live defect: the stale Bochs image lock a reused
            # store once carried in its staging directory
            # (<store>.sys-stage), which faulted later x86_64sys
            # runs, was repaired in stage 5 of the rebuild — the
            # sys session cleans its staging per boot, clears the
            # lock before each run and removes it after reaping,
            # verified by the battery check
            # sys-double-boot-same-store. A fresh store per session
            # is simply kept as the GUI's pattern, matching the
            # battery/demo pattern. Stores are kept on disk, never
            # deleted by the GUI.
            stores = os.path.join(GUI_DIR, "stores")
            os.makedirs(stores, exist_ok=True)
            env["FIELD_STORE_DIR"] = os.path.join(
                stores, "field-loom-%s" % time.strftime("%Y%m%d-%H%M%S"))
        # The daemon's stderr (core diagnostics) goes to a companion
        # file, never into the protocol stream.
        self.stderr_path = self.log.path + ".agent-stderr"
        try:
            err_fh = open(self.stderr_path, "ab", buffering=0)
        except OSError:
            err_fh = subprocess.DEVNULL
        try:
            self.proc = subprocess.Popen(
                [AGENT_BIN, "agent"], stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=err_fh, text=True,
                bufsize=1, cwd=ROOT, env=env)
        except OSError as exc:
            msg = "could not start the agent daemon: %s" % exc
            self.log.write("AGENT", msg)
            return msg
        self.alive = True
        self.log.write("AGENT", "daemon started (pid %d), store %s"
                       % (self.proc.pid, env["FIELD_STORE_DIR"]))
        t = threading.Thread(target=self._reader, daemon=True)
        t.start()
        return None

    def _reader(self):
        try:
            for line in self.proc.stdout:
                self._resp_q.put(line)
        except (OSError, ValueError):
            pass
        self._resp_q.put(None)        # EOF sentinel: daemon is gone

    def send(self, obj, callback=None):
        """Queue one command. callback(resp_dict) runs on the UI thread."""
        if not self.alive or self.proc is None:
            err = {"ok": False, "error": {
                "code": "agent_not_running",
                "message": "the agent daemon is not running"}}
            if callback:
                callback(err)
            return False
        line = json.dumps(obj)
        with self._lock:
            self._pending.append((obj, callback))
            try:
                self.proc.stdin.write(line + "\n")
                self.proc.stdin.flush()
            except (OSError, ValueError) as exc:
                self._pending.pop()
                self.log.write("ERROR", "pipe write failed: %s" % exc)
                if callback:
                    callback({"ok": False, "error": {
                        "code": "pipe_broken", "message": str(exc)}})
                return False
        self.log.write("SEND", line)
        return True

    def poll(self):
        """Drain arrived responses; invoke callbacks. UI thread only."""
        while True:
            try:
                line = self._resp_q.get_nowait()
            except queue.Empty:
                return
            if line is None:
                self.alive = False
                self.log.write("AGENT", "daemon closed the protocol (EOF)")
                pending, self._pending = self._pending, []
                for _obj, cb in pending:
                    if cb:
                        cb({"ok": False, "error": {
                            "code": "agent_died",
                            "message": "the agent daemon exited"}})
                self.on_dead()
                return
            self.log.write("RECV", line.rstrip("\n"))
            try:
                resp = json.loads(line)
            except ValueError:
                resp = {"ok": False, "error": {
                    "code": "bad_json",
                    "message": "unparsable daemon output: %s"
                               % line.strip()[:200]}}
            with self._lock:
                item = self._pending.pop(0) if self._pending else (None, None)
            cb = item[1]
            if cb:
                cb(resp)

    def stop(self):
        if self.proc is not None:
            try:
                if self.proc.poll() is None:
                    self.proc.terminate()
                    self.proc.wait(timeout=3)
            except (OSError, subprocess.SubprocessError):
                try:
                    self.proc.kill()
                except OSError:
                    pass
            self.proc = None
        self.alive = False


# ---------------------------------------------------------------- helpers

def fmt_num(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, float):
        return "%.6g" % v
    return str(v)


def uart_text(resp):
    """Decode a response's uart_hex into display text ('' if none)."""
    hx = resp.get("uart_hex") if isinstance(resp, dict) else None
    if not hx:
        return ""
    try:
        raw = bytes.fromhex(hx)
    except ValueError:
        return ""
    text = raw.decode("utf-8", errors="replace").replace("\r\n", "\n") \
              .replace("\r", "\n")
    # Guest UART streams can carry NUL bytes (the Linux boot log
    # starts with one). A NUL would silently truncate the string at
    # the Tcl boundary — the whole console insert would vanish —
    # and other C0 controls have no business in a text pane or a
    # log file, so they are dropped here, once, for every surface.
    return "".join(c for c in text
                   if c in "\n\t" or (ord(c) >= 0x20 and ord(c) != 0x7F))


def resp_error(resp):
    if isinstance(resp, dict) and resp.get("ok") is False:
        err = resp.get("error") or {}
        return "%s: %s" % (err.get("code", "error"),
                           err.get("message", "unknown error"))
    return None


# ---------------------------------------------------------------- the app

class FieldLoomApp:
    def __init__(self, root):
        self.root = root
        self.log = SessionLog()
        self.link = AgentLink(self.log, self._on_agent_dead)
        self.booted = False
        self.running_status = None       # last run status string
        self.auto_run = tk.BooleanVar(value=False)
        self._diag_rows = {}             # stage name -> (glyph label, name label)
        self._state_vars = {}
        self._build_fonts()
        self._build_style()
        self._build_ui()
        self.root.protocol("WM_DELETE_WINDOW", self.on_close)
        self.root.after(60, self._poll_loop)
        self.root.after(250, self.startup)

    # ---------------------------------------------------------- styling

    def _build_fonts(self):
        stack = ("Segoe UI", "DejaVu Sans", "Helvetica")
        mono = ("Consolas", "DejaVu Sans Mono", "Courier New")
        self.f_title = pick_font(self.root, stack, 20, "bold")
        self.f_sub = pick_font(self.root, stack, 9)
        self.f_head = pick_font(self.root, stack, 10, "bold")
        self.f_body = pick_font(self.root, stack, 10)
        self.f_small = pick_font(self.root, stack, 9)
        self.f_mono = pick_font(self.root, mono, 10)
        self.f_mono_sm = pick_font(self.root, mono, 9)
        self.f_console = pick_font(self.root, mono, 10)

    def _build_style(self):
        self.root.configure(bg=BG)
        style = ttk.Style(self.root)
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        style.configure("Loom.TNotebook", background=BG, borderwidth=0)
        style.configure("Loom.TNotebook.Tab", background=PANEL,
                        foreground=MUTED, font=self.f_small, padding=(12, 5),
                        borderwidth=0)
        style.map("Loom.TNotebook.Tab",
                  background=[("selected", PANEL_ALT)],
                  foreground=[("selected", GOLD_LT)])
        style.configure("Loom.TCombobox", fieldbackground=INSET,
                        background=PANEL_ALT, foreground=TEXT,
                        arrowcolor=GOLD_LT, borderwidth=0)
        style.map("Loom.TCombobox", fieldbackground=[("readonly", INSET)])

    # ---------------------------------------------------------- widgets

    def _panel(self, parent, title):
        outer = tk.Frame(parent, bg=PANEL, highlightthickness=1,
                         highlightbackground=BORDER,
                         highlightcolor=BORDER)
        head = tk.Label(outer, text=title, font=self.f_head, fg=GOLD_LT,
                        bg=PANEL, anchor="w")
        head.pack(fill="x", padx=12, pady=(9, 4))
        body = tk.Frame(outer, bg=PANEL)
        body.pack(fill="both", expand=True, padx=12, pady=(0, 10))
        return outer, body

    def _button(self, parent, text, command, primary=False):
        b = tk.Button(parent, text=text, command=command,
                      font=self.f_small, relief="flat", cursor="hand2",
                      padx=12, pady=4, borderwidth=0,
                      bg=GOLD if primary else PANEL_ALT,
                      fg="#141433" if primary else TEXT,
                      activebackground=GOLD_LT if primary else BORDER,
                      activeforeground="#141433" if primary else TEXT)
        return b

    def _entry(self, parent, var, width=18):
        e = tk.Entry(parent, textvariable=var, width=width, font=self.f_mono_sm,
                     bg=INSET, fg=TEXT, insertbackground=GOLD_LT,
                     relief="flat", highlightthickness=1,
                     highlightbackground=BORDER, highlightcolor=GOLD)
        return e

    def _label(self, parent, text, font=None, fg=TEXT, bg=PANEL, anchor="w"):
        return tk.Label(parent, text=text, font=font or self.f_body,
                        fg=fg, bg=bg, anchor=anchor)

    def _text(self, parent, font=None, height=8):
        t = tk.Text(parent, font=font or self.f_mono_sm, bg=INSET, fg=TEXT,
                    insertbackground=GOLD_LT, relief="flat", wrap="word",
                    highlightthickness=1, highlightbackground=BORDER,
                    highlightcolor=GOLD, padx=8, pady=6)
        sb = tk.Scrollbar(parent, command=t.yview, bg=PANEL_ALT,
                            troughcolor=INSET, relief="flat")
        t.configure(yscrollcommand=sb.set)
        return t, sb

    def _build_ui(self):
        root = self.root
        root.title("FIELD LOOM\u2122")
        root.geometry("1320x900")
        root.minsize(1060, 700)

        # ---- header
        header = tk.Frame(root, bg=BG)
        header.pack(fill="x", padx=18, pady=(12, 6))
        self._emblem_img = None
        try:
            img = tk.PhotoImage(file=EMBLEM)
            factor = max(1, img.width() // 54)
            self._emblem_img = img.subsample(factor, factor)
            tk.Label(header, image=self._emblem_img, bg=BG).pack(side="left",
                                                                 padx=(0, 12))
        except tk.TclError:
            self.log.write("GUI", "emblem did not load; header is text-only")
        titles = tk.Frame(header, bg=BG)
        titles.pack(side="left", fill="y")
        tk.Label(titles, text="FIELD LOOM\u2122", font=self.f_title,
                 fg=GOLD_LT, bg=BG, anchor="w").pack(anchor="w")
        tk.Label(titles, text="field virtual machine \u2014 agent protocol "
                              "console", font=self.f_sub, fg=MUTED, bg=BG,
                 anchor="w").pack(anchor="w")
        self.status_lbl = tk.Label(header, text="agent: starting\u2026",
                                   font=self.f_small, fg=MUTED, bg=BG)
        self.status_lbl.pack(side="right", anchor="n", pady=4)

        main = tk.Frame(root, bg=BG)
        main.pack(fill="both", expand=True, padx=18, pady=(4, 14))
        main.columnconfigure(1, weight=1)
        main.rowconfigure(0, weight=1)

        left = tk.Frame(main, bg=BG)
        left.grid(row=0, column=0, sticky="ns", padx=(0, 12))
        right = tk.Frame(main, bg=BG)
        right.grid(row=0, column=1, sticky="nsew")
        right.rowconfigure(0, weight=3)
        right.rowconfigure(1, weight=2)
        right.columnconfigure(0, weight=1)

        self._build_diagnosis(left)
        self._build_boot(left)
        self._build_console(right)
        self._build_tabs(right)

    def _build_diagnosis(self, parent):
        outer, body = self._panel(parent, "BOOT DIAGNOSIS")
        outer.pack(fill="x", pady=(0, 12))
        self.diag_body = body
        # The checklist lives in a fixed-height scrolling region so
        # the Boot panel below it is always fully on screen.
        wrap = tk.Frame(body, bg=PANEL)
        wrap.pack(fill="x")
        self.diag_canvas = tk.Canvas(wrap, bg=PANEL, height=408,
                                     highlightthickness=0, borderwidth=0)
        self.diag_canvas.pack(side="left", fill="x", expand=True)
        dsb = tk.Scrollbar(wrap, command=self.diag_canvas.yview,
                           bg=PANEL_ALT, troughcolor=INSET, relief="flat")
        dsb.pack(side="right", fill="y")
        self.diag_canvas.configure(yscrollcommand=dsb.set)
        self.diag_rows_frame = tk.Frame(self.diag_canvas, bg=PANEL)
        self._diag_win = self.diag_canvas.create_window(
            (0, 0), window=self.diag_rows_frame, anchor="nw")
        self.diag_rows_frame.bind(
            "<Configure>", lambda e: self.diag_canvas.configure(
                scrollregion=self.diag_canvas.bbox("all")))
        self.diag_canvas.bind(
            "<Configure>", lambda e: self.diag_canvas.itemconfigure(
                self._diag_win, width=e.width))
        self.diag_note = self._label(body, "running\u2026", self.f_small,
                                     MUTED)
        self.diag_note.pack(anchor="w", pady=(6, 0))
        row = tk.Frame(body, bg=PANEL)
        row.pack(fill="x", pady=(8, 0))
        self._button(row, "Re-run diagnosis", self.run_diagnosis).pack(
            side="left")

    def _diag_set_note(self, text, fg=MUTED):
        self.diag_note.configure(text=text, fg=fg)

    def _diag_add_row(self, key, name, status, detail=""):
        colour = {"pass": PASS, "fail": FAIL, "skip": SKIP}.get(status, MUTED)
        glyph = {"pass": "\u2713", "fail": "\u2717", "skip": "\u2013"}.get(
            status, "\u2026")
        row = tk.Frame(self.diag_rows_frame, bg=PANEL)
        row.pack(fill="x", pady=0)
        g = tk.Label(row, text=glyph, font=self.f_small, fg=colour, bg=PANEL,
                     width=2, anchor="n")
        g.pack(side="left")
        txt = tk.Frame(row, bg=PANEL)
        txt.pack(side="left", fill="x", expand=True)
        tk.Label(txt, text=name, font=self.f_small, fg=TEXT, bg=PANEL,
                 anchor="w").pack(anchor="w")
        if detail:
            if len(detail) > 88:
                detail = detail[:88] + "\u2026"
            tk.Label(txt, text=detail, font=self.f_mono_sm, fg=FAINT,
                     bg=PANEL, anchor="w", wraplength=330,
                     justify="left").pack(anchor="w")
        self._diag_rows[key] = row
        return row

    def _diag_clear_rows(self):
        for row in self._diag_rows.values():
            row.destroy()
        self._diag_rows = {}
        for w in self.diag_rows_frame.winfo_children():
            w.destroy()

    def _build_boot(self, parent):
        outer, body = self._panel(parent, "BOOT")
        outer.pack(fill="x")
        self.core_var = tk.StringVar(value="riscv32")
        self.image_var = tk.StringVar(value=RISCV_IMAGE)
        self.steps_var = tk.StringVar(value="1000000")

        r1 = tk.Frame(body, bg=PANEL)
        r1.pack(fill="x", pady=2)
        self._label(r1, "core", self.f_small, MUTED).pack(side="left")
        cb = ttk.Combobox(r1, textvariable=self.core_var, state="readonly",
                          values=["riscv32", "x86_64", "x86_64sys"], width=12,
                          style="Loom.TCombobox", font=self.f_small)
        cb.pack(side="left", padx=(8, 0))
        cb.bind("<<ComboboxSelected>>", self._on_core_change)

        r2 = tk.Frame(body, bg=PANEL)
        r2.pack(fill="x", pady=2)
        self._label(r2, "image", self.f_small, MUTED).pack(side="left")
        self._entry(r2, self.image_var, width=34).pack(side="left",
                                                       padx=(8, 0))

        r3 = tk.Frame(body, bg=PANEL)
        r3.pack(fill="x", pady=(6, 2))
        self._button(r3, "Boot", self.do_boot, primary=True).pack(side="left")
        self._button(r3, "Halt", self.do_halt).pack(side="left", padx=(8, 0))

        r4 = tk.Frame(body, bg=PANEL)
        r4.pack(fill="x", pady=2)
        self._label(r4, "steps", self.f_small, MUTED).pack(side="left")
        self._entry(r4, self.steps_var, width=12).pack(side="left",
                                                       padx=(8, 6))
        self._button(r4, "Run", self.do_run).pack(side="left")
        chk = tk.Checkbutton(r4, text="run continuously", variable=self.auto_run,
                             font=self.f_small, bg=PANEL, fg=TEXT,
                             selectcolor=INSET, activebackground=PANEL,
                             activeforeground=TEXT, command=self._on_auto_toggle)
        chk.pack(side="left", padx=(10, 0))
        self.boot_note = self._label(body, "no machine booted", self.f_small,
                                     MUTED)
        self.boot_note.pack(anchor="w", pady=(6, 0))

    def _build_console(self, parent):
        outer, body = self._panel(parent, "GUEST CONSOLE")
        outer.grid(row=0, column=0, sticky="nsew", pady=(0, 12))
        self.console, sb = self._text(body, font=self.f_console)
        self.console.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.console.configure(state="disabled")

    def _build_tabs(self, parent):
        nb = ttk.Notebook(parent, style="Loom.TNotebook")
        nb.grid(row=1, column=0, sticky="nsew")
        self.nb = nb
        self._tab_state(nb)
        self._tab_memory(nb)
        self._tab_snapshot(nb)
        self._tab_gpus(nb)
        self._tab_raw(nb)
        self._tab_logs(nb)

    def _tab_frame(self, nb, title):
        f = tk.Frame(nb, bg=PANEL)
        nb.add(f, text=title)
        inner = tk.Frame(f, bg=PANEL)
        inner.pack(fill="both", expand=True, padx=12, pady=10)
        return inner

    # ---------------------------------------------------------- state tab

    STATE_FIELDS = [
        ("core", "core"), ("status", "status"), ("pc", "pc"),
        ("cycles", "cycles"), ("machine_step", "step"),
        ("coherence", "coherence"), ("emergence", "emergence (Eq 2)"),
        ("phase", "phase"), ("gate", "gate @ 0.5618"),
        ("powered_off", "powered off"), ("exit_code", "exit code"),
        ("pages", "pages in field"), ("store", "field store"),
    ]

    def _tab_state(self, nb):
        body = self._tab_frame(nb, "State")
        grid = tk.Frame(body, bg=PANEL)
        grid.pack(side="left", anchor="n")
        for i, (key, label) in enumerate(self.STATE_FIELDS):
            self._label(grid, label, self.f_small, MUTED).grid(
                row=i, column=0, sticky="w", pady=1, padx=(0, 14))
            var = tk.StringVar(value="\u2014")
            self._state_vars[key] = var
            tk.Label(grid, textvariable=var, font=self.f_mono_sm, fg=TEXT,
                     bg=PANEL, anchor="w").grid(row=i, column=1, sticky="w",
                                                pady=1)
        side = tk.Frame(body, bg=PANEL)
        side.pack(side="left", anchor="n", padx=(28, 0))
        self._button(side, "Refresh state", self.do_state).pack(anchor="w")
        self._button(side, "Stats", self.do_stats).pack(anchor="w",
                                                        pady=(8, 0))
        self._button(side, "Sync to field", self.do_sync).pack(anchor="w",
                                                               pady=(8, 0))
        self.stats_lbl = self._label(side, "", self.f_mono_sm, MUTED)
        self.stats_lbl.pack(anchor="w", pady=(10, 0))

    def set_state(self, key, value):
        var = self._state_vars.get(key)
        if var is not None:
            var.set(value)

    def update_state_from(self, resp):
        if not isinstance(resp, dict):
            return
        if "core" in resp:
            self.set_state("core", str(resp["core"]))
        if "status" in resp:
            self.running_status = resp["status"]
            self.set_state("status", str(resp["status"]))
        if "pc" in resp:
            self.set_state("pc", "0x%08x" % int(resp["pc"]))
        if "cycles" in resp:
            self.set_state("cycles", str(resp["cycles"]))
        if "machine_step" in resp:
            self.set_state("machine_step", str(resp["machine_step"]))
        if "coherence" in resp:
            coh = float(resp["coherence"])
            self.set_state("coherence", "%.6f" % coh)
            self.set_state("gate", "open" if coh >= GATE else "REFUSING")
        if "emergence" in resp:
            self.set_state("emergence", "%.6f" % float(resp["emergence"]))
        if "phase" in resp:
            self.set_state("phase", "%.6f" % float(resp["phase"]))
        if "powered_off" in resp:
            self.set_state("powered_off", fmt_num(resp["powered_off"]))
        if "exit_code" in resp:
            self.set_state("exit_code", str(resp["exit_code"]))
        if "pages" in resp:
            self.set_state("pages", str(resp["pages"]))
        snap = {k: resp[k] for k in
                ("core", "status", "pc", "cycles", "machine_step",
                 "coherence", "emergence", "phase", "powered_off")
                if k in resp}
        if snap:
            self.log.write("STATE", json.dumps(snap))

    # ---------------------------------------------------------- memory tab

    def _tab_memory(self, nb):
        body = self._tab_frame(nb, "Memory")
        self.mem_addr = tk.StringVar(value="8192")
        self.mem_len = tk.StringVar(value="32")
        self.mem_data = tk.StringVar(value="")
        self.field_addr = tk.StringVar(value="")

        r1 = tk.Frame(body, bg=PANEL)
        r1.pack(fill="x", pady=2)
        self._label(r1, "address", self.f_small, MUTED).pack(side="left")
        self._entry(r1, self.mem_addr, width=14).pack(side="left",
                                                      padx=(6, 10))
        self._label(r1, "length", self.f_small, MUTED).pack(side="left")
        self._entry(r1, self.mem_len, width=6).pack(side="left", padx=(6, 10))
        self._button(r1, "Read", self.do_read).pack(side="left")
        self._label(r1, "hex data", self.f_small, MUTED).pack(
            side="left", padx=(18, 0))
        self._entry(r1, self.mem_data, width=24).pack(side="left",
                                                      padx=(6, 10))
        self._button(r1, "Write", self.do_write).pack(side="left")

        r2 = tk.Frame(body, bg=PANEL)
        r2.pack(fill="x", pady=(6, 2))
        self._label(r2, "field address (256-bit hex)", self.f_small,
                    MUTED).pack(side="left")
        self._entry(r2, self.field_addr, width=48).pack(side="left",
                                                        padx=(6, 10))
        self._button(r2, "Read field", self.do_read_field).pack(side="left")

        out, sb = self._text(body, height=5)
        out.pack(side="left", fill="both", expand=True, pady=(8, 0))
        sb.pack(side="right", fill="y", pady=(8, 0))
        self.mem_out = out

    def mem_show(self, text):
        self.mem_out.configure(state="normal")
        self.mem_out.delete("1.0", "end")
        self.mem_out.insert("end", text)
        self.mem_out.configure(state="disabled")
        self.log.write("MEMORY", text.replace("\n", " | ")[:500])

    # ---------------------------------------------------------- snapshot tab

    def _tab_snapshot(self, nb):
        body = self._tab_frame(nb, "Snapshots")
        self.snap_name = tk.StringVar(value="snap-1")
        r = tk.Frame(body, bg=PANEL)
        r.pack(fill="x")
        self._label(r, "name", self.f_small, MUTED).pack(side="left")
        self._entry(r, self.snap_name, width=20).pack(side="left",
                                                      padx=(6, 10))
        self._button(r, "Snapshot", self.do_snapshot, primary=True).pack(
            side="left")
        self._button(r, "Restore", self.do_restore).pack(side="left",
                                                         padx=(8, 0))
        self.snap_note = self._label(
            body, "a snapshot is the region directory plus core state, "
                  "landed in the field; restore swaps the directory \u2014 "
                  "it never re-executes.", self.f_small, MUTED)
        self.snap_note.pack(anchor="w", pady=(10, 0))
        self.snap_result = self._label(body, "", self.f_mono_sm, TEXT)
        self.snap_result.pack(anchor="w", pady=(4, 0))

    # ---------------------------------------------------------- GPU tab

    def _tab_gpus(self, nb):
        body = self._tab_frame(nb, "Field GPUs")
        top = tk.Frame(body, bg=PANEL)
        top.pack(fill="x")
        self._button(top, "Refresh GPUs", self.do_gpus, primary=True).pack(
            side="left")
        self.gpu_note = self._label(top, "four field Omega GPU units "
                                         "(constitution units 0\u20133)",
                                    self.f_small, MUTED)
        self.gpu_note.pack(side="left", padx=(12, 0))
        self.gpu_body = tk.Frame(body, bg=PANEL)
        self.gpu_body.pack(fill="both", expand=True, pady=(10, 0))

    def render_gpus(self, resp):
        for w in self.gpu_body.winfo_children():
            w.destroy()
        g = resp.get("gpus") or {}
        units = g.get("units") or []
        hdr = ("unit", "jobs", "coherence", "phase")
        for j, h in enumerate(hdr):
            self._label(self.gpu_body, h, self.f_small, GOLD_LT).grid(
                row=0, column=j, sticky="w", padx=(0, 26))
        for i, u in enumerate(units):
            vals = (str(u.get("index")), str(u.get("jobs")),
                    fmt_num(u.get("coherence")), fmt_num(u.get("phase")))
            for j, v in enumerate(vals):
                tk.Label(self.gpu_body, text=v, font=self.f_mono_sm,
                         fg=TEXT, bg=PANEL, anchor="w").grid(
                             row=i + 1, column=j, sticky="w", padx=(0, 26),
                             pady=1)
        r = len(units) + 2
        for cls in g.get("classes") or []:
            line = "%s \u2192 unit %s   %s\u2026" % (
                cls.get("class"), cls.get("unit"),
                str(cls.get("address", ""))[:16])
            self._label(self.gpu_body, line, self.f_mono_sm, MUTED).grid(
                row=r, column=0, columnspan=4, sticky="w", pady=1)
            r += 1
        rates = g.get("rates_at") or {}
        if rates:
            line = ("digest jobs %s \u00b7 field_ops %s \u00b7 "
                    "holographic_ops %s \u00b7 vacuum_ops %s" % (
                        g.get("digest_jobs"), fmt_num(rates.get("field_ops")),
                        fmt_num(rates.get("holographic_ops")),
                        fmt_num(rates.get("vacuum_ops"))))
            self._label(self.gpu_body, line, self.f_mono_sm, GOLD_LT).grid(
                row=r + 1, column=0, columnspan=4, sticky="w", pady=(8, 0))
        self.log.write("GPUS", json.dumps(g)[:800])

    # ---------------------------------------------------------- raw tab

    def _tab_raw(self, nb):
        body = self._tab_frame(nb, "Raw command")
        presets = tk.Frame(body, bg=PANEL)
        presets.pack(fill="x")
        for label, obj in [
                ("state", {"cmd": "state"}), ("stats", {"cmd": "stats"}),
                ("sync", {"cmd": "sync"}), ("gpus", {"cmd": "gpus"}),
                ("diagnose", {"cmd": "diagnose", "image": RISCV_IMAGE}),
                ("batch demo", {"cmd": "batch", "commands": [
                    {"cmd": "write", "addr": 8192, "data_hex": "deadbeefcafe"},
                    {"cmd": "read", "addr": 8192, "len": 6}]})]:
            self._button(presets, label,
                         lambda o=obj: self.raw_preset(o)).pack(
                             side="left", padx=(0, 6))
        r = tk.Frame(body, bg=PANEL)
        r.pack(fill="x", pady=(8, 4))
        self.raw_var = tk.StringVar(value='{"cmd": "state"}')
        self._entry(r, self.raw_var, width=72).pack(side="left",
                                                    fill="x", expand=True)
        self._button(r, "Send", self.do_raw, primary=True).pack(
            side="left", padx=(8, 0))
        out, sb = self._text(body, height=6)
        out.pack(side="left", fill="both", expand=True)
        sb.pack(side="right", fill="y")
        self.raw_out = out

    def raw_show(self, text):
        self.raw_out.configure(state="normal")
        self.raw_out.delete("1.0", "end")
        self.raw_out.insert("end", text)
        self.raw_out.configure(state="disabled")

    def raw_preset(self, obj):
        self.raw_var.set(json.dumps(obj))
        self.do_raw()

    # ---------------------------------------------------------- logs tab

    def _tab_logs(self, nb):
        body = self._tab_frame(nb, "Logs")
        left = tk.Frame(body, bg=PANEL)
        left.pack(side="left", fill="y")
        self._button(left, "Refresh list", self.refresh_log_list).pack(
            anchor="w")
        self.log_list = tk.Listbox(left, font=self.f_mono_sm, bg=INSET,
                                   fg=TEXT, width=38, height=9,
                                   relief="flat", highlightthickness=1,
                                   highlightbackground=BORDER,
                                   selectbackground=PANEL_ALT,
                                   selectforeground=GOLD_LT,
                                   activestyle="none")
        self.log_list.pack(pady=(8, 0), fill="y", expand=True)
        self.log_list.bind("<<ListboxSelect>>", self._on_log_select)
        self.cur_log_lbl = self._label(
            left, "this session:\n%s" % os.path.basename(self.log.path),
            self.f_mono_sm, MUTED)
        self.cur_log_lbl.pack(anchor="w", pady=(8, 0))
        out, sb = self._text(body, height=9)
        out.pack(side="left", fill="both", expand=True, padx=(12, 0))
        sb.pack(side="right", fill="y")
        self.log_view = out
        self.log_view.configure(state="disabled")
        self.refresh_log_list()

    def refresh_log_list(self):
        self.log_list.delete(0, "end")
        try:
            names = sorted((n for n in os.listdir(LOG_DIR)
                            if n.endswith(".log")), reverse=True)
        except OSError:
            names = []
        for n in names:
            self.log_list.insert("end", n)

    def _on_log_select(self, _evt=None):
        sel = self.log_list.curselection()
        if not sel:
            return
        name = self.log_list.get(sel[0])
        path = os.path.join(LOG_DIR, name)
        try:
            with open(path, encoding="utf-8", errors="replace") as fh:
                text = fh.read()
        except OSError as exc:
            text = "could not read log: %s" % exc
        self.log_view.configure(state="normal")
        self.log_view.delete("1.0", "end")
        self.log_view.insert("end", text)
        self.log_view.see("1.0")
        self.log_view.configure(state="disabled")

    # ---------------------------------------------------------- console

    def console_append(self, text, tag="guest"):
        if not text:
            return
        self.console.configure(state="normal")
        self.console.insert("end", text)
        self.console.see("end")
        self.console.configure(state="disabled")
        self.log.write("CONSOLE", text.rstrip("\n"))

    def console_note(self, text):
        self.console_append(text if text.endswith("\n") else text + "\n")

    # ---------------------------------------------------------- lifecycle

    def startup(self):
        err = self.link.start()
        if err:
            self.status_lbl.configure(text="agent: NOT RUNNING", fg=FAIL)
            self._diag_clear_rows()
            self._diag_add_row("agent", "agent daemon", "fail", err)
            self._diag_set_note("the GUI cannot control a machine until "
                                "the agent binary exists.", FAIL)
            self.console_note("[gui] %s" % err)
            return
        self.status_lbl.configure(text="agent: running", fg=PASS)
        self.run_diagnosis()

    def _on_agent_dead(self):
        self.status_lbl.configure(text="agent: EXITED", fg=FAIL)
        self.booted = False
        self.auto_run.set(False)
        self.boot_note.configure(text="the agent daemon exited")
        self.console_note("[gui] the agent daemon exited; restart the "
                          "GUI to reconnect.")

    def _poll_loop(self):
        try:
            self.link.poll()
        except Exception as exc:  # keep the UI alive; surface, don't hide
            self.log.write("ERROR", "poll: %r" % (exc,))
        try:
            self.root.after(60, self._poll_loop)
        except tk.TclError:
            pass  # window is going away

    def on_close(self):
        try:
            if self.link.alive:
                self.link.send({"cmd": "halt"})
                self.root.after(120, self._finish_close)
                return
        except Exception:
            pass
        self._finish_close()

    def _finish_close(self):
        self.link.stop()
        self.log.close()
        self.root.destroy()

    # ---------------------------------------------------------- diagnosis

    def run_diagnosis(self):
        if not self.link.alive:
            self._diag_set_note("agent is not running.", FAIL)
            return
        self._diag_clear_rows()
        self._diag_set_note("running\u2026")
        self.link.send({"cmd": "diagnose", "image": RISCV_IMAGE},
                       self._on_diagnose_main)

    def _on_diagnose_main(self, resp):
        if resp.get("diagnose"):
            for st in resp.get("stages", []):
                self._diag_add_row("stage:" + st["name"], st["name"],
                                   st.get("status", "?"),
                                   st.get("detail", ""))
            if resp.get("ok"):
                self._diag_set_note("all stages pass \u00b7 probing the "
                                    "x86_64sys core\u2026")
            else:
                self._diag_set_note("failing stage: %s"
                                    % resp.get("failing_stage"), FAIL)
            self.log.write("DIAG", "main diagnosis ok=%s failing=%s"
                           % (resp.get("ok"), resp.get("failing_stage")))
        else:
            err = resp_error(resp) or "diagnose returned no report"
            self._diag_add_row("stage:diagnose", "diagnose", "fail", err)
            self._diag_set_note(err, FAIL)
        # Second pass: the same diagnose call with the LMTEST disk
        # image probes the x86_64sys (Bochs) core on its own stages.
        self.link.send({"cmd": "diagnose", "image": SYS_IMAGE},
                       self._on_diagnose_sys)

    def _on_diagnose_sys(self, resp):
        cores = resp.get("cores") or {}
        sysc = cores.get("x86_64sys") or {}
        if sysc.get("probed"):
            ok = bool(sysc.get("ok"))
            for name in sysc.get("stages", []):
                self._diag_add_row("sys:" + name, "x86_64sys \u00b7 " + name,
                                   "pass" if ok else "fail")
            detail = ("digest match" if sysc.get("digest_match")
                      else "digest MISMATCH")
            self._diag_add_row("sys:digest", "x86_64sys \u00b7 transcript",
                               "pass" if sysc.get("digest_match") else "fail",
                               "%s \u00b7 %s transcript bytes \u00b7 %s pages "
                               "in field" % (detail,
                                             sysc.get("transcript_bytes"),
                                             sysc.get("pages")))
            self._diag_set_note("diagnosis complete \u00b7 x86_64sys probe "
                                + ("passed" if ok else "FAILED"),
                                PASS if ok else FAIL)
        else:
            self._diag_add_row("sys:probe", "x86_64sys probe", "skip",
                               str(sysc.get("detail", "not probed"))[:96])
            self._diag_set_note("diagnosis complete")
        self.log.write("DIAG", "x86_64sys probe: %s"
                       % json.dumps(sysc)[:400])

    # ---------------------------------------------------------- commands

    def _on_core_change(self, _evt=None):
        self.image_var.set(DEFAULT_IMAGES.get(self.core_var.get(),
                                              self.image_var.get()))

    def _parse_int(self, text, what):
        try:
            return int(str(text).strip(), 0)
        except ValueError:
            self.console_note("[gui] %s is not a number: %r" % (what, text))
            return None

    def do_boot(self):
        for var in self._state_vars.values():
            var.set("\u2014")
        core = self.core_var.get()
        image = self.image_var.get().strip()
        obj = {"cmd": "boot", "image": image}
        if core != "riscv32":
            obj["core"] = core
        self.console_note("[gui] boot core=%s image=%s" % (core, image))

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.boot_note.configure(text="boot failed: %s" % err)
                diag = resp.get("diagnosis")
                if diag:
                    self.console_note("[gui] boot diagnosis: failing "
                                      "stage %s" % diag.get("failing_stage"))
                self.log.write("BOOT", "failed: %s" % err)
                return
            self.booted = True
            self.set_state("core", core)
            self.set_state("status", "booted")
            self.boot_note.configure(
                text="booted \u00b7 %s" % image)
            self.update_state_from(resp)
            self.console_append(uart_text(resp))
            self.do_gpus()
        self.link.send(obj, cb)

    def do_run(self):
        steps = self._parse_int(self.steps_var.get(), "steps")
        if steps is None:
            return
        self.link.send({"cmd": "run", "steps": steps}, self._on_run)

    def _on_run(self, resp):
        err = resp_error(resp)
        if err:
            self.console_note("[gui] run: %s" % err)
            self.auto_run.set(False)
            return
        self.update_state_from(resp)
        self.console_append(uart_text(resp))
        if self.auto_run.get() and resp.get("status") == "running":
            self.root.after(30, self.do_run)

    def _on_auto_toggle(self):
        if self.auto_run.get() and self.booted:
            self.do_run()

    def do_halt(self):
        self.auto_run.set(False)

        def cb(resp):
            err = resp_error(resp)
            self.booted = False
            self.boot_note.configure(
                text="halted" if not err else "halt: %s" % err)
            self.set_state("status", "halted")
            self.console_note("[gui] halted")
        self.link.send({"cmd": "halt"}, cb)

    def do_state(self):
        def cb(resp):
            err = resp_error(resp)
            if err:
                self.console_note("[gui] state: %s" % err)
                return
            if "core" not in resp:
                self.set_state("core", self.core_var.get())
            self.update_state_from(resp)
        self.link.send({"cmd": "state"}, cb)

    def do_stats(self):
        def cb(resp):
            err = resp_error(resp)
            if err:
                self.stats_lbl.configure(text=err)
                return
            self.update_state_from(resp)
            parts = []
            for k in ("instructions", "resolves", "cache_hits",
                      "store_entries", "regions_landed", "store_bytes"):
                if k in resp:
                    parts.append("%s %s" % (k, resp[k]))
            if "regions" in resp:
                self.set_state("store", "%s entries \u00b7 %s bytes" % (
                    resp.get("store_entries"), resp.get("store_bytes")))
            self.stats_lbl.configure(text="\n".join(parts))
        self.link.send({"cmd": "stats"}, cb)

    def do_sync(self):
        def cb(resp):
            err = resp_error(resp)
            self.console_note("[gui] sync: %s"
                              % (err or "memory landed in the field store"))
            if not err:
                self.update_state_from(resp)
        self.link.send({"cmd": "sync"}, cb)

    def do_read(self):
        addr = self._parse_int(self.mem_addr.get(), "address")
        ln = self._parse_int(self.mem_len.get(), "length")
        if addr is None or ln is None:
            return

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.mem_show("read failed: %s" % err)
                return
            hx = resp.get("data_hex", "")
            raw = bytes.fromhex(hx) if hx else b""
            asc = "".join(chr(b) if 32 <= b < 127 else "." for b in raw)
            lines = []
            for off in range(0, len(raw), 16):
                chunk = raw[off:off + 16]
                hexpart = chunk.hex(" ")
                if len(chunk) == 16:
                    hexpart = "%-47s" % hexpart
                lines.append("0x%08x  %s  %s" % (
                    addr + off, hexpart,
                    "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)))
            self.mem_show("read @%d (%d bytes)\n%s\nascii: %s"
                          % (addr, len(raw), "\n".join(lines), asc))
        self.link.send({"cmd": "read", "addr": addr, "len": ln}, cb)

    def do_write(self):
        addr = self._parse_int(self.mem_addr.get(), "address")
        if addr is None:
            return
        data = self.mem_data.get().strip().replace(" ", "")
        if not data:
            self.mem_show("write: no hex data given")
            return

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.mem_show("write failed: %s" % err)
            else:
                self.mem_show("wrote %s bytes @%d"
                              % (resp.get("written"), addr))
        self.link.send({"cmd": "write", "addr": addr, "data_hex": data}, cb)

    def do_read_field(self):
        addr = self.field_addr.get().strip()
        if not addr:
            self.mem_show("read_field: no field address given")
            return

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.mem_show("read_field failed: %s" % err)
                return
            hx = resp.get("data_hex", "")
            self.mem_show("field %s\u2026\n%d bytes: %s%s" % (
                addr[:16], len(hx) // 2, hx[:128],
                "\u2026" if len(hx) > 128 else ""))
        self.link.send({"cmd": "read_field", "address": addr}, cb)

    def do_snapshot(self):
        name = self.snap_name.get().strip() or "snap-1"

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.snap_result.configure(text="snapshot failed: %s" % err)
                return
            self.snap_result.configure(
                text="snapshot %r \u00b7 %s regions \u00b7 field address "
                     "%s\u2026" % (resp.get("snapshot"), resp.get("regions"),
                                   str(resp.get("address", ""))[:20]))
            self.update_state_from(resp)
        self.link.send({"cmd": "snapshot", "name": name}, cb)

    def do_restore(self):
        name = self.snap_name.get().strip() or "snap-1"

        def cb(resp):
            err = resp_error(resp)
            if err:
                self.snap_result.configure(text="restore failed: %s" % err)
                return
            self.snap_result.configure(text="restored %r" % name)
            self.update_state_from(resp)
            self.console_append(uart_text(resp))
        self.link.send({"cmd": "restore", "name": name}, cb)

    def do_gpus(self):
        def cb(resp):
            err = resp_error(resp)
            if err:
                self.gpu_note.configure(text="gpus: %s" % err)
                return
            self.render_gpus(resp)
        self.link.send({"cmd": "gpus"}, cb)

    def do_raw(self):
        text = self.raw_var.get().strip()
        try:
            obj = json.loads(text)
        except ValueError as exc:
            self.raw_show("not valid JSON: %s" % exc)
            self.log.write("RAW", "invalid JSON from operator: %s" % text)
            return

        def cb(resp):
            self.raw_show(json.dumps(resp, indent=2))
            self.update_state_from(resp)
            self.console_append(uart_text(resp))
        self.link.send(obj, cb)


def main():
    root = tk.Tk()
    FieldLoomApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
