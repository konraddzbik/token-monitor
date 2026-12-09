#!/bin/bash
# Build and flash Claude Buddy.
#   firmware/flash.sh [device] [--build-only]
# Devices:
#   xiao_esp32s3_147   Seeed XIAO ESP32-S3 Plus + XIAO 1.47" touch display (default)
#   m5stickc_plus      M5StickC Plus
# Override the serial port with PORT=/dev/cu.xxx
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
DEVICE="${1:-xiao_esp32s3_147}"
BUILD_ONLY="${2:-}"
LIB="$HERE/.lib/Seeed_GFX2"

case "$DEVICE" in
  xiao_esp32s3_147)
    # On this board CDCOnBoot=default means "Enabled" (Serial over USB).
    FQBN="esp32:esp32:XIAO_ESP32S3_Plus:USBMode=hwcdc,CDCOnBoot=default,PSRAM=opi"
    PORT_GLOB="/dev/cu.usbmodem*" ;;
  m5stickc_plus)
    # its FTDI link drops data at 1.5 Mbaud on some units
    FQBN="esp32:esp32:m5stack_stickc_plus:UploadSpeed=115200"
    PORT_GLOB="/dev/cu.usbserial-*" ;;
  *) echo "unknown device: $DEVICE (xiao_esp32s3_147 | m5stickc_plus)"; exit 1 ;;
esac

arduino-cli config init >/dev/null 2>&1 || true
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json 2>/dev/null || true
arduino-cli core list | grep -q '^esp32:esp32' || { arduino-cli core update-index && arduino-cli core install esp32:esp32; }
if [ ! -d "$LIB" ]; then
  git clone --depth 1 https://github.com/Seeed-Studio/Seeed_GFX2 "$LIB"
  # Seeed_GFX2 targets esp32 core 3.3.x; this patch lets it build on core 4.x (ESP-IDF 6)
  git -C "$LIB" apply "$HERE/seeed_gfx2-idf6.patch" || echo "patch not applied (already fixed upstream?)"
fi

OUT="$HERE/build/$DEVICE"
arduino-cli compile --fqbn "$FQBN" --library "$LIB" --library "$HERE/libraries/ClaudeBuddy" \
  --output-dir "$OUT" "$HERE/$DEVICE"
[ "$BUILD_ONLY" = "--build-only" ] && { echo "built: $OUT/$DEVICE.ino.merged.bin"; exit 0; }

PORT="${PORT:-$(ls $PORT_GLOB 2>/dev/null | head -1)}"
[ -n "$PORT" ] || { echo "no $DEVICE found on $PORT_GLOB (set PORT=...)"; exit 1; }
# the bridge holds the port open; pause it while flashing
launchctl bootout "gui/$(id -u)/com.claude-buddy.bridge" 2>/dev/null && RESTART=1 || RESTART=0
trap '[ "$RESTART" = 1 ] && launchctl bootstrap "gui/$(id -u)" "$HOME/Library/LaunchAgents/com.claude-buddy.bridge.plist"' EXIT
arduino-cli upload --fqbn "$FQBN" -p "$PORT" --input-dir "$OUT" "$HERE/$DEVICE"
