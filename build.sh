#!/bin/bash
#
# frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
#
# Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
# https://github.com/rh1tech/frank-fodder
#
# Licensed under the GNU General Public License v3.0 or later.
# See LICENSE for the full license text.
#

# build.sh - Build frank-fodder for RP2350
# Usage: ./build.sh [M1|M2] [CPU_MHz] [PSRAM_MHz] [FLASH_MHz]
# Defaults: M2, 504 MHz CPU, 166 MHz PSRAM, 88 MHz Flash
#
# Set USB_HID=1 to enable USB keyboard/mouse host support. PS/2 stays
# enabled either way; USB_HID=1 just disables the USB CDC stdio console
# (and its 5s startup wait) since Host and Device mode can't share the
# native USB controller.
#   USB_HID=1 ./build.sh        # USB keyboard + mouse, debug over UART
#   ./build.sh                  # default: PS/2 only, debug over USB CDC
#
# Lower PSRAM/Flash values (e.g. 100/66) trade ~40% rendering speed
# for safer timing margin on noisy boards. Default speeds match the
# CMakeLists baseline and give the full ~45 fps in the campaign menu.

BOARD=${1:-M2}
CPU=${2:-504}
PSRAM=${3:-166}
FLASH=${4:-88}
USB_HID=${USB_HID:-0}

if [ "$USB_HID" = "1" ]; then
    USB_HID_FLAG=ON
else
    USB_HID_FLAG=OFF
fi

echo "Building frank-fodder: Board=$BOARD CPU=${CPU}MHz PSRAM=${PSRAM}MHz Flash=${FLASH}MHz USB_HID=${USB_HID_FLAG}"

rm -rf ./build
mkdir build
cd build
cmake -DPICO_PLATFORM=rp2350 \
      -DBOARD_VARIANT=$BOARD \
      -DCPU_SPEED=$CPU \
      -DPSRAM_SPEED=$PSRAM \
      -DFLASH_SPEED=$FLASH \
      -DUSB_HID_ENABLED=$USB_HID_FLAG \
      ..
make -j4
