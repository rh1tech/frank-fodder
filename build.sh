#!/bin/bash
# build.sh - Build frank-fodder for RP2350
# Usage: ./build.sh [M1|M2] [CPU_MHz]
# Defaults: M2, 504 MHz CPU, 100 MHz PSRAM, 66 MHz Flash

BOARD=${1:-M2}
CPU=${2:-504}

echo "Building frank-fodder: Board=$BOARD CPU=${CPU}MHz PSRAM=100MHz Flash=66MHz"

rm -rf ./build
mkdir build
cd build
cmake -DPICO_PLATFORM=rp2350 \
      -DBOARD_VARIANT=$BOARD \
      -DCPU_SPEED=$CPU \
      -DPSRAM_SPEED=100 \
      -DFLASH_SPEED=66 \
      -DUSB_HID_ENABLED=OFF \
      ..
make -j4
