#!/usr/bin/env python3
"""Claude Buddy bridge: aggregates Claude Code session state and streams it to
the XIAO ESP32-S3 1.47" display over USB serial.

Line protocol (host -> device, ASCII, '\n' terminated):
  T HH:MM                         clock
  C <working> <waiting> <idle>    session counts
  R                               begin session list
  S <w|a|i>|<project>|<detail>    one session (max 6), w=working a=needs you i=idle
  E                               end session list
  A <none|minor|major|critical|maintenance|unknown>|<description>   Claude service status
  M <d|a|s|i>|<text>              new message: done / attention / status / info
Device -> host: "HELLO buddy <ver>" on boot, "PING" occasionally.
"""
import glob
import json
import os
import threading
import time
import urllib.request

import serial
import serial.tools.list_ports

BASE = os.path.expanduser("~/.claude-buddy")
SESS = os.path.join(BASE, "sessions")
EVENTS = os.path.join(BASE, "events.jsonl")
STATUS_URL = "https://status.claude.com/api/v2/summary.json"
ESPRESSIF_VID = 0x303A
UART_BRIDGE_VIDS = {0x0403, 0x1A86, 0x10C4}  # FTDI, WCH (CH9102), Silicon Labs

STALE_WORKING = 20 * 60   # a 'working' session silent this long is treated as idle
DROP_IDLE = 8 * 3600      # forget sessions untouched this long (crashed / closed without SessionEnd)

status = {"indicator": "unknown", "desc": "checking status...", "incidents": []}


def ascii(s, n):
    s = "".join(c if 32 <= ord(c) < 127 and c != "|" else ("-" if c == "|" else " ") for c in str(s))
    s = " ".join(s.split())
    return s[:n]


def poll_status():
    """Claude service status from the public status page; queues a message on change."""
    last_key = None
    while True:
        try:
            req = urllib.request.Request(STATUS_URL, headers={"User-Agent": "claude-buddy/1.0"})
            with urllib.request.urlopen(req, timeout=15) as r:
                d = json.load(r)
            ind = d.get("status", {}).get("indicator", "unknown")
            desc = d.get("status", {}).get("description", "")
            incs = [i.get("name", "") for i in d.get("incidents", []) if i.get("status") != "resolved"]
            if any(m.get("status") == "in_progress" for m in d.get("scheduled_maintenances", [])):
                ind = "maintenance" if ind == "none" else ind
            status.update(indicator=ind, desc=desc, incidents=incs)
            key = (ind, tuple(incs))
            if last_key is not None and key != last_key:
                text = incs[0] if incs else ("All Claude systems operational" if ind == "none" else desc)
                pending.append(("s", text))
            last_key = key
        except Exception:
            status.update(indicator="unknown", desc="status page unreachable")
        time.sleep(120)


pending = []  # (level, text) messages waiting to be sent


def load_sessions():
    now = time.time()
    out = []
    for p in glob.glob(os.path.join(SESS, "*.json")):
        try:
            with open(p) as f:
                s = json.load(f)
        except Exception:
            continue
        age = now - s.get("updated", 0)
        if age > DROP_IDLE:
            try:
                os.remove(p)
            except OSError:
                pass
            continue
        if s.get("state") == "working" and age > STALE_WORKING:
            s["state"] = "idle"
            s["detail"] = "quiet"
        out.append(s)
    order = {"waiting": 0, "working": 1, "idle": 2}
    out.sort(key=lambda s: (order.get(s.get("state"), 3), -s.get("updated", 0)))
    return out


class EventTail:
    def __init__(self):
        self.pos = os.path.getsize(EVENTS) if os.path.exists(EVENTS) else 0

    def poll(self):
        if not os.path.exists(EVENTS):
            return
        size = os.path.getsize(EVENTS)
        if size < self.pos:
            self.pos = 0
        if size > 50_000:  # keep the log small
            os.replace(EVENTS, EVENTS + ".old")
            self.pos = 0
            return
        with open(EVENTS) as f:
            f.seek(self.pos)
            for line in f:
                try:
                    e = json.loads(line)
                except Exception:
                    continue
                lvl = {"done": "d", "attention": "a"}.get(e.get("kind"), "i")
                pending.append((lvl, "%s: %s" % (e.get("project", "?"), e.get("text", ""))))
            self.pos = f.tell()


