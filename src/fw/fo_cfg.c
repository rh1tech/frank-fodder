/*
 * frank-fodder — the firmware's own settings (see fo_cfg.h): plain
 * key=value lines in frank-fodder.ini at the root of the SD card.
 *
 * The clocks: the image starts at the safe ones, FRANK_CPU_MHZ (378, 504
 * where the picture takes nothing else) / 66 / 66 MHz; the settings' (504 and
 * the board's top memory speeds by default) are put to work here, before the
 * picture and the sound start, and the PSRAM is tested at them. A clock that does not work must not lock
 * the board out: while a start with them is on trial, watchdog scratch 3
 * says so and the watchdog is short; the menus coming up end the trial. A
 * start that hangs or crashes before then comes back with the mark set, and
 * they go to their safe speeds, as after a failed PSRAM test. DEL held
 * at power-on (frank-sdk: DVI) puts the sound back on the board's output and
 * the clocks back to their defaults.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "fo_cfg.h"

#include "ff.h"
#include "fo_video.h"
#include "fo_sound.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/xip_cache.h"
#include "frank/psram.h"
#include "frank/video.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INI_PATH "/frank-fodder.ini"

fo_cfg_t fo_cfg;
bool fo_clocks_reverted;

static bool guard_armed;

static const char *const audio_names[FO_AUDIO_COUNT] = {"auto", "hdmi", "speaker", "headphones", "hat"};
static const char *const crt_names[FO_CRT_COUNT] = {"off", "scanlines", "grille"};
static const char *const platform_names[2] = {"amiga", "pc"};

/* the settings: their names in the ini, their limits, their defaults; those
 * with names for their values */
static const struct { const char *name; int *var; int lo, hi, def; const char *const *names; } items[] = {
    {"cpu_mhz", &fo_cfg.cpu_mhz, 378, 504, FO_CPU_DEFAULT},
    {"psram_mhz", &fo_cfg.psram_mhz, 0, 200, 0},
    {"flash_mhz", &fo_cfg.flash_mhz, 0, 200, 0},
    {"smooth", &fo_cfg.smooth, 0, 1, 1},
    {"show_fps", &fo_cfg.show_fps, 0, 1, 0},
    {"crt", &fo_cfg.crt, 0, FO_CRT_COUNT - 1, 0, crt_names},
    {"crt_strength", &fo_cfg.crt_strength, 0, 10, 5},
    {"audio", &fo_cfg.audio, 0, FO_AUDIO_COUNT - 1, 0, audio_names},
    {"music", &fo_cfg.music, 0, 10, 10},
    {"effects", &fo_cfg.effects, 0, 10, 10},
    {"mouse_speed", &fo_cfg.mouse_speed, 1, 10, 5},
    {"mouse_swap", &fo_cfg.mouse_swap, 0, 1, 0},
    {"mouse_invert", &fo_cfg.mouse_invert, 0, 1, 1},
    {"stick_speed", &fo_cfg.stick_speed, 1, 10, 5},
    {"platform", &fo_cfg.platform, 0, 1, 0, platform_names},
    {"intro", &fo_cfg.intro, 0, 1, 1},
    {"briefing", &fo_cfg.briefing, 0, 1, 1},
    {"cheats", &fo_cfg.cheats, 0, 1, 0},
    {"welcome", &fo_cfg.welcome, 0, 1, 1},
};
#define ITEMS (sizeof items / sizeof items[0])

#define BIT_OF(m) ((int8_t)__builtin_ctz(m))
const char *const fo_act_id[FO_ACTS] = {"walk", "fire", "weapon", "squad", "pause", "map", "abort"};
static const int8_t def_pad[FO_ACTS] = {BIT_OF(FRANK_PAD_SOUTH), BIT_OF(FRANK_PAD_EAST), BIT_OF(FRANK_PAD_NORTH), BIT_OF(FRANK_PAD_L1),
                                        BIT_OF(FRANK_PAD_START), BIT_OF(FRANK_PAD_SELECT), -1};

