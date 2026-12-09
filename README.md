<div align="center">

# ✳️ Claude Buddy

**A tiny desk display that shows what all your Claude Code sessions are doing,<br/>with a crew of little helper-bots that get to work whenever Claude does.**

[![Release](https://img.shields.io/github/v/release/konraddzbik/token-monitor?style=flat-square&color=d97757)](https://github.com/konraddzbik/token-monitor/releases)
![Platform](https://img.shields.io/badge/board-XIAO%20ESP32--S3%20Plus-ffb828?style=flat-square)
![Display](https://img.shields.io/badge/display-1.47%22%20IPS%20touch-50dc78?style=flat-square)
![Host](https://img.shields.io/badge/host-macOS-5aa0ff?style=flat-square)
![Claude Code](https://img.shields.io/badge/Claude%20Code-hooks-d97757?style=flat-square)

<img src="docs/preview.svg" alt="Claude Buddy display preview" width="640"/>

</div>

---

## ✨ What it does

Every Claude Code session on your machine gets its own **Bit**, a little clay-orange helper-bot that lives on the display:

| Session state | What its Bit does | Antenna |
|---|---|---|
| 🟢 **Working** (thinking, running tools) | Carries crates, hammers rocks or pushes a cart | green |
| 🟡 **Needs you** (permission prompt, waiting for input) | Jumps up and down with a `!` bubble while the header flashes | blinking red/amber |
| ⚪ **Idle** | Takes a nap 💤 | grey |

Around the scene:

- **Header:** the live **Claude service status** from status.claude.com (`API OK` / `DEGRADED` / `OUTAGE` / `MAINT`) and a clock.
- **Footer:** counts of working, need-you and idle sessions, plus a **message ticker**:
  - `DONE token-monitor: finished in 3m12s` 🎉, with confetti
  - `NEEDS YOU pr-pulse: Claude needs your permission to use Bash`
  - `STATUS Elevated errors on Claude Opus`
- **Tap the screen** for a session list showing each session's current tool or detail.
- **Buttons:** **USR1** cycles brightness and **USR2** turns the screen on or off. Important messages wake the screen.

## 🧩 How it works

```mermaid
flowchart LR
    subgraph Mac["💻 Your Mac"]
        CC1["Claude Code<br/>session A"] -- hooks --> H["hook.py"]
        CC2["Claude Code<br/>session B"] -- hooks --> H
        H --> S[("~/.claude-buddy/<br/>sessions/*.json<br/>events.jsonl")]
        S --> B["bridge.py<br/><sub>launchd agent</sub>"]
        ST["status.claude.com"] -. every 2 min .-> B
    end
    B == "USB serial<br/>line protocol" ==> D["🖥️ XIAO ESP32-S3<br/>1.47&quot; display"]
```

1. **Hooks:** `SessionStart`, `UserPromptSubmit`, `Pre/PostToolUse`, `Notification`, `Stop` and `SessionEnd` call `hook.py`. It writes one small JSON file per session and never blocks Claude: it is fast, swallows every error and always exits 0.
2. **Bridge:** `bridge.py` runs as a launchd agent. It combines the sessions, drops stale ones, polls the status page and streams a snapshot to the board twice a second. It finds the board by its Espressif USB ID and reconnects when you replug it.
3. **Firmware:** draws a full 320×172 frame into a PSRAM sprite at about 30 fps with [Seeed_GFX2](https://github.com/Seeed-Studio/Seeed_GFX2) and pushes it over SPI.

## 🚀 Quick start

**You need:** a Mac, Python 3, [`arduino-cli`](https://arduino.github.io/arduino-cli/) (`brew install arduino-cli`) and the board plugged in over USB-C.

```bash
git clone https://github.com/konraddzbik/token-monitor.git
cd token-monitor

host/install.sh      # hooks + bridge (runs at login)
firmware/flash.sh    # build & flash (first run downloads the ESP32 toolchain, ~2 GB)
```

Or skip the toolchain and flash the prebuilt image from the [latest release](https://github.com/konraddzbik/token-monitor/releases/latest):

```bash
pip install esptool
esptool --chip esp32s3 write-flash 0x0 claude-buddy-xiao-esp32s3-147-v1.0.0.bin
```

Start a Claude Code session and your first Bit wakes up. 🤖

## 📡 Serial protocol

The protocol is plain ASCII lines at 115200 baud and doesn't depend on the device, so **any display can implement it**.

| Line | Meaning |
|---|---|
| `T 14:32` | Clock |
| `C <working> <waiting> <idle>` | Session counts |
| `R` … `S <w\|a\|i>\|<project>\|<detail>` … `E` | Session list snapshot (max 6) |
| `A <none\|minor\|major\|critical\|maintenance\|unknown>\|<text>` | Claude service status |
| `M <d\|a\|s\|i>\|<text>` | One-off message: **d**one, needs **a**ttention, **s**tatus, **i**nfo |

The device sends `HELLO buddy <ver>` on boot and `PING` every 5 s.

## 🗂️ Repository layout

```
host/
  hook.py          Claude Code hook → per-session state
  bridge.py        aggregator + status poller + serial streamer
  install.sh       venv, hook registration (merged, with backup), launchd agent
firmware/
  claude_buddy/    Arduino sketch for XIAO ESP32-S3 Plus + 1.47" touch display
  flash.sh         build & upload (pauses the bridge while flashing)
  seeed_gfx2-idf6.patch   lets Seeed_GFX2 build on esp32 core 4.x / ESP-IDF 6
docs/
  preview.svg      the picture at the top of this page
```

## 🛠️ Troubleshooting

<details>
<summary><b>The screen still shows the factory demo</b></summary>

The firmware isn't flashed yet. Run `firmware/flash.sh`. If the upload can't find the port, set it yourself with `PORT=/dev/cu.usbmodemXXXX firmware/flash.sh`.
</details>

<details>
<summary><b>"Waiting for PC bridge…" on the display</b></summary>

Check that the bridge is running and connected:

```bash
launchctl print gui/$(id -u)/com.claude-buddy.bridge | grep state
tail ~/.claude-buddy/bridge.log
```
</details>

<details>
<summary><b>Sessions don't show up</b></summary>

Sessions started **before** `install.sh` don't have the hooks yet, so restart them. Check that the state files exist with `ls ~/.claude-buddy/sessions`.
</details>

<details>
<summary><b>Picture is upside down / colors look wrong</b></summary>

Change `display.setRotation(1)` to `3` in `claude_buddy.ino`, or the palette in `initPalette()`, then flash again.
</details>

<details>
<summary><b>Uninstall</b></summary>

```bash
launchctl bootout gui/$(id -u)/com.claude-buddy.bridge
rm ~/Library/LaunchAgents/com.claude-buddy.bridge.plist
rm -rf ~/.claude-buddy
# restore hooks from the backup made by install.sh:
cp ~/.claude/settings.json.bak-claude-buddy ~/.claude/settings.json
```

Restoring the backup also undoes any other changes made to `settings.json` after the install. To keep those, remove only the `hook.py` entries by hand instead.
</details>

## 🗺️ Roadmap

- [ ] More boards and displays (round displays, e-paper, larger TFTs). They reuse the same host and protocol.
- [ ] Alternative designs and themes for the Bits
- [ ] Tap a session to bring its terminal to the front
- [ ] Token and usage stats per session
- [ ] Linux / Windows bridge

---

<div align="center">
<sub>Built with Claude Code · The Bits are original characters made for this project</sub>
</div>
