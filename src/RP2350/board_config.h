/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include "hardware/structs/sysinfo.h"
#include "hardware/vreg.h"

/*
 * Board Configuration Variants:
 *
 * BOARD_M1 - M1 GPIO layout
 * BOARD_M2 - M2 GPIO layout (default)
 *
 * PSRAM pin is auto-detected based on chip package:
 *   RP2350B: GPIO47 (for both M1 and M2)
 *   RP2350A: GPIO19 (M1) or GPIO8 (M2)
 *
 * M1 GPIO Layout:
 *   HDMI: base=6 (CLK N/P, D0-D2 N/P)
 *   SD:   SCK=2, MOSI=3, MISO=4, CS=5
 *   PS/2: CLK=0, DATA=1
 *   I2S:  DATA=26, CLK=27
 *
 * M2 GPIO Layout:
 *   HDMI: base=12 (CLK N/P, D0-D2 N/P)
 *   SD:   SCK=6, MOSI=7, MISO=4, CS=5
 *   PS/2: CLK=2, DATA=3
 *   I2S:  DATA=9, CLK=10
 *
 * CPU/PSRAM Speed (set via CMake -DCPU_SPEED=xxx -DPSRAM_SPEED=xxx):
 *   252 MHz - no overclock
 *   378 MHz - medium overclock
 *   504 MHz - high overclock (frank-fodder default)
 */

#if !defined(BOARD_M1) && !defined(BOARD_M2)
#define BOARD_M2
#endif

//=============================================================================
// CPU/PSRAM Speed Defaults
//=============================================================================
#ifndef CPU_CLOCK_MHZ
#define CPU_CLOCK_MHZ 504
#endif

#ifndef CPU_VOLTAGE
#define CPU_VOLTAGE VREG_VOLTAGE_1_65
#endif

#ifndef PSRAM_MAX_FREQ_MHZ
#define PSRAM_MAX_FREQ_MHZ 100
#endif

//=============================================================================
// PSRAM Pin Auto-Detection
//=============================================================================

#ifdef BOARD_M1
#define PSRAM_PIN_RP2350A 19
#else
#define PSRAM_PIN_RP2350A 8
#endif

#define PSRAM_PIN_RP2350B 47

static inline uint get_psram_pin(void) {
    uint32_t package_sel = *((io_ro_32*)(SYSINFO_BASE + SYSINFO_PACKAGE_SEL_OFFSET));
    if (package_sel & 1) {
        return PSRAM_PIN_RP2350A;
    } else {
        return PSRAM_PIN_RP2350B;
    }
}

//=============================================================================
// M1 Layout
//=============================================================================
#ifdef BOARD_M1

#ifndef HDMI_BASE_PIN
#define HDMI_BASE_PIN 6
#endif

#define SDCARD_PIN_SPI0_SCK  2
#define SDCARD_PIN_SPI0_MOSI 3
#define SDCARD_PIN_SPI0_MISO 4
#define SDCARD_PIN_SPI0_CS   5

#ifndef PS2_CLK_PIN
#define PS2_CLK_PIN 0
#endif
#ifndef PS2_DATA_PIN
#define PS2_DATA_PIN 1
#endif

/* M1 has a second PS/2 connector for the mouse on its own pin pair so
 * the mouse and keyboard can run on independent PIOs without sharing
 * pins with anything else. Matches murmsnes M1 layout. */
#ifndef PS2_MOUSE_CLK
#define PS2_MOUSE_CLK  17
#endif
#ifndef PS2_MOUSE_DATA
#define PS2_MOUSE_DATA 18
#endif

#ifndef PICO_AUDIO_I2S_DATA_PIN
#define PICO_AUDIO_I2S_DATA_PIN       26
#endif
#ifndef PICO_AUDIO_I2S_CLOCK_PIN_BASE
#define PICO_AUDIO_I2S_CLOCK_PIN_BASE 27
#endif

#endif /* BOARD_M1 */

//=============================================================================
// M2 Layout
//=============================================================================
#ifdef BOARD_M2

#ifndef HDMI_BASE_PIN
#define HDMI_BASE_PIN 12
#endif

#define SDCARD_PIN_SPI0_SCK  6
#define SDCARD_PIN_SPI0_MOSI 7
#define SDCARD_PIN_SPI0_MISO 4
#define SDCARD_PIN_SPI0_CS   5

#ifndef PS2_CLK_PIN
#define PS2_CLK_PIN 2
#endif
#ifndef PS2_DATA_PIN
#define PS2_DATA_PIN 3
#endif

/* M2 has a second PS/2 connector for the mouse on GPIO0/1 so the mouse
 * and keyboard each get their own PIO and pin pair. Matches murmsnes M2. */
#ifndef PS2_MOUSE_CLK
#define PS2_MOUSE_CLK  0
#endif
#ifndef PS2_MOUSE_DATA
#define PS2_MOUSE_DATA 1
#endif

#ifndef PICO_AUDIO_I2S_DATA_PIN
#define PICO_AUDIO_I2S_DATA_PIN       9
#endif
#ifndef PICO_AUDIO_I2S_CLOCK_PIN_BASE
#define PICO_AUDIO_I2S_CLOCK_PIN_BASE 10
#endif

#endif /* BOARD_M2 */

/* Aliases expected by ps2kbd_wrapper.c */
#ifndef PS2_PIN_CLK
#define PS2_PIN_CLK    PS2_CLK_PIN
#endif

#endif /* BOARD_CONFIG_H */
