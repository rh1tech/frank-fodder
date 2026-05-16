# FRANK FODDER

Official page: **[frank.rh1.tech](https://frank.rh1.tech/)** — hub for all FRANK boards and firmware.

FRANK Fodder is the [Cannon Fodder](https://en.wikipedia.org/wiki/Cannon_Fodder) port for Raspberry Pi Pico 2 (RP2350) — runs on FRANK boards with HDMI output, SD card asset loading, PS/2 keyboard + mouse, and optional USB HID host. Based on [Open Fodder](https://github.com/OpenFodder/openfodder) by Roman Hargrave, with the Amiga and PC data backends preserved and the SDL/scripting layers replaced by an RP2350 platform layer.

This game is not in any way endorsed by the ROYAL BRITISH LEGION :-D

## Screenshots

<p align="center">
  <img src="screenshots/screen1.png" width="45%" alt="FRANK Fodder screen 1" />
  <img src="screenshots/screen2.png" width="45%" alt="FRANK Fodder screen 2" />
</p>
<p align="center">
  <img src="screenshots/screen3.png" width="45%" alt="FRANK Fodder screen 3" />
  <img src="screenshots/screen4.png" width="45%" alt="FRANK Fodder screen 4" />
</p>
<p align="center">
  <img src="screenshots/screen5.png" width="45%" alt="FRANK Fodder screen 5" />
  <img src="screenshots/screen6.png" width="45%" alt="FRANK Fodder screen 6" />
</p>
<p align="center">
  <img src="screenshots/screen7.png" width="45%" alt="FRANK Fodder screen 7" />
  <img src="screenshots/screen8.png" width="45%" alt="FRANK Fodder screen 8" />
</p>

## Supported Platforms

frank-fodder supports two RP2350 hardware variants. Pin assignments are selected at build time via `BOARD_VARIANT=M1|M2`.

| Platform | Board | Video | Audio |
|----------|-------|-------|-------|
| **M2** | [FRANK](https://rh1.tech/projects/frank?area=about) / [Murmulator 2.0](https://murmulator.ru) | HDMI (PIO) | I2S |
| **M1** | Murmulator 1.x | HDMI (PIO) | I2S |

The default build target is **M2**. Both layouts share the same firmware binary structure; only the pin map differs.

## Features

- Cannon Fodder: Amiga and PC versions, including The Mission Selector, briefings, MPEG cutscenes, and Hill Street Blues theme (Amiga module)
- Per-frame software rendering at 320×240 with palette translation, scaled to HDMI 640×480
- Full Amiga PAULA / RJP1 sound emulation through the I2S DAC or PWM speaker
- 8 MB QSPI PSRAM for ROM data, sprite caches, map state, and dynamic allocations (the game heap, including all `new`/`malloc`, is wrapped onto PSRAM)
- SD card data loading for Amiga and PC datafiles (FAT32)
- PS/2 keyboard and PS/2 mouse on independent PIO state machines (always on)
- USB HID host support (keyboard + mouse)
- Settings menu with options menu, briefing, debugger, and copy-protection bypass for development

## Hardware Requirements

- **Raspberry Pi Pico 2** (RP2350) or compatible board
- **8 MB QSPI PSRAM** (mandatory — the game does not fit in the 520 KB SRAM)
- **HDMI connector** (driven via 270 Ω resistors directly from the GPIO; no encoder needed)
- **SD card module** (SPI mode)
- **PS/2 keyboard** (mandatory unless USB HID host is enabled)
- **PS/2 mouse** (recommended — Cannon Fodder is a mouse-driven game)
- **I2S DAC module** (e.g. TDA1387, PCM5102) for clean audio output, or PWM speaker for cheaper builds

> **Note:** When `USB_HID=1` is set, the native USB port is used as a USB HID host for keyboard and mouse. USB serial console (CDC) is disabled in this mode; use UART for debug output. PS/2 stays enabled either way.

### PSRAM

frank-fodder requires 8 MB PSRAM. Without PSRAM, the game cannot allocate its heap, sprite caches, or map state. You can obtain PSRAM-equipped hardware in several ways:

1. **Solder a PSRAM chip** on top of the Flash chip on a Pico 2 clone (SOP-8 flash chips are only available on clones, not the original Pico 2).
2. **Build a [Nyx 2](https://rh1.tech/projects/nyx?area=nyx2)** – a DIY RP2350 board with integrated PSRAM.
3. **Purchase a [Pimoroni Pico Plus 2](https://shop.pimoroni.com/products/pimoroni-pico-plus-2?variant=42092668289107)** – a ready-made Pico 2 with 8 MB PSRAM.

## Pin Assignments (M1 / M2)

> The PSRAM CS pin is auto-detected from the RP2350 chip package at boot:
> - **RP2350B**: GPIO 47 (M1 and M2)
> - **RP2350A**: GPIO 19 (M1) or GPIO 8 (M2)

| Function | Signal      | M1 GPIO | M2 GPIO |
|----------|-------------|:-------:|:-------:|
| HDMI     | CLK−        | 6       | 12      |
| HDMI     | CLK+        | 7       | 13      |
| HDMI     | D0−         | 8       | 14      |
| HDMI     | D0+         | 9       | 15      |
| HDMI     | D1−         | 10      | 16      |
| HDMI     | D1+         | 11      | 17      |
| HDMI     | D2−         | 12      | 18      |
| HDMI     | D2+         | 13      | 19      |
| SD Card  | CLK         | 2       | 6       |
| SD Card  | MOSI        | 3       | 7       |
| SD Card  | MISO        | 4       | 4       |
| SD Card  | CS          | 5       | 5       |
| PS/2 Keyboard | CLK    | 0       | 2       |
| PS/2 Keyboard | DATA   | 1       | 3       |
| PS/2 Mouse | CLK       | 17      | 0       |
| PS/2 Mouse | DATA      | 18      | 1       |
| I2S Audio | DATA       | 26      | 9       |
| I2S Audio | BCLK/LRCLK | 27      | 10      |

> **HDMI** pins are driven directly through 270 Ω series resistors. No HDMI encoder is needed.
> **PS/2** mouse and keyboard each get their own PIO and pin pair on both variants.

## How to Use

### SD Card Setup

1. Format an SD card as **FAT32**.
2. Copy the Cannon Fodder data files to the SD card ("fodder" directory). The build expects the same folder layout as upstream Open Fodder: place the assets in the matching directories.
3. Insert the SD card and power on the device.

### Welcome Screen

On boot, frank-fodder shows a cold-boot welcome screen with the Open Fodder palette artwork (mountains, palms, helicopters). Press a key on the keyboard or click to continue.

If no SD card is detected, an error message is shown.

### Controls

Cannon Fodder is a mouse-driven game; the keyboard is used for menus, save/load, and shortcuts.

| Action | Keyboard | Mouse |
|--------|----------|-------|
| Move squad / cursor | Arrow keys | Move |
| Select / Fire | Space / Enter | Left button |
| Throw grenade / Use vehicle | — | Right button |
| Open settings / pause | F12 / ESC | — |
| Save / Load | F5 / F7 | — |

The save/load screen accepts text input with cursor positioning, key repeat debouncing, and proper smear-free cursor rendering.

## Building

### Prerequisites

1. Install the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) (version 2.0+).
2. Set the environment variable: `export PICO_SDK_PATH=/path/to/pico-sdk`.
3. Install the ARM GCC toolchain (`arm-none-eabi-gcc`).

### Build

```bash
git clone https://github.com/rh1tech/frank-fodder.git
cd frank-fodder
./build.sh                  # Default: M2, 504/166/88 MHz, PS/2 only
./build.sh M1               # M1 layout
./build.sh M2 504 100 66    # M2 with safer PSRAM/Flash timing
USB_HID=1 ./build.sh        # Enable USB HID host (debug over UART)
```

Output: `build/frank-fodder.uf2`

### Build Options

`./build.sh [M1|M2] [CPU_MHz] [PSRAM_MHz] [FLASH_MHz]`

- **Board variant** (default `M2`): selects the GPIO map.
- **CPU speed** (default `504`): one of `252` / `378` / `504` MHz. Higher is faster but needs higher core voltage.
- **PSRAM speed** (default `166`): one of `84` / `100` / `133` / `166` MHz. Lower is more conservative for noisy boards.
- **Flash speed** (default `88`): the QSPI flash maximum frequency in MHz. Lower is more conservative.
- **`USB_HID=1`**: enable USB HID keyboard + mouse host. Disables the USB CDC stdio console; debug output is routed to UART.

> Lower PSRAM/Flash values (e.g. `100/66`) trade some rendering speed for safer timing margin on noisy boards. The default speeds give the highest frame rate, but `504/100/66` is what release builds ship with.

### Release Build

Build all release variants (M1 and M2 at 504/100/66) at once:

```bash
./release.sh         # Interactive version prompt
./release.sh 1.01    # Specify version
```

This produces two UF2 files in `release/`:

- `m2p2_frank-fodder_<version>.uf2`
- `m1p2_frank-fodder_<version>.uf2`

### Flashing

```bash
# With device in BOOTSEL mode:
./flash.sh

# Or manually:
picotool load build/frank-fodder.uf2
```

## Troubleshooting

### Crashes on the welcome screen or in-game

Lower the PSRAM and flash speeds:

```bash
./build.sh M2 504 100 66
```

PSRAM at 166 MHz is right at the edge of the SPI margin; a small drop to 100 MHz is usually enough on imperfect boards.

### Save/load text input behaves strangely

Removed in recent commits — make sure you're on the latest firmware. The save/load screen now uses key repeat debouncing and proper cursor smear suppression.

### No mouse on M1

M1 routes the second PS/2 connector (mouse) to GPIO 17/18. Make sure the wiring matches the table above. M2 routes the mouse to GPIO 0/1.

## License

Copyright (c) 2026 Mikhail Matveev <<xtreme@rh1.tech>>

frank-fodder's RP2350 platform layer, drivers, and integration code added by Mikhail Matveev are licensed under the GNU General Public License v3.0 — see [LICENSE](LICENSE) for details.

frank-fodder is built on top of [Open Fodder](https://github.com/OpenFodder/openfodder), which is itself licensed under GPL-3.0-or-later, with several supporting files under LGPL, BSD, MIT, and Zlib licenses (see `COPYING.LGPLv2.1.txt`, `COPYING.BSD.txt`, `COPYING.MIT.txt`, `COPYING.ZLIB.txt`). Combining GPL-3 with these permissive licenses is allowed; the resulting binary is GPL-3 covered.

> **Note:** Cannon Fodder data files are **not** included or redistributed. You must own a copy of the original game (Amiga or PC) and copy your own data files onto the SD card.

## Acknowledgments

This project builds on a long chain of open-source work. frank-fodder is the RP2350 platform port; the game engine, data backends, and most of the heavy lifting come from upstream projects.

| Project | Author(s) | License | Used For |
|---------|-----------|---------|----------|
| [Open Fodder](https://github.com/OpenFodder/openfodder) | Roman Hargrave and Open Fodder contributors | GPL-3.0 | Cannon Fodder game engine, Amiga + PC data backends, scripting, sprites, maps |
| Cannon Fodder | Sensible Software / Virgin Interactive | © 1993 | Original game design and assets (data files **not** redistributed) |
| [pico-spec](https://github.com/DnCraptor/pico-spec) | DnCraptor | GPL-3.0 | PIO HDMI driver foundation |
| [FatFS](http://elm-chan.org/fsw/ff/) | ChaN | Custom permissive | FAT32 filesystem for SD card |
| [pico_fatfs_test](https://github.com/elehobica/pico_fatfs_test) | Elehobica | BSD-2-Clause | SD card PIO-SPI driver |
| [TinyUSB](https://github.com/hathach/tinyusb) | Ha Thach | MIT | USB HID host driver (when `USB_HID=1`) |
| [dlmalloc](http://gee.cs.oswego.edu/dl/html/malloc.html) | Doug Lea | CC0 / Public Domain | PSRAM-backed heap allocator |
| [MicroPather](http://www.grinninglizard.com/MicroPather/) | Lee Thomason | Zlib-style | Pathfinding (used by Open Fodder) |
| [SimplexNoise](https://github.com/SRombauts/SimplexNoise) | Sébastien Rombauts | MIT | Procedural map generation (Open Fodder) |
| [TinyXML2](https://github.com/leethomason/tinyxml2) (in Open Fodder) | Lee Thomason | Zlib-style | XML parsing (Open Fodder) |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) | Raspberry Pi Foundation | BSD-3-Clause | Hardware abstraction layer |

Special thanks to:

- **Roman Hargrave** and the **Open Fodder team** for keeping Cannon Fodder alive on modern systems and for the clean separation of Amiga/PC data backends that made this port possible.
- **Sensible Software** for the original Cannon Fodder.
- **DnCraptor** for the pico-spec project — the PIO HDMI driver patterns used here trace back to that work.
- **shuichitakano** for the original pico-infones port that inspired the Pico-side audio and gamepad approaches across the rh1tech projects.
- **ChaN** for FatFS, which is the lifeblood of every SD-card-using Pico project.
- **Elehobica** for the PIO-SPI SD card driver.
- The **Murmulator community** for hardware designs, pinouts, and testing.
- The **Raspberry Pi Foundation** for the RP2350 and Pico SDK.

## Author

Mikhail Matveev <<xtreme@rh1.tech>>

[https://rh1.tech](https://rh1.tech) | [GitHub](https://github.com/rh1tech/frank-fodder)
