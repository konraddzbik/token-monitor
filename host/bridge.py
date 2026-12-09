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


def find_port():
    for p in serial.tools.list_ports.comports():
        if p.vid == ESPRESSIF_VID:
            return p.device
    return None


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
    ser = None
    sent_hello = False
    while True:
        try:
            if ser is None:
                port = find_port()
                if not port:
                    time.sleep(2)
                    continue
                ser = serial.Serial(port, 115200, timeout=0, write_timeout=1)
                sent_hello = False
                print("connected", port, flush=True)
            tail.poll()
            out = frame()
            if not sent_hello:
                out.append("M i|Connected to %s" % ascii(os.uname().nodename.split(".")[0], 30))
                sent_hello = True
            while pending:
                lvl, text = pending.pop(0)
                out.append("M %s|%s" % (lvl, ascii(text, 90)))
            ser.write(("\n".join(out) + "\n").encode())
            data = ser.read(4096)
            if b"HELLO" in data:  # device rebooted: resend greeting
                sent_hello = False
            time.sleep(0.5)
        except (serial.SerialException, OSError) as e:
            print("serial error:", e, flush=True)
            try:
                ser and ser.close()
            except Exception:
                pass
            ser = None
            time.sleep(2)


if __name__ == "__main__":
    main()