def is_buddy_port(p):
    """Boards we drive: native-USB Espressif chips, and M5Stack devices behind
    a USB-UART bridge (FTDI / CH9102 / CP210x) that identify as M5Stack.
    Extra ports can be forced with CLAUDE_BUDDY_PORTS=/dev/cu.a,/dev/cu.b"""
    forced = [x for x in os.environ.get("CLAUDE_BUDDY_PORTS", "").split(",") if x]
    if p.device in forced:
        return True
    if not p.device.startswith("/dev/cu."):
        return False
    if p.vid == ESPRESSIF_VID:
        return True
    ident = " ".join(filter(None, [p.manufacturer, p.product, p.description])).lower()
    return p.vid in UART_BRIDGE_VIDS and "m5" in ident


def find_ports():
    return sorted((p for p in serial.tools.list_ports.comports() if is_buddy_port(p)), key=lambda p: p.device)


def open_port(p):
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout, ser.write_timeout = p.device, 115200, 0, 1
    if p.vid != ESPRESSIF_VID:
        # USB-UART bridge with the classic auto-reset circuit (M5StickC, ...):
        # open with DTR/RTS de-asserted or the chip resets / enters the bootloader.
        # Native-USB Espressif chips (USB Serial/JTAG) are the opposite: there
        # de-asserting DTR while RTS is still up pulses reset, so keep defaults.
        ser.dtr = False
        ser.rts = False
    ser.open()
    return ser


def frame():
    sess = load_sessions()
    cnt = {k: sum(1 for s in sess if s.get("state") == k) for k in ("working", "waiting", "idle")}
    lines = [time.strftime("T %H:%M"), "C %d %d %d" % (cnt["working"], cnt["waiting"], cnt["idle"]), "R"]
    for s in sess[:6]:
        ch = {"working": "w", "waiting": "a"}.get(s.get("state"), "i")
        lines.append("S %s|%s|%s" % (ch, ascii(s.get("project", "?"), 18), ascii(s.get("detail", ""), 48)))
    lines.append("E")
    desc = status["incidents"][0] if status["incidents"] else status["desc"]
    lines.append("A %s|%s" % (status["indicator"], ascii(desc, 60)))
    return lines


def main():
    os.makedirs(SESS, exist_ok=True)
    threading.Thread(target=poll_status, daemon=True).start()
    tail = EventTail()
    devices = {}  # port -> {"ser": Serial, "hello": bool}
    last_scan = 0
    host = ascii(os.uname().nodename.split(".")[0], 30)
    while True:
        if time.time() - last_scan > 2:
            last_scan = time.time()
            for p in find_ports():
                dev = p.device
                if dev in devices:
                    continue
                try:
                    devices[dev] = {"ser": open_port(p), "hello": False}
                    print("connected", dev, flush=True)
                except (serial.SerialException, OSError) as e:
                    print("open failed", dev, e, flush=True)
        tail.poll()
        out = frame()
        msgs = ["M %s|%s" % (lvl, ascii(text, 90)) for lvl, text in pending]
        pending.clear()
        for dev, d in list(devices.items()):
            lines = list(out)
            if not d["hello"]:
                lines.append("M i|Connected to %s" % host)
                d["hello"] = True
            try:
                d["ser"].write(("\n".join(lines + msgs) + "\n").encode())
                if b"HELLO" in d["ser"].read(4096):  # device rebooted: greet again
                    d["hello"] = False
            except (serial.SerialException, OSError) as e:
                print("disconnected", dev, e, flush=True)
                try:
                    d["ser"].close()
                except Exception:
                    pass
                del devices[dev]
        time.sleep(0.5)


if __name__ == "__main__":
    main()
