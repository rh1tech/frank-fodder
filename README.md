<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# FRANK FODDER

FRANK Fodder is the [Cannon Fodder](https://en.wikipedia.org/wiki/Cannon_Fodder) port for Raspberry Pi Pico 2 (RP2350), for the FRANK boards. Based on [Open Fodder](https://github.com/OpenFodder/openfodder) by Roman Hargrave, with the Amiga and PC data backends preserved and the SDL/scripting layers replaced by an RP2350 platform layer.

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

## Boards

One image a board, on [frank-sdk](https://github.com/rh1tech/frank-sdk). **8 MB of PSRAM is required.**

| Board | Image | Other outputs |
|-------|-------|---------------|
| FRANK M2 / Murmulator 2.0, FRANK PGA rev A | `m2_frank-fodder` | VGA (HSTX or PIO), composite |
| FRANK M1 / Murmulator 1.x | `m1_frank-fodder` | VGA (PIO) |
| NA, NB, FZ, FN, Z0, AF, OL | `<board>_frank-fodder` | |
| OP | `op_frank-fodder` | VGA (HSTX or PIO) |
| FRANK PGA rev B (PB) | `pb_frank-fodder` | VGA (HSTX or PIO), one-pin composite |

The M2 and the Z0 with HDMI have been run; the other images build, but nobody has tried them yet.

## Features

- Cannon Fodder's Amiga and PC data, with the magazine demos and Cannon Fodder Plus, on the OpenFodder engine
- 60 pictures a second in a level, at 378 MHz too: the game still ticks at its own 50 Hz, and the camera, the soldiers and the pointer move smoothly in between (it can be switched back to the Amiga's steps)
- The Amiga's sound (Paula) over I2S, HDMI, PWM or the board's DAC, whichever it has
- Mouse, keyboard and gamepads: PS/2 and USB, NES/SNES pads
- F12: settings for the picture, the sound, the controls, the game and the clocks, in 640x480
- A CRT look: scan lines or an aperture grille
- HDMI works on DVI monitors as well: it is plain DVI unless the sound goes over HDMI

## The SD card

FAT32 or exFAT, with the game's folder at `/fodder`:

```
/fodder/Data/Amiga_CD/      the Amiga CD32 or Amiga files
/fodder/Data/Dos_CD/        the PC CD's files
/fodder/Data/Plus/ ...      the demos, each in its own folder
/fodder/Campaigns/          custom campaigns
/fodder/Saves/              saved games
```

`sdcard/fodder.zip` has the empty folders and Open Fodder's campaign files. No game data is included: copy it from your own Cannon Fodder. The demos of the time come with [Open Fodder](https://github.com/OpenFodder/openfodder). If the data chosen in the settings is missing, the other kind is used.

## Controls

| | Mouse and keyboard | Gamepad |
|---|---|---|
| Walk there, choose | left button | A |
| Fire | right button | B |
| Throw a grenade, fire a rocket | left button while firing | A while B is held |
| Grenades or rockets | Space | Y |
| Next squad | 1, 2, 3 | L |
| Pause | P | Start |
| The map | M | Select |
| Give the mission up | Esc | |
| Menu and settings | F12 | Home |

The left stick or the D-pad moves the pointer. The buttons can be changed in the settings.

The disks at the top of the recruits' hill save and load. A save starts with a ready name, so a gamepad is enough; typing replaces it.

## Settings

F12, stored in `/frank-fodder.ini`.

The board starts at safe clocks (504 / 66 / 66 MHz: CPU, PSRAM, flash; not 378, which many TVs take no HDMI from) and changes to those of the settings: 504 MHz and the board's own memory speeds. If it does not come up with them, it goes back to the safe ones by itself. Del held at power-on brings back DVI, the board's own sound output and the default clocks. Composite and the HDMI of M1 and Z0 run at a fixed clock.

## Building

Pico SDK 2.2 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU toolchain, CMake, Ninja.

```bash
git clone --recursive https://github.com/rh1tech/frank-fodder.git
cd frank-fodder
./build.sh M2          # build-fw/m2/m2_fodder_hdmi.uf2: the native USB port takes keyboard, mouse and pads
./build.sh M2 usb      # a development build: the console on the USB port ("~C help~")
./flash.sh             # the development build: ~BOOT~ over the console, then picotool
./release.sh 2.00      # every board's image into release/
```

Other outputs: `./build.sh M2 -DFRANK_VIDEO_OUT=vga` (`composite`; `cvbs` on PB).

The engine's changes for the board are inside `#ifdef OPENFODDER_RP2350`, the platform in `src/fw/`, the menus in `src/ui/`. `tools/host_render.sh` draws the menus on the desktop; `tools/mklogo.py` draws the logo.

## License

Copyright (c) 2026 Mikhail Matveev <<xtreme@rh1.tech>>

frank-fodder's RP2350 platform layer and integration code added by Mikhail Matveev are licensed under the GNU General Public License v3.0 — see [LICENSE](LICENSE) for details.

frank-fodder is built on top of [Open Fodder](https://github.com/OpenFodder/openfodder), which is itself licensed under GPL-3.0-or-later, with several supporting files under LGPL, BSD, MIT, and Zlib licenses (see `COPYING.LGPLv2.1.txt`, `COPYING.BSD.txt`, `COPYING.MIT.txt`, `COPYING.ZLIB.txt`). Combining GPL-3 with these permissive licenses is allowed; the resulting binary is GPL-3 covered.

> **Note:** Cannon Fodder data files are **not** included or redistributed. You must own a copy of the original game (Amiga or PC) and copy your own data files onto the SD card.

## Acknowledgments

This project builds on a long chain of open-source work. frank-fodder is the RP2350 platform port; the game engine, data backends, and most of the heavy lifting come from upstream projects.

| Project | Author(s) | License | Used For |
|---------|-----------|---------|----------|
| [Open Fodder](https://github.com/OpenFodder/openfodder) | Roman Hargrave and Open Fodder contributors | GPL-3.0 | Cannon Fodder game engine, Amiga + PC data backends, scripting, sprites, maps |
| Cannon Fodder | Sensible Software / Virgin Interactive | © 1993 | Original game design and assets (data files **not** redistributed) |
| [frank-sdk](https://github.com/rh1tech/frank-sdk) | Mikhail Matveev | MIT | Video, sound, SD card, input and boards |
| [Inter](https://github.com/rsms/inter) | The Inter Project Authors | OFL-1.1 | The menus' font |
| [FatFS](http://elm-chan.org/fsw/ff/) | ChaN | Custom permissive | FAT32 filesystem for SD card |
| [TinyUSB](https://github.com/hathach/tinyusb) | Ha Thach | MIT | USB host and device |
| [MicroPather](http://www.grinninglizard.com/MicroPather/) | Lee Thomason | Zlib-style | Pathfinding (used by Open Fodder) |
| [SimplexNoise](https://github.com/SRombauts/SimplexNoise) | Sébastien Rombauts | MIT | Procedural map generation (Open Fodder) |
| [TinyXML2](https://github.com/leethomason/tinyxml2) (in Open Fodder) | Lee Thomason | Zlib-style | XML parsing (Open Fodder) |
| [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) | Raspberry Pi Foundation | BSD-3-Clause | Hardware abstraction layer |

Special thanks to:

- **Roman Hargrave** and the **Open Fodder team** for keeping Cannon Fodder alive on modern systems and for the clean separation of Amiga/PC data backends that made this port possible.
- **Sensible Software** for the original Cannon Fodder.
- **DnCraptor** for the pico-spec project, whose HDMI driver carried version 1.00.
- **shuichitakano** for the original pico-infones port that inspired the Pico-side audio and gamepad approaches across the rh1tech projects.
- **ChaN** for FatFS, which is the lifeblood of every SD-card-using Pico project.
- **Elehobica** for the SD card driver of version 1.00.
- The **Murmulator community** for hardware designs, pinouts, and testing.
- The **Raspberry Pi Foundation** for the RP2350 and Pico SDK.

## Author

Mikhail Matveev <<xtreme@rh1.tech>>

[https://rh1.tech](https://rh1.tech) | [GitHub](https://github.com/rh1tech/frank-fodder)
