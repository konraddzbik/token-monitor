#!/bin/bash
# Build and flash Claude Buddy to a XIAO ESP32-S3 Plus (1.47" touch display).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
LIB="$HERE/.lib/Seeed_GFX2"
# On this board CDCOnBoot=default means "Enabled" (Serial over USB).
FQBN="esp32:esp32:XIAO_ESP32S3_Plus:USBMode=hwcdc,CDCOnBoot=default,PSRAM=opi"

arduino-cli config init >/dev/null 2>&1 || true
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json 2>/dev/null || true
arduino-cli core list | grep -q '^esp32:esp32' || { arduino-cli core update-index && arduino-cli core install esp32:esp32; }
if [ ! -d "$LIB" ]; then
  git clone --depth 1 https://github.com/Seeed-Studio/Seeed_GFX2 "$LIB"
  # Seeed_GFX2 targets esp32 core 3.3.x; this patch lets it build on core 4.x (ESP-IDF 6)
  git -C "$LIB" apply "$HERE/seeed_gfx2-idf6.patch" || echo "patch not applied (already fixed upstream?)"
fi

PORT="${PORT:-$(ls /dev/cu.usbmodem* 2>/dev/null | head -1)}"
# the bridge holds the port open; pause it while flashing
launchctl bootout "gui/$(id -u)/com.claude-buddy.bridge" 2>/dev/null && RESTART=1 || RESTART=0
arduino-cli compile --fqbn "$FQBN" --library "$LIB" "$HERE/claude_buddy"
arduino-cli upload --fqbn "$FQBN" -p "$PORT" "$HERE/claude_buddy"
if [ "$RESTART" = 1 ]; then
  launchctl bootstrap "gui/$(id -u)" "$HOME/Library/LaunchAgents/com.claude-buddy.bridge.plist"
fi