void fo_cfg_default_pad(void) {
    for (int i = 0; i < FO_ACTS; i++) fo_cfg.pad[i] = def_pad[i];
}

static void read_binding(const char *name, const char *v) {   /* "pad_fire", "5" */
    for (int i = 0; i < FO_ACTS; i++)
        if (!strcmp(name + 4, fo_act_id[i])) fo_cfg.pad[i] = atoi(v) >= 0 && atoi(v) < BIT_OF(FRANK_PAD_HOME) ? atoi(v) : -1;
}

static void load(void) {
    for (unsigned k = 0; k < ITEMS; k++) *items[k].var = items[k].def;
    fo_cfg_default_clocks();
    fo_cfg_default_pad();
    FIL f;
    if (f_open(&f, INI_PATH, FA_READ) != FR_OK) return;
    char line[96];
    while (f_gets(line, sizeof line, &f)) {
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        v[strcspn(v, "\r\n")] = 0;
        if (!strncmp(line, "pad_", 4)) {
            read_binding(line, v);
            continue;
        }
        for (unsigned k = 0; k < ITEMS; k++) {
            if (strcmp(line, items[k].name)) continue;
            int n = atoi(v);
            if (items[k].names) {
                n = items[k].def;
                for (int i = items[k].lo; i <= items[k].hi; i++)
                    if (!strcmp(v, items[k].names[i])) n = i;
            }
            *items[k].var = n < items[k].lo ? items[k].lo : n > items[k].hi ? items[k].hi : n;
        }
    }
    f_close(&f);
}

