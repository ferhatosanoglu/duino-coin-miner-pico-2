#!/usr/bin/env bash
# Build PicoMiner for Raspberry Pi Pico 2 W -> build/PicoMiner.uf2
set -euo pipefail
cd "$(dirname "$0")"

BOARD_URL="https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json"
# 250 MHz overclock, 64KB LittleFS for config, -O3
FQBN="rp2040:rp2040:rpipico2w:flash=4194304_65536,freq=250,opt=Optimize3"

if ! command -v arduino-cli >/dev/null; then
  echo "arduino-cli not found. Install it with: brew install arduino-cli"
  exit 1
fi

if ! arduino-cli core list | grep -q '^rp2040:rp2040'; then
  echo "== Installing Raspberry Pi Pico core (Earle Philhower) =="
  arduino-cli core update-index --additional-urls "$BOARD_URL"
  arduino-cli core install rp2040:rp2040 --additional-urls "$BOARD_URL"
fi

echo "== Compiling =="
arduino-cli compile \
  --fqbn "$FQBN" \
  --output-dir build \
  PicoMiner

echo
echo "Done: $(pwd)/build/PicoMiner.ino.uf2"
echo "Flash: hold BOOTSEL while plugging in the Pico, then copy the .uf2 to the RP2350 drive."
