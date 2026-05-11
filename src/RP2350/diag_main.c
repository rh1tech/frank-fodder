/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

/*
 * Minimal RP2350 diagnostic firmware.
 *
 * This target deliberately excludes the C++ game and the custom PSRAM linker
 * script so USB serial can prove that the board reaches main(). It then tests
 * PSRAM and starts the HDMI driver with a simple 8-bit test pattern.
 */

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/structs/qmi.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Match the game build's flash timings for 504 MHz so flash XIP is reliable.
#define FLASH_MAX_FREQ_MHZ 66

static void __no_inline_not_in_flash_func(set_flash_timings)(int cpu_mhz) {
    const int clock_hz = cpu_mhz * 1000000;
    const int max_flash_freq = FLASH_MAX_FREQ_MHZ * 1000000;
    int divisor = (clock_hz + max_flash_freq - (max_flash_freq >> 4) - 1) / max_flash_freq;
    if (divisor == 1 && clock_hz >= 166000000) divisor = 2;
    int rxdelay = divisor;
    if (clock_hz / divisor > 100000000 && clock_hz >= 166000000) rxdelay += 1;
    qmi_hw->m[0].timing = 0x60007000 |
                          rxdelay << QMI_M0_TIMING_RXDELAY_LSB |
                          divisor << QMI_M0_TIMING_CLKDIV_LSB;
}

#include "board_config.h"
#include "HDMI.h"
#include "psram_init.h"

#define PSRAM_BASE ((volatile uint32_t *)0x11000000u)
#define HDMI_WIDTH 320
#define HDMI_HEIGHT 240

// HDMI driver owns the framebuffer (see drivers/HDMI.c). We obtain its
// address via graphics_get_buffer() after graphics_init().
static uint8_t *hdmi_frame = NULL;

static void wait_for_usb(void) {
    printf("Waiting for USB");
    for (int i = 0; i < 100; i++) {
        sleep_ms(100);
        printf(".");
    }
    printf("\n");
}

static bool psram_probe(void) {
    static const uint32_t patterns[] = {
        0x00000000u,
        0xffffffffu,
        0x55aa55aau,
        0xaa55aa55u,
        0x12345678u,
        0x87654321u,
    };

    uint32_t saved[sizeof(patterns) / sizeof(patterns[0])];
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        saved[i] = PSRAM_BASE[i];
        PSRAM_BASE[i] = patterns[i];
    }

    bool ok = true;
    for (size_t i = 0; i < sizeof(patterns) / sizeof(patterns[0]); i++) {
        if (PSRAM_BASE[i] != patterns[i]) {
            printf("PSRAM mismatch at +%u: got 0x%08lx expected 0x%08lx\n",
                   (unsigned)(i * sizeof(uint32_t)),
                   (unsigned long)PSRAM_BASE[i],
                   (unsigned long)patterns[i]);
            ok = false;
        }
        PSRAM_BASE[i] = saved[i];
    }

    return ok;
}

static void fill_test_pattern(uint8_t offset) {
    if (!hdmi_frame) return;
    // Per-row solid color stripe: every row uses one palette index. Easy
    // to detect a "jumped row" artifact — the colors should advance
    // smoothly down the screen. Bottom 3 rows are pinned to a unique
    // sentinel color so the user can see if they ever drift.
    for (int y = 0; y < HDMI_HEIGHT; y++) {
        uint8_t color = (uint8_t)(((y >> 2) + offset) & 0x0f);
        // Pin bottom 3 rows to palette index 15 (white) — the user's
        // explicit acceptance criterion: these must never move.
        if (y >= HDMI_HEIGHT - 3) color = 15;
        memset(&hdmi_frame[y * HDMI_WIDTH], color, HDMI_WIDTH);
    }
}

static void init_palette(void) {
    // Distinctive colors that DON'T match the capture card's no-signal
    // colorbar pattern (white/yellow/cyan/green/magenta/red/blue/black).
    // Use orange/teal/purple/lime tints so artifacts are unmistakable.
    static const uint32_t colors[16] = {
        0x202040, 0xff8030, 0x208080, 0x804080,  // dark-blue, orange, teal, purple
        0xa0c020, 0xc04040, 0x40a0c0, 0xc0a040,  // lime, brick, sky, gold
        0x404040, 0x808080, 0xa0a0a0, 0xc0c0c0,  // 4 grays
        0xff80c0, 0x80ff80, 0xc080ff, 0xffffa0,  // pink, mint, lavender, cream
    };

    for (int i = 0; i < 256; i++) {
        graphics_set_palette((uint8_t)i, colors[i & 0x0f]);
    }
}

int main(void) {
    // 504 MHz so the HDMI PIO clkdiv (clk_sys / 252 MHz) lands at exactly
    // 2.0, matching the production game build. Without this, the default
    // 150 MHz clock gives a fractional clkdiv < 1, no valid TMDS signal,
    // and the capture card sees its built-in no-signal colorbar pattern.
    vreg_disable_voltage_limit();
    vreg_set_voltage(VREG_VOLTAGE_1_65);
    set_flash_timings(504);
    sleep_ms(10);
    set_sys_clock_khz(504000, true);
    stdio_init_all();
    setvbuf(stdout, NULL, _IONBF, 0);

    printf("\nfrank-fodder RP2350 diagnostic boot\n");
    wait_for_usb();
    printf("System clock: %lu Hz\n", clock_get_hz(clk_sys));

    const uint psram_pin = get_psram_pin();
    printf("Initializing PSRAM on CS pin %u\n", psram_pin);
    psram_init(psram_pin);
    printf("PSRAM init returned\n");
    printf("PSRAM probe: %s\n", psram_probe() ? "PASS" : "FAIL");

    printf("Starting HDMI test pattern on base pin %d\n", HDMI_BASE_PIN);
    graphics_set_res(HDMI_WIDTH, HDMI_HEIGHT);
    graphics_init(g_out_HDMI);
    hdmi_frame = graphics_get_buffer();
    fill_test_pattern(0);
    init_palette();
    printf("HDMI initialized\n");

    uint8_t offset = 0;
    uint32_t tick = 0;
    while (true) {
        sleep_ms(50);     // ~20 Hz update — visible animation
        offset++;
        fill_test_pattern(offset);
        if ((tick++ % 20) == 0) printf("heartbeat %u\n", offset);
    }
}