static bool write(void) {
    FIL f;
    if (f_open(&f, INI_PATH, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    for (unsigned k = 0; k < ITEMS; k++) {
        const int v = *items[k].var;
        if (items[k].names) f_printf(&f, "%s=%s\n", items[k].name, items[k].names[v]);
        else f_printf(&f, "%s=%d\n", items[k].name, v);
    }
    for (int i = 0; i < FO_ACTS; i++) f_printf(&f, "pad_%s=%d\n", fo_act_id[i], fo_cfg.pad[i]);
    return f_close(&f) == FR_OK;
}

bool fo_cfg_save(void) { return write(); }

// the memories' tops: the board file's (its tuned speeds), 133 / 66 without
int fo_cfg_psram_top(void) {
#ifdef FRANK_BOARD_PSRAM_MHZ
    return FRANK_BOARD_PSRAM_MHZ;
#else
    return 133;
#endif
}
int fo_cfg_flash_top(void) {
#ifdef FRANK_BOARD_FLASH_MHZ
    return FRANK_BOARD_FLASH_MHZ;
#else
    return 66;
#endif
}

/* PIO HDMI takes 504 only; anything else 378 or 504 */
int fo_cfg_fit_cpu(int mhz) {
#if FODDER_CPU_FIXED
    (void)mhz;
    return FRANK_CPU_MHZ;
#else
    return mhz < 441 ? 378 : 504;
#endif
}

void fo_cfg_default_clocks(void) {
    fo_cfg.cpu_mhz = fo_cfg_fit_cpu(FO_CPU_DEFAULT);
    fo_cfg.psram_mhz = fo_cfg_psram_top();   // the game lives there: every MHz counts
    fo_cfg.flash_mhz = fo_cfg_flash_top();
}

static void safe_clocks(void) {
    fo_cfg.cpu_mhz = fo_cfg_fit_cpu(378);
    fo_cfg.psram_mhz = fo_cfg.flash_mhz = FO_MEM_SAFE;
}

// frank-sdk sets voltage, flash timing and the clock in a safe order; the
// board file's flash read delay at its own clock and flash speed, the rule's
// at any other
static void set_clocks(int cpu, int psram, int flash) {
    const unsigned v = cpu >= 444 ? VREG_VOLTAGE_1_60 : VREG_VOLTAGE_1_50;
    int rx = -1;
#if defined(FRANK_BOARD_FLASH_RXDELAY) && defined(FRANK_BOARD_FLASH_MHZ)
    if (cpu == FRANK_BOARD_CPU_MHZ && flash >= FRANK_BOARD_FLASH_MHZ) rx = FRANK_BOARD_FLASH_RXDELAY;
#endif
    xip_cache_clean_all();   // nothing written back to the PSRAM at the new timing but new data
    if (!frank_clocks_apply((unsigned)cpu, v, (unsigned)flash, rx)) printf("clocks: %d MHz cannot be made\n", cpu);
    frank_psram_retime((unsigned)psram);
    frank_console_reclock();
}

// a pattern and its inverse over a block of the PSRAM, past the cache
#define TEST_BYTES (256u * 1024u)
static bool psram_test(void) {
    uint32_t *buf = frank_psram_malloc(TEST_BYTES);
    if (!buf) return true;   // nothing to test with
    volatile uint32_t *u = (volatile uint32_t *)((uintptr_t)buf - FRANK_PSRAM_BASE + FRANK_PSRAM_NOCACHE);
    bool ok = true;
    for (uint32_t inv = 0; inv < 2 && ok; inv++) {
        for (unsigned i = 0; i < TEST_BYTES / 4; i++) u[i] = (i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv;
        for (unsigned i = 0; i < TEST_BYTES / 4 && ok; i++) ok = u[i] == ((i * 0x9E3779B9u + 0x5A5A0F0Fu) ^ -inv);
    }
    xip_cache_invalidate_range((uintptr_t)buf - XIP_BASE, TEST_BYTES);
    free(buf);
    return ok;
}

// watchdog scratch 3 (frank-sdk keeps 0, 5 and 6): a start on trial
#define SCRATCH 3
#define TRYING 0x43460001u   // "CF"


// a restart that was asked for (the console's, picotool's by it) is no hang,
// whenever it comes (linked with --wrap)
void __real_frank_reboot_clean(bool bootsel);
void __wrap_frank_reboot_clean(bool bootsel) {
    watchdog_hw->scratch[SCRATCH] = 0;
    __real_frank_reboot_clean(bootsel);
}

// "~C audio auto|hdmi|speaker|headphones|hat~": the sound output from the
// next start, saved (the bench)
static void cmd_audio(const char *args) {
    int k = 0;
    while (k < FO_AUDIO_COUNT && strcmp(args, audio_names[k])) k++;
    if (!strcmp(args, "analog")) k = FO_AUDIO_AUTO;
    if (k == FO_AUDIO_COUNT) {
        printf("audio: %s (audio auto|hdmi|speaker|headphones|hat)\n", audio_names[fo_cfg.audio]);
        return;
    }
    fo_cfg.audio = k;
    printf("audio: %s from the next start, %s\n", audio_names[k], write() ? "saved" : "NOT saved");
}

// the bench, without a keyboard or a board that hangs: "~C dvi~" is DEL at
// power-on (frank-sdk's forced DVI); "~C hang~" restarts as a start that
// hung at the chosen clocks would
static void cmd_dvi(const char *a) {
    (void)a;
    frank_video_force_dvi();
}
static void cmd_hang(const char *a) {
    (void)a;
    printf("hang: restarting with the trial mark set\n");
    watchdog_hw->scratch[SCRATCH] = TRYING;
    __real_frank_reboot_clean(false);
}

/* "cfg NAME VALUE [save]": a setting as in the ini, now; saved with a restart */
static void cmd_cfg(const char *a) {
    char name[20], what[8] = "";
    int v;
    if (sscanf(a, "%19s %d %7s", name, &v, what) < 2) return;
    for (unsigned k = 0; k < ITEMS; k++)
        if (!strcmp(name, items[k].name)) *items[k].var = v < items[k].lo ? items[k].lo : v > items[k].hi ? items[k].hi : v;
    if (!strcmp(what, "save")) {
        write();
        frank_reboot_clean(false);
    }
    fo_cfg_apply();
}

bool fo_cfg_boot(void) {
    const uint32_t mark = watchdog_hw->scratch[SCRATCH];
    watchdog_hw->scratch[SCRATCH] = 0;
    load();
    frank_console_add("cfg", cmd_cfg, "NAME VALUE [save]: a setting of frank-fodder.ini, now; saved, with a restart");
    frank_console_add("audio", cmd_audio, "auto|hdmi|speaker|headphones|hat: the sound output from the next start (saved)");
    frank_console_add("dvi", cmd_dvi, "as DEL held at power-on: DVI, the sound and clocks to their defaults (saved)");
    frank_console_add("hang", cmd_hang, "restart as a start that hung at the chosen clocks (the bench)");
    fo_cfg.cpu_mhz = fo_cfg_fit_cpu(fo_cfg.cpu_mhz);
    if (fo_cfg.psram_mhz > fo_cfg_psram_top()) fo_cfg.psram_mhz = fo_cfg_psram_top();
    if (fo_cfg.flash_mhz > fo_cfg_flash_top()) fo_cfg.flash_mhz = fo_cfg_flash_top();
    if (mark == TRYING) {
        printf("clocks: the last start at %d / %d / %d MHz did not finish: back to %d / %d / %d\n", fo_cfg.cpu_mhz,
               fo_cfg.psram_mhz, fo_cfg.flash_mhz, fo_cfg_fit_cpu(378), FO_MEM_SAFE, FO_MEM_SAFE);
        safe_clocks();
        fo_clocks_reverted = true;
        write();
    }
    watchdog_hw->scratch[SCRATCH] = TRYING;   // a hang from here: the safe clocks next time
    frank_watchdog_start(8000);
    guard_armed = true;
    set_clocks(fo_cfg.cpu_mhz, fo_cfg.psram_mhz, fo_cfg.flash_mhz);
    if (!psram_test()) {
        printf("clocks: the PSRAM failed its test at %d MHz: back to %d / %d / %d\n", fo_cfg.psram_mhz,
               fo_cfg_fit_cpu(378), FO_MEM_SAFE, FO_MEM_SAFE);
        set_clocks(fo_cfg_fit_cpu(378), FO_MEM_SAFE, FO_MEM_SAFE);
        safe_clocks();
        fo_clocks_reverted = true;
        write();
    }
    printf("clocks: %lu / %d / %d MHz (CPU / PSRAM / flash at most)\n", (unsigned long)(clock_get_hz(clk_sys) / 1000000),
           fo_cfg.psram_mhz, fo_cfg.flash_mhz);
    return true;   // the SD card's SPI clock moved: mount it again
}

// DEL held at power-on (frank-sdk forced DVI): the sound on the board's
// output and the clocks at their defaults from the next start, saved, so the
// next boots start in DVI too
void fo_cfg_dvi_check(void) {
    static bool done;
    if (done || !frank_video_dvi_forced()) return;
    done = true;
    fo_cfg.audio = FO_AUDIO_AUTO;
    fo_cfg_default_clocks();
    printf("DEL at power-on: DVI, the sound on the board's output, the clocks %d / %d / %d MHz: %s\n", fo_cfg.cpu_mhz,
           fo_cfg.psram_mhz, fo_cfg.flash_mhz, write() ? "saved" : "NOT saved");
}

void fo_cfg_boot_ok(void) {
    frank_boot_ok();  // frank-sdk's boot guard: this boot counts as good
    if (!guard_armed) return;
    guard_armed = false;
    watchdog_hw->scratch[SCRATCH] = 0;   // the clocks work
    frank_watchdog_start(16000);  // the platform's period again
}

void fo_cfg_apply(void) {
    static const uint8_t mode[FO_CRT_COUNT] = {FRANK_CRT_OFF, FRANK_CRT_SCANLINES, FRANK_CRT_GRILLE};
    fo_video_set_crt(mode[fo_cfg.crt], fo_cfg.crt_strength);
    fo_video_show_fps = fo_cfg.show_fps;
    fo_sound_volumes(fo_cfg.music, fo_cfg.effects);
}
