#!/usr/bin/env python3
"""Claude Code hook -> per-session state file for the Claude Buddy display.

Registered for SessionStart, UserPromptSubmit, PreToolUse, PostToolUse,
Notification, Stop, SubagentStop and SessionEnd. Reads the hook JSON on stdin,
updates ~/.claude-buddy/sessions/<session_id>.json and appends notable events
to ~/.claude-buddy/events.jsonl. Must be fast and must never fail the session:
every error is swallowed and the hook always exits 0 with no output.
"""
import json
import os
import sys
import time

BASE = os.path.expanduser("~/.claude-buddy")
SESS = os.path.join(BASE, "sessions")
EVENTS = os.path.join(BASE, "events.jsonl")


def project_name(cwd):
    return os.path.basename(cwd.rstrip("/")) or cwd or "?"


def write_json(path, data):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        json.dump(data, f)
    os.replace(tmp, path)


def event(kind, project, text):
    with open(EVENTS, "a") as f:
        f.write(json.dumps({"t": time.time(), "kind": kind, "project": project, "text": text}) + "\n")


def main():
    data = json.load(sys.stdin)
    sid = data.get("session_id") or "unknown"
    name = data.get("hook_event_name", "")
    cwd = data.get("cwd") or os.getcwd()
    proj = project_name(cwd)
    os.makedirs(SESS, exist_ok=True)
    path = os.path.join(SESS, sid + ".json")

    if name == "SessionEnd":
        try:
            os.remove(path)
        except FileNotFoundError:
            pass
        return

    try:
        with open(path) as f:
            st = json.load(f)
    except Exception:
        st = {"id": sid, "started": time.time(), "state": "idle", "detail": ""}
    st.update({"project": proj, "cwd": cwd, "updated": time.time()})

    if name == "SessionStart":
        st.update(state="idle", detail="ready")
    elif name == "UserPromptSubmit":
        st.update(state="working", detail="thinking", since=time.time())
    elif name == "PreToolUse":
        tool = data.get("tool_name", "tool")
        st.update(state="working", detail=tool)
        st.setdefault("since", time.time())
    elif name == "PostToolUse":
        if st.get("state") != "working":
            st["since"] = time.time()
        st.update(state="working", detail="thinking")
    elif name == "Notification":
        msg = data.get("message", "") or "needs attention"
        ntype = data.get("notification_type", "")
        if "permission" in msg.lower() or ntype == "permission_prompt":
            st.update(state="waiting", detail=msg)
            event("attention", proj, msg)
        elif st.get("state") != "working":
            st.update(state="waiting", detail="waiting for your input")
            event("attention", proj, msg)
    elif name == "Stop":
        took = int(time.time() - st.get("since", time.time()))
        st.update(state="idle", detail="done")
        st.pop("since", None)
        if took >= 5:  # don't spam for instant replies
            event("done", proj, "finished in %dm%02ds" % (took // 60, took % 60) if took >= 60 else "finished in %ds" % took)
    elif name == "SubagentStop":
        pass  # main agent keeps working; just refresh the timestamp
    write_json(path, st)


if __name__ == "__main__":
    try:
        main()
    except Exception:
        pass
    sys.exit(0)
