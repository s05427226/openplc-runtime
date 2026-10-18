#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
plc_debugger.py - PLC program debugger client for the plc-rte runtime.

Talks the runtime's debug protocol (TCP port 6666, default 127.0.0.1) and adds
the PLC program debugger extension:

  0x80 DBG_STATE   query {state u32, hit_id u32}
  0x81 DBG_RESUME
  0x82 DBG_STEP
  0x83 DBG_SUSPEND
  0x84 BP_SET      {type u8, id u32, name_len u8[, name]}
  0x85 BP_CLR      same payload
  0x86 VAR_READ    {idx u32} -> {len u32, {size u8, data}}
  0x87 VAR_WRITE   {idx u32, size u8, data}

Usage:
    python plc_debugger.py [host] [--port 6666]

Build artifacts needed for source level display:
    --stmts  app_stmts_loc.c   (iec2c -d output, ST statement map)
    --vars   LOCATED_VARIABLES.h (located variables, monitor index order)
    --cfuncs cfuncs.map        (nm output, C function breakpoint candidates)
"""

import argparse
import re
import socket
import struct
import sys
import threading
import time
import tkinter as tk
from tkinter import messagebox, ttk

# --- protocol constants (see include/plc/plc_dbg.h) -------------------------

DBG_PORT = 6666

DBG_CMD_START = 0x61
DBG_CMD_STOP = 0x62
DBG_CMD_SET_V = 0x64
DBG_CMD_GET_V = 0x65
DBG_CMD_DBG_STATE = 0x80
DBG_CMD_DBG_RESUME = 0x81
DBG_CMD_DBG_STEP = 0x82
DBG_CMD_DBG_SUSPEND = 0x83
DBG_CMD_BP_SET = 0x84
DBG_CMD_BP_CLR = 0x85
DBG_CMD_VAR_READ = 0x86
DBG_CMD_VAR_WRITE = 0x87

DBG_BP_TYPE_ST = 0
DBG_BP_TYPE_CFUNC = 1

PLC_STATE_STOPED = 0x55
PLC_STATE_STARTED = 0xAA

DBG_ST_NO_DEBUG = 0
DBG_ST_RUNNING = 1
DBG_ST_SUSPENDED = 2

DBG_CFUNC_FLAG = 0x80000000

STATE_NAMES = {
    PLC_STATE_STOPED: "STOPPED",
    PLC_STATE_STARTED: "STARTED",
}
APP_STATE_NAMES = {
    DBG_ST_NO_DEBUG: "no debug info",
    DBG_ST_RUNNING: "RUNNING",
    DBG_ST_SUSPENDED: "SUSPENDED (hit)",
}

BP_ALL = 0xFFFFFFFF


class ProtoError(Exception):
    pass


class PlcDebugClient:
    """Synchronous protocol client; all calls from the UI thread."""

    def __init__(self, host, port):
        self.host = host
        self.port = port
        self.sock = None

    def connect(self):
        self.sock = socket.create_connection((self.host, self.port), timeout=3)
        self.sock.settimeout(3)

    def close(self):
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    # -- low level -----------------------------------------------------------

    def _recv_exact(self, n):
        buf = b""
        while len(buf) < n:
            chunk = self.sock.recv(n - len(buf))
            if not chunk:
                raise ProtoError("connection closed by runtime")
            buf += chunk
        return buf

    def _cmd(self, cmd):
        """Send command byte, read the 2-byte [cmd, plc_state] ack."""
        self.sock.sendall(bytes([cmd]))
        ack = self._recv_exact(2)
        if ack[0] != cmd:
            raise ProtoError("bad ack: expected 0x%02x, got 0x%02x" % (cmd, ack[0]))
        return ack[1]

    def _send_u32(self, v):
        self.sock.sendall(struct.pack("<I", v & 0xFFFFFFFF))

    def _recv_u32(self):
        return struct.unpack("<I", self._recv_exact(4))[0]

    # -- classic commands ----------------------------------------------------

    def plc_start(self):
        return self._cmd(DBG_CMD_START)

    def plc_stop(self):
        return self._cmd(DBG_CMD_STOP)

    # -- program debugger extension ------------------------------------------

    def dbg_state(self):
        """-> (plc_state, app_state, hit_id)"""
        plc_state = self._cmd(DBG_CMD_DBG_STATE)
        n = self._recv_u32()
        payload = self._recv_exact(n)
        app_state, hit_id = struct.unpack("<II", payload[:8])
        return plc_state, app_state, hit_id

    def dbg_resume(self):
        return self._cmd(DBG_CMD_DBG_RESUME)

    def dbg_step(self):
        return self._cmd(DBG_CMD_DBG_STEP)

    def dbg_suspend(self):
        return self._cmd(DBG_CMD_DBG_SUSPEND)

    def bp_set(self, bp_type, bp_id, name=None):
        self._cmd(DBG_CMD_BP_SET)
        name_b = b""
        if bp_type == DBG_BP_TYPE_CFUNC:
            name_b = name.encode()[:48]
        hdr = struct.pack("<BIB", bp_type, bp_id & 0xFFFFFFFF, len(name_b))
        self.sock.sendall(hdr + name_b)

    def bp_clr(self, bp_type, bp_id, name=None):
        self._cmd(DBG_CMD_BP_CLR)
        name_b = b""
        if bp_type == DBG_BP_TYPE_CFUNC:
            name_b = name.encode()[:48]
        hdr = struct.pack("<BIB", bp_type, bp_id & 0xFFFFFFFF, len(name_b))
        self.sock.sendall(hdr + name_b)

    def var_read(self, idx):
        """-> bytes of the located variable (first byte of payload = size)"""
        self._cmd(DBG_CMD_VAR_READ)
        self._send_u32(idx)
        n = self._recv_u32()
        payload = self._recv_exact(n)
        size = payload[0]
        return payload[1 : 1 + size]

    def var_write(self, idx, data):
        self._cmd(DBG_CMD_VAR_WRITE)
        self.sock.sendall(struct.pack("<IB", idx, len(data)))
        self.sock.sendall(bytes(data))


# --- build artifact parsers --------------------------------------------------


def parse_stmt_map(path):
    """Parse app_stmts_loc.c -> [(id, pou, file, line), ...]"""
    stmts = []
    text = open(path, "r", encoding="utf-8", errors="replace").read()
    for m in re.finditer(r'\{\s*(\d+)\s*,\s*"((?:[^"\\]|\\.)*)"\s*,\s*'
                         r'"((?:[^"\\]|\\.)*)"\s*,\s*(\d+)\s*\}', text):
        stmts.append(
            (int(m.group(1)),
             m.group(2).replace('\\"', '"'),
             m.group(3).replace('\\"', '"'),
             int(m.group(4)))
        )
    stmts.sort()
    return stmts


def parse_variables_csv(path):
    """Parse iec2c VARIABLES.csv -> [(idx, name, var_type), ...] for scalars.

    Rows look like (semicolon separated):
        1;VAR;CONFIG.RES.MAIN.ENABLE;CONFIG.RES.MAIN.ENABLE;BOOL;BOOL;
    Comment lines start with '//'. Scalar types only; FB/program rows carry
    non-scalar types and are dropped.
    """
    sizes = {"BOOL": 1, "SINT": 1, "BYTE": 1, "USINT": 1,
             "INT": 2, "WORD": 2, "UINT": 2,
             "DINT": 4, "DWORD": 4, "UDINT": 4, "REAL": 4,
             "LINT": 8, "LWORD": 8, "ULINT": 8, "LREAL": 8,
             "TIME": 8, "DATE": 8, "DT": 8, "TOD": 8}
    out = []
    for line in open(path, "r", encoding="utf-8", errors="replace"):
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        cols = line.split(";")
        if len(cols) < 5 or not cols[0].isdigit():
            continue
        idx, _cls, name, _p, vtype = cols[0], cols[1], cols[2], cols[3], cols[4]
        if vtype in sizes:
            short = name.split(".")[-1]
            out.append((int(idx), short, vtype))
    return out


def parse_cfuncs_map(path):
    """Parse nm output (cfuncs.map) -> [funcname, ...]"""
    names = []
    for line in open(path, "r", encoding="utf-8", errors="replace"):
        m = re.match(r"^[0-9a-fA-F]+\s+[Tt]\s+(\w+)", line)
        if m and not m.group(1).startswith(("_", "plc_dbg_hook")):
            names.append(m.group(1))
    return sorted(set(names))


def fmt_value(raw):
    if not raw:
        return "-"
    if len(raw) == 1:
        return "0x%02X (%d)" % (raw[0], raw[0])
    if len(raw) == 2:
        v = struct.unpack("<H", raw)[0]
        return "%d (0x%04X)" % (v, v)
    if len(raw) == 4:
        v = struct.unpack("<i", raw)[0]
        u = struct.unpack("<I", raw)[0]
        f = struct.unpack("<f", raw)[0]
        return "%d / %u / %.4g" % (v, u, f)
    if len(raw) == 8:
        v = struct.unpack("<q", raw)[0]
        f = struct.unpack("<d", raw)[0]
        return "%d / %.6g" % (v, f)
    return " ".join("%02X" % b for b in raw[:8])


# --- GUI ---------------------------------------------------------------------


class DebuggerApp:
    POLL_MS = 500

    def __init__(self, root, args):
        self.root = root
        root.title("plc-rte PLC Program Debugger")

        self.client = PlcDebugClient(args.host, args.port)
        self.connected = False

        self.stmts = []          # [(id, pou, file, line)]
        self.stmt_by_id = {}
        self.cfuncs = []         # [name]
        self.vars = []           # [(idx, name, type)]
        self.bp_st = set()       # statement ids with breakpoints
        self.bp_c = set()        # cfunc names with breakpoints
        self.last_hit = None

        self._build_ui()

        # Load build artifacts
        if args.stmts:
            try:
                self.load_stmt_map(args.stmts)
            except OSError as e:
                self.log("stmt map load failed: %s" % e)
        if args.vars:
            try:
                self.vars = parse_variables_csv(args.vars)
                self._fill_var_list()
                self.log("loaded %d variables" % len(self.vars))
            except OSError as e:
                self.log("variables load failed: %s" % e)
        if args.cfuncs:
            try:
                self.cfuncs = parse_cfuncs_map(args.cfuncs)
                self._fill_cfunc_list()
                self.log("loaded %d C functions" % len(self.cfuncs))
            except OSError as e:
                self.log("cfuncs map load failed: %s" % e)

        self.root.after(self.POLL_MS, self._poll)

    # ------------------------------------------------------------------ UI

    def _build_ui(self):
        pad = dict(padx=4, pady=2)

        top = ttk.Frame(self.root)
        top.pack(fill=tk.X, **pad)

        ttk.Label(top, text="Host:").pack(side=tk.LEFT)
        self.e_host = ttk.Entry(top, width=18)
        self.e_host.insert(0, getattr(self.client, "host", "127.0.0.1"))
        self.e_host.pack(side=tk.LEFT, **pad)
        self.e_port = ttk.Entry(top, width=6)
        self.e_port.insert(0, str(self.client.port))
        self.e_port.pack(side=tk.LEFT)
        self.btn_conn = ttk.Button(top, text="Connect", command=self.toggle_conn)
        self.btn_conn.pack(side=tk.LEFT, **pad)

        self.lbl_state = ttk.Label(top, text="disconnected", width=34,
                                   relief=tk.SUNKEN)
        self.lbl_state.pack(side=tk.LEFT, **pad)

        ctl = ttk.LabelFrame(self.root, text="PLC / program control")
        ctl.pack(fill=tk.X, **pad)
        for text, cmd in (
            ("Download Start", lambda: self.plc_cmd("start")),
            ("PLC Stop", lambda: self.plc_cmd("stop")),
            ("Suspend", self.suspend),
            ("Resume", self.resume),
            ("Step", self.step),
        ):
            ttk.Button(ctl, text=text, command=cmd).pack(side=tk.LEFT, **pad)

        # -- statements / breakpoints
        mid = ttk.Frame(self.root)
        mid.pack(fill=tk.BOTH, expand=True, **pad)

        lf_st = ttk.LabelFrame(mid, text="ST statements (app_stmts)")
        lf_st.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, **pad)
        self.lb_stmts = tk.Listbox(lf_st, width=64, height=12,
                                   exportselection=False)
        sb = ttk.Scrollbar(lf_st, command=self.lb_stmts.yview)
        self.lb_stmts.config(yscrollcommand=sb.set)
        self.lb_stmts.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sb.pack(side=tk.LEFT, fill=tk.Y)
        self.lb_stmts.bind("<Double-1>", lambda e: self.toggle_bp_st())

        bf_st = ttk.Frame(lf_st)
        bf_st.pack(side=tk.LEFT, fill=tk.Y, **pad)
        ttk.Button(bf_st, text="BP toggle", command=self.toggle_bp_st).pack(fill=tk.X)
        ttk.Button(bf_st, text="Clear ST bps",
                   command=self.clear_bp_st).pack(fill=tk.X, pady=2)
        ttk.Label(bf_st, text="ST bps:").pack()
        self.lbl_bp_st = ttk.Label(bf_st, text="0")
        self.lbl_bp_st.pack()

        lf_cf = ttk.LabelFrame(mid, text="C functions (cfuncs.map)")
        lf_cf.pack(side=tk.LEFT, fill=tk.BOTH, expand=True, **pad)
        self.lb_cfuncs = tk.Listbox(lf_cf, width=32, height=12,
                                    exportselection=False)
        sb2 = ttk.Scrollbar(lf_cf, command=self.lb_cfuncs.yview)
        self.lb_cfuncs.config(yscrollcommand=sb2.set)
        self.lb_cfuncs.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sb2.pack(side=tk.LEFT, fill=tk.Y)
        self.lb_cfuncs.bind("<Double-1>", lambda e: self.toggle_bp_cfunc())

        bf_cf = ttk.Frame(lf_cf)
        bf_cf.pack(side=tk.LEFT, fill=tk.Y, **pad)
        ttk.Button(bf_cf, text="BP toggle", command=self.toggle_bp_cfunc).pack(fill=tk.X)
        ttk.Button(bf_cf, text="Clear C bps",
                   command=self.clear_bp_c).pack(fill=tk.X, pady=2)
        ttk.Label(bf_cf, text="C bps:").pack()
        self.lbl_bp_c = ttk.Label(bf_cf, text="0")
        self.lbl_bp_c.pack()

        # -- variables
        lf_var = ttk.LabelFrame(self.root, text="Variables (located)")
        lf_var.pack(fill=tk.BOTH, **pad)
        cols = ("idx", "name", "value")
        self.tv_vars = ttk.Treeview(lf_var, columns=cols, height=6, show="headings")
        for c, w in (("idx", 40), ("name", 160), ("value", 220)):
            self.tv_vars.heading(c, text=c)
            self.tv_vars.column(c, width=w, anchor=tk.W)
        self.tv_vars.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        vf = ttk.Frame(lf_var)
        vf.pack(side=tk.LEFT, fill=tk.Y, **pad)
        ttk.Button(vf, text="Read all", command=self.read_vars).pack(fill=tk.X)
        ttk.Label(vf, text="Write hex:").pack()
        self.e_varval = ttk.Entry(vf, width=12)
        self.e_varval.pack()
        ttk.Button(vf, text="Write sel", command=self.write_var).pack(fill=tk.X)

        # -- log
        self.txt_log = tk.Text(self.root, height=7, state=tk.DISABLED)
        self.txt_log.pack(fill=tk.BOTH, expand=True, **pad)

    def log(self, msg):
        self.txt_log.config(state=tk.NORMAL)
        self.txt_log.insert(tk.END, "[%s] %s\n" % (time.strftime("%H:%M:%S"), msg))
        self.txt_log.see(tk.END)
        self.txt_log.config(state=tk.DISABLED)

    def _need_conn(self):
        if not self.connected:
            messagebox.showinfo("plc debugger", "Not connected")
            return True
        return False

    # ------------------------------------------------------------ connection

    def toggle_conn(self):
        if self.connected:
            self.client.close()
            self.connected = False
            self.btn_conn.config(text="Connect")
            self.lbl_state.config(text="disconnected")
            return
        try:
            self.client.host = self.e_host.get().strip()
            self.client.port = int(self.e_port.get().strip())
            self.client.connect()
            self.connected = True
            self.btn_conn.config(text="Disconnect")
            self.log("connected to %s:%d" % (self.client.host, self.client.port))
            self._poll_now()
        except (OSError, ProtoError) as e:
            messagebox.showerror("plc debugger", "connect failed: %s" % e)

    # ------------------------------------------------------------- commands

    def plc_cmd(self, what):
        if self._need_conn():
            return
        try:
            st = self.client.plc_start() if what == "start" else self.client.plc_stop()
            self.log("PLC %s -> %s" % (what, STATE_NAMES.get(st, st)))
            self._poll_now()
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def suspend(self):
        if self._need_conn():
            return
        try:
            self.client.dbg_suspend()
            self.log("suspend requested")
            self.root.after(300, self._poll_now)
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def resume(self):
        if self._need_conn():
            return
        try:
            self.client.dbg_resume()
            self.log("resume")
            self.root.after(300, self._poll_now)
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def step(self):
        if self._need_conn():
            return
        try:
            self.client.dbg_step()
            self.log("step")
            self.root.after(300, self._poll_now)
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    # ----------------------------------------------------------- breakpoints

    def load_stmt_map(self, path):
        self.stmts = parse_stmt_map(path)
        self.stmt_by_id = {s[0]: s for s in self.stmts}
        self.lb_stmts.delete(0, tk.END)
        for sid, pou, fname, line in self.stmts:
            show = fname.replace("\\", "/").split("/")[-1]
            self.lb_stmts.insert(tk.END, "#%04d  %-12s %s:%d" % (sid, pou, show, line))
        self.log("loaded %d statements" % len(self.stmts))

    def toggle_bp_st(self):
        if self._need_conn():
            return
        sel = self.lb_stmts.curselection()
        if not sel:
            return
        sid, pou, fname, line = self.stmts[sel[0]]
        try:
            if sid in self.bp_st:
                self.client.bp_clr(DBG_BP_TYPE_ST, sid)
                self.bp_st.discard(sid)
                self.log("BP cleared  ST #%d %s:%d" % (sid, fname, line))
            else:
                self.client.bp_set(DBG_BP_TYPE_ST, sid)
                self.bp_st.add(sid)
                self.log("BP set      ST #%d %s:%d" % (sid, fname, line))
            self.lbl_bp_st.config(text=str(len(self.bp_st)))
            self._mark_stmt_bp(sel[0])
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def _mark_stmt_bp(self, idx):
        sid, pou, fname, line = self.stmts[idx]
        mark = "*" if sid in self.bp_st else " "
        self.lb_stmts.delete(idx)
        self.lb_stmts.insert(idx, "%s#%04d %-12s %s:%d" % (mark, sid, pou, fname, line))

    def clear_bp_st(self):
        if self._need_conn():
            return
        try:
            self.client.bp_clr(DBG_BP_TYPE_ST, BP_ALL)
            self.bp_st.clear()
            self.lbl_bp_st.config(text="0")
            self.log("all ST breakpoints cleared")
            for i in range(len(self.stmts)):
                if self.lb_stmts.get(i).startswith("*"):
                    self._mark_stmt_bp(i)
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def toggle_bp_cfunc(self):
        if self._need_conn():
            return
        sel = self.lb_cfuncs.curselection()
        if not sel:
            return
        name = self.cfuncs[sel[0]]
        try:
            if name in self.bp_c:
                self.client.bp_clr(DBG_BP_TYPE_CFUNC, 0, name)
                self.bp_c.discard(name)
                self.log("BP cleared  C  %s" % name)
            else:
                self.client.bp_set(DBG_BP_TYPE_CFUNC, 0, name)
                self.bp_c.add(name)
                self.log("BP set      C  %s" % name)
            self.lbl_bp_c.config(text=str(len(self.bp_c)))
            self.lb_cfuncs.delete(sel[0])
            self.lb_cfuncs.insert(sel[0], ("* " if name in self.bp_c else "  ") + name)
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def clear_bp_c(self):
        if self._need_conn():
            return
        try:
            self.client.bp_clr(DBG_BP_TYPE_CFUNC, 0, None)
            self.bp_c.clear()
            self.lbl_bp_c.config(text="0")
            self.log("all C function breakpoints cleared")
            for i in range(len(self.cfuncs)):
                self.lb_cfuncs.delete(i)
                self.lb_cfuncs.insert(i, "  " + self.cfuncs[i])
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    # -------------------------------------------------------------- variables

    def _fill_var_list(self):
        self.tv_vars.delete(*self.tv_vars.get_children())
        for idx, name, vtype in self.vars:
            self.tv_vars.insert("", tk.END, iid=str(idx),
                                values=(idx, "%s (%s)" % (name, vtype), "-"))

    def _fill_cfunc_list(self):
        self.lb_cfuncs.delete(0, tk.END)
        for name in self.cfuncs:
            self.lb_cfuncs.insert(tk.END, "  " + name)

    def read_vars(self):
        if self._need_conn():
            return
        try:
            for idx, name, vtype in self.vars:
                try:
                    raw = self.client.var_read(idx)
                    self.tv_vars.set(str(idx), "value", fmt_value(raw))
                except (OSError, ProtoError) as e:
                    self.tv_vars.set(str(idx), "value", "err")
                    if "closed" in str(e):
                        raise
            self.log("variables read")
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    def write_var(self):
        if self._need_conn():
            return
        sel = self.tv_vars.selection()
        if not sel:
            return
        idx = int(sel[0])
        vtype = next((t for i, n, t in self.vars if i == idx), "DINT")
        text = self.e_varval.get().strip()
        try:
            data = self._parse_write(vtype, text)
            self.client.var_write(idx, data)
            self.log("written #%d = %s" % (idx, text))
            self.read_vars()
        except ValueError as e:
            messagebox.showerror("plc debugger", str(e))
        except (OSError, ProtoError) as e:
            self.log("error: %s" % e)

    @staticmethod
    def _parse_write(vtype, text):
        v = int(text, 0)  # supports 0x.. hex
        if vtype == "BOOL":
            return bytes([1 if v else 0])
        if vtype == "REAL":
            return struct.pack("<f", float(text))
        if vtype == "LREAL":
            return struct.pack("<d", float(text))
        if v < 0:
            v &= 0xFFFFFFFFFFFFFFFF
        for size in (1, 2, 4, 8):
            if 0 <= v < (1 << (8 * size)):
                return v.to_bytes(size, "little")
        raise ValueError("value out of range")

    # ----------------------------------------------------------------- polling

    def _poll_now(self):
        self._poll()

    def _poll(self):
        if self.connected:
            try:
                plc_state, app_state, hit_id = self.client.dbg_state()
                txt = "PLC: %s | app: %s" % (
                    STATE_NAMES.get(plc_state, hex(plc_state)),
                    APP_STATE_NAMES.get(app_state, hex(app_state)),
                )
                if app_state == DBG_ST_SUSPENDED:
                    txt += " | hit: " + self._describe_hit(hit_id)
                    if hit_id != self.last_hit:
                        self.last_hit = hit_id
                        self.log("HIT %s" % self._describe_hit(hit_id))
                elif self.last_hit is not None:
                    self.last_hit = None
                self.lbl_state.config(text=txt)
            except (OSError, ProtoError) as e:
                self.log("connection lost: %s" % e)
                self.connected = False
                self.client.close()
                self.btn_conn.config(text="Connect")
                self.lbl_state.config(text="disconnected")
        self.root.after(self.POLL_MS, self._poll)

    def _describe_hit(self, hit_id):
        if hit_id & DBG_CFUNC_FLAG:
            idx = hit_id & ~DBG_CFUNC_FLAG
            if idx < len(self.cfuncs):
                return "C func %s" % self.cfuncs[idx]
            return "C func #%d" % idx
        s = self.stmt_by_id.get(hit_id)
        if s:
            _, pou, fname, line = s
            return "ST #%d %s (%s:%d)" % (hit_id, pou, fname, line)
        return "ST #%d" % hit_id


def main():
    ap = argparse.ArgumentParser(description="plc-rte PLC program debugger")
    ap.add_argument("host", nargs="?", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=DBG_PORT)
    ap.add_argument("--stmts", help="app_stmts_loc.c from the userapp build")
    ap.add_argument("--vars", help="VARIABLES.csv from the userapp build")
    ap.add_argument("--cfuncs", help="cfuncs.map from the userapp build")
    args = ap.parse_args()

    root = tk.Tk()
    app = DebuggerApp(root, args)
    root.protocol("WM_DELETE_WINDOW", lambda: (app.client.close(), root.destroy()))
    root.mainloop()


if __name__ == "__main__":
    sys.exit(main())
