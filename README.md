<div align="center">

# ✳️ Claude Buddy

**A tiny desk display that shows what all your Claude Code sessions are doing,<br/>with a crew of little helper-bots that get to work whenever Claude does.**

[![Release](https://img.shields.io/github/v/release/konraddzbik/token-monitor?style=flat-square&color=d97757)](https://github.com/konraddzbik/token-monitor/releases)
![XIAO](https://img.shields.io/badge/XIAO%20ESP32--S3%20Plus-1.47%22%20touch-ffb828?style=flat-square)
![M5StickC Plus](https://img.shields.io/badge/M5StickC%20Plus-1.14%22-50dc78?style=flat-square)
![Host](https://img.shields.io/badge/host-macOS-5aa0ff?style=flat-square)
![Claude Code](https://img.shields.io/badge/Claude%20Code-hooks-d97757?style=flat-square)

<img src="docs/skins/bits.gif" alt="Claude Buddy - Bits skin" width="640"/>

</div>

---

## 🖥️ Supported devices

| Device | Screen | Controls | Extras |
|---|---|---|---|
| **Seeed XIAO ESP32-S3 Plus** + XIAO 1.47" IPS touch display | 320×172, JD9853A | tap = session list · long-press screen or hold USR2 = next skin · USR1 = brightness · USR2 = screen on/off | |
| **M5StickC Plus** | 240×135, ST7789v2 | M5 button = session list (hold = next skin) · side button = brightness (hold 1 s = sound on/off) · power button = screen on/off | 🔔 buzzer chirps on *needs you* / *done* · 🔴 LED blinks while a session needs you |

You can plug in several at once. The bridge drives every connected board.

## 🎨 Skins

Four skins, each with its own palette, scenery and characters. Switch with a long-press (see controls above); the board remembers your choice. All characters are original designs made for this project.

| | |
|---|---|
| <img src="docs/skins/bits.gif" width="380"/><br/>**Bits**: clay-orange helper robots on a night building site. They carry crates, hammer rocks and push carts. | <img src="docs/skins/blobs.gif" width="380"/><br/>**Blobs**: jelly blobs in a pastel candy meadow. They juggle, bounce on a trampoline and type on tiny laptops. When they need you they wobble and sweat. When idle they melt into a puddle and blow a bubble. |
| <img src="docs/skins/spuds.gif" width="380"/><br/>**Spuds**: potato dudes with mustaches and hats at sunset. They lift dumbbells (and turn red), run in a hamster wheel and dance disco. When they need you they panic. When idle they snore lying down. | <img src="docs/skins/boos.gif" width="380"/><br/>**Boos**: little ghosts under a purple moon. They carry lanterns, type code that floats away and stir a cauldron. When they need you they ask "BOO?". When idle they nap in a nightcap. |

Previews are rendered from the real firmware drawing code by `tools/sim/render.sh`, so no hardware is needed to design a skin.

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
- **Session list** (tap / M5 button) shows each session's current tool or detail.
- Important messages wake the screen.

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
2. **Bridge:** `bridge.py` runs as a launchd agent. It combines the sessions, drops stale ones, polls the status page and streams a snapshot to **every connected board** twice a second. It finds boards by USB ID: native Espressif USB, or an FTDI/CH9102/CP210x bridge that reports itself as M5Stack. Extra ports can be forced with `CLAUDE_BUDDY_PORTS`. It reconnects when you replug a board.
3. **Firmware:** the shared `ClaudeBuddy` library parses the protocol and draws a full frame into an off-screen sprite at about 30 fps. Its layout adapts to the screen size. Each device sketch only initializes its hardware: display through [Seeed_GFX2](https://github.com/Seeed-Studio/Seeed_GFX2), plus buttons, touch, backlight and buzzer.

## 🚀 Quick start

**You need:** a Mac, Python 3, [`arduino-cli`](https://arduino.github.io/arduino-cli/) (`brew install arduino-cli`) and a supported board plugged in over USB-C.

```bash
git clone https://github.com/konraddzbik/token-monitor.git
cd token-monitor

host/install.sh      # hooks + bridge (runs at login)
firmware/flash.sh                  # XIAO ESP32-S3 + 1.47" (first run downloads the ESP32 toolchain, ~2 GB)
firmware/flash.sh m5stickc_plus    # M5StickC Plus
```

Or skip the toolchain and flash a prebuilt image from the [latest release](https://github.com/konraddzbik/token-monitor/releases/latest):

```bash
pip install esptool
esptool --chip esp32s3 write-flash 0x0 claude-buddy-xiao-esp32s3-147-v1.2.0.bin
esptool --chip esp32 -b 115200 write-flash 0x0 claude-buddy-m5stickc-plus-v1.2.0.bin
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
  libraries/ClaudeBuddy/   shared core: protocol, state, layout + renderer, skins (BuddySkins.h)
  xiao_esp32s3_147/        device sketch: XIAO ESP32-S3 Plus + 1.47" touch display
  m5stickc_plus/           device sketch: M5StickC Plus (AXP192, buzzer, LED)
  flash.sh                 build & upload: flash.sh [device] [--build-only]
  seeed_gfx2-idf6.patch   lets Seeed_GFX2 build on esp32 core 4.x / ESP-IDF 6
tools/sim/                 desktop simulator: renders the firmware UI to PNG/GIF (docs/skins)
docs/skins/                skin previews
```

## 🛠️ Troubleshooting

<details>
<summary><b>The screen still shows the factory demo</b></summary>

The firmware isn't flashed yet. Run `firmware/flash.sh <device>`. If the upload can't find the port, set it yourself with `PORT=/dev/cu.xxx firmware/flash.sh <device>`.

Back up the original firmware first if you want to keep it: `esptool -p <port> read-flash 0 0x400000 backup.bin`. On the M5StickC Plus add `--no-stub` if the read stops with *Corrupt data*.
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

Change `display.setRotation(1)` to `3` in the device sketch, then flash again. Colors live in `firmware/libraries/ClaudeBuddy/src/ClaudeBuddy.h` (`namespace col`).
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

- [x] M5StickC Plus
- [ ] More boards and displays (round displays, e-paper, larger TFTs). A new board is a ~100-line sketch on top of `ClaudeBuddy`.
- [x] Skins: Bits, Blobs, Spuds, Boos
- [ ] Seasonal skins, and picking the skin from the Mac
- [ ] Tap a session to bring its terminal to the front
- [ ] Token and usage stats per session
- [ ] Linux / Windows bridge

---

<div align="center">
<sub>Built with Claude Code · All characters are original designs made for this project</sub>
</div>

## ➕ Adding a new device

1. Create `firmware/<device>/<device>.ino`. Initialize the display, create a full-screen sprite, then do:

   ```cpp
   buddy::BuddyState state;
   buddy::BuddyUI<YourCanvas> ui(state);   // any TFT_eSPI-style canvas
   ui.begin(width, height);
   // loop: state.feed(Serial); ui.render(canvas); canvas.pushSprite(0, 0);
   //       ui.toggleView() on your "list" button; ui.takeEvents() for sound / LED / wake
   ```
2. Add a `case` to `firmware/flash.sh` with the board's FQBN and port pattern.
3. If the board uses a USB-UART bridge, make sure `host/bridge.py` (`is_buddy_port`) recognizes it.

## 🎭 Adding a skin

1. Add an entry to `SkinId` and `THEMES` in `firmware/libraries/ClaudeBuddy/src/BuddySkins.h` (palette for sky, ground, header and panels).
2. Add a scenery `case` in `drawScenery()`, and a `drawXxxChar(c, CharCtx)` renderer that handles `st` = `w`/`a`/`i` and working `task` 0–2.
3. Hook it into `drawCharacter()` (and `walks()` in `ClaudeBuddy.h` if its animations move around).
4. Run `tools/sim/render.sh` and look at `docs/skins/`.
