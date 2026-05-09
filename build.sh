#!/bin/bash
# build.sh - Build frank-fodder for RP2350
# Usage: ./build.sh [M1|M2] [CPU_MHz] [PSRAM_MHz] [FLASH_MHz]
# Defaults: M2, 504 MHz CPU, 166 MHz PSRAM, 88 MHz Flash
#
# Lower PSRAM/Flash values (e.g. 100/66) trade ~40% rendering speed
# for safer timing margin on noisy boards. Default speeds match the
# CMakeLists baseline and give the full ~45 fps in the campaign menu.

BOARD=${1:-M2}
CPU=${2:-504}
PSRAM=${3:-166}
FLASH=${4:-88}

echo "Building frank-fodder: Board=$BOARD CPU=${CPU}MHz PSRAM=${PSRAM}MHz Flash=${FLASH}MHz"

rm -rf ./build
mkdir build
cd build
cmake -DPICO_PLATFORM=rp2350 \
      -DBOARD_VARIANT=$BOARD \
      -DCPU_SPEED=$CPU \
      -DPSRAM_SPEED=$PSRAM \
      -DFLASH_SPEED=$FLASH \
      -DUSB_HID_ENABLED=OFF \
      ..
make -j4
