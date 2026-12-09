# Claude Buddy

A desk display for Claude Code on a **Seeed XIAO ESP32-S3 Plus + XIAO 1.47" IPS touch display**.

- Little helper-bots ("Bits"), one per Claude Code session.
  - When a session is **working**, its bot carries crates, hammers rocks or pushes a cart.
  - When a session **needs you** (permission prompt or waiting for input), its bot jumps with a `!` bubble and the header flashes.
  - When a session is **idle**, its bot naps.
- Footer: counts of working, need-you and idle sessions, plus a message ticker ("DONE token-monitor: finished in 3m12s", "NEEDS YOU ...").
- Header: Claude service status from status.claude.com, which flashes on incidents, plus a clock.
- Tap the screen to see the session list with the current tool or detail of each session. USR1 cycles brightness, and USR2 turns the screen on or off. Important messages wake the screen.

```
Claude Code hooks ──> ~/.claude-buddy/sessions/*.json ──> bridge.py (launchd) ──USB serial──> ESP32 display
                                      events.jsonl ──┘          └── status.claude.com (every 2 min)
```

## Setup

```bash
# host side: venv, Claude Code hooks (merged into ~/.claude/settings.json, backup kept), launchd bridge
host/install.sh

# firmware (needs arduino-cli; installs the esp32 core + Seeed_GFX2 on first run)
firmware/flash.sh
```

New Claude Code sessions pick up the hooks automatically. Already-running sessions reload them the next time they start.

## Files

| Path | What it does |
|---|---|
| `host/hook.py` | Hook for SessionStart, UserPromptSubmit, Pre/PostToolUse, Notification, Stop and SessionEnd. Writes per-session state and never blocks Claude. |
| `host/bridge.py` | Combines the session state, polls the status page and streams a line protocol to the board. Reconnects when the board is replugged. |
| `host/install.sh` | Installs the host side. Uninstall with `launchctl bootout gui/$(id -u)/com.claude-buddy.bridge` and by removing the hook entries. |
| `firmware/claude_buddy/` | The Arduino sketch: Seeed_GFX2, full-frame PSRAM sprite at about 30 fps. |

The serial line protocol is documented at the top of `host/bridge.py`.
