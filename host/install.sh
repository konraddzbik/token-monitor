#!/bin/bash
# Installs the Claude Buddy host side on macOS:
#   1. ~/.claude-buddy/ with a Python venv (pyserial) and copies of hook.py / bridge.py
#   2. Claude Code hooks in ~/.claude/settings.json (merged; a backup is written first)
#   3. a launchd agent that keeps bridge.py running and reconnects when the board is plugged in
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="$HOME/.claude-buddy"
PLIST="$HOME/Library/LaunchAgents/com.claude-buddy.bridge.plist"
PY="$(command -v python3)"

mkdir -p "$DEST/sessions"
cp "$HERE/hook.py" "$HERE/bridge.py" "$DEST/"
[ -x "$DEST/venv/bin/python" ] || "$PY" -m venv "$DEST/venv"
"$DEST/venv/bin/pip" -q install --disable-pip-version-check pyserial

# --- hooks ---
SETTINGS="$HOME/.claude/settings.json"
mkdir -p "$HOME/.claude"
[ -f "$SETTINGS" ] || echo '{}' > "$SETTINGS"
cp "$SETTINGS" "$SETTINGS.bak-claude-buddy"
"$PY" - "$SETTINGS" "$DEST/hook.py" <<'EOF'
import json, sys
path, hook = sys.argv[1], sys.argv[2]
cmd = f'python3 "{hook}"'
with open(path) as f:
    s = json.load(f)
hooks = s.setdefault("hooks", {})
events = ["SessionStart", "UserPromptSubmit", "PreToolUse", "PostToolUse",
          "Notification", "Stop", "SubagentStop", "SessionEnd"]
for ev in events:
    groups = hooks.setdefault(ev, [])
    if any(h.get("command") == cmd for g in groups for h in g.get("hooks", [])):
        continue
    groups.append({"hooks": [{"type": "command", "command": cmd, "timeout": 5}]})
with open(path, "w") as f:
    json.dump(s, f, indent=2)
print("hooks registered in", path)
EOF

# --- launchd agent ---
cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>com.claude-buddy.bridge</string>
  <key>ProgramArguments</key><array>
    <string>$DEST/venv/bin/python</string><string>$DEST/bridge.py</string>
  </array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>StandardOutPath</key><string>$DEST/bridge.log</string>
  <key>StandardErrorPath</key><string>$DEST/bridge.log</string>
</dict></plist>
EOF
launchctl bootout "gui/$(id -u)/com.claude-buddy.bridge" 2>/dev/null || true
launchctl bootstrap "gui/$(id -u)" "$PLIST"
echo "bridge running (log: $DEST/bridge.log)"
