/*
 * frank-fodder — the menus in the firmware's flow (see fo_ui.h), and the
 * settings they show.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fo_ui.h"

#include <stdio.h>
#include <string.h>

#include "fo_video.h"
#include "frank/audio.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "fo_cfg.h"
#include "fo_input.h"
#include "fo_mem.h"
#include "fo_sound.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "pico/stdlib.h"
#include "ui/ingame.h"
#include "ui/page.h"
#include "ui/settings_ui.h"
#include "ui/ui_core.h"
#include "ui/welcome.h"

#define BOARD FRANK_BOARD_ID
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ---- the firmware's own settings ---- */

#define APPLIED(name) \
    static int get_##name(void) { return fo_cfg.name; } \
    static void set_##name(int v) { fo_cfg.name = v; fo_cfg_apply(); }
APPLIED(show_fps)
APPLIED(crt)
APPLIED(crt_strength)
APPLIED(music)
APPLIED(effects)
static bool crt_there(void) { return fo_video_crt_available(); }

static const int cpu_mhz[] = {378, 504};
static int get_cpu(void) { return fo_cfg.cpu_mhz >= 504; }
static void set_cpu(int v) { fo_cfg.cpu_mhz = cpu_mhz[v]; }
static bool cpu_free(void) { return !FODDER_CPU_FIXED; }
static const int mem_mhz[] = {66, 84, 100, 126, 168};
static int index_of(const int *a, int n, int v) {
    for (int i = 0; i < n; i++)
        if (a[i] == v) return i;
    return n - 1;
}
static int get_psram(void) { return index_of(mem_mhz, 5, fo_cfg.psram_mhz); }
static void set_psram(int v) { fo_cfg.psram_mhz = mem_mhz[v]; }
static bool psram_ok(int v) { return mem_mhz[v] <= fo_cfg_psram_top(); }
static int get_flash(void) { return index_of(mem_mhz, 5, fo_cfg.flash_mhz); }
static void set_flash(int v) { fo_cfg.flash_mhz = mem_mhz[v]; }
static bool flash_ok(int v) { return mem_mhz[v] <= fo_cfg_flash_top(); }
static void reset_clocks(void) { fo_cfg_default_clocks(); }
static void set_audio(int v) { fo_cfg.audio = v; }
/* the outputs this board has. The HAT by its board file, not by asking the
 * bus: its I2C pins may be the PS/2 port (Z0), probed while it runs. */
static bool audio_ok(int v) {
    switch (v) {
    case FO_AUDIO_AUTO: return true;
    case FO_AUDIO_HDMI: return frank_audio_available(FRANK_AUDIO_HDMI);
    case FO_AUDIO_SPEAKER: return frank_audio_available(FRANK_AUDIO_SPEAKER);
    case FO_AUDIO_HEADPHONES: return frank_audio_available(FRANK_AUDIO_HEADPHONES);
#ifdef FRANK_HAS_AUDIO_HAT
    case FO_AUDIO_HAT: return true;
#endif
    default: return false;
    }
}
/* an output this board has not (the card's ini written by another) shows as AUTO, which is what plays; the ini
 * keeps it until another is chosen */
static int get_audio(void) { return audio_ok(fo_cfg.audio) ? fo_cfg.audio : FO_AUDIO_AUTO; }
static const char *version_text(void) {
    static char buf[48];
    snprintf(buf, sizeof buf, "v%s  \xC2\xB7  %s", FRANK_VERSION, BOARD);
    return buf;
}
static const char *clocks_text(void) {
    static char buf[48];
    const unsigned sys = (unsigned)(clock_get_hz(clk_sys) / 1000000);
    const unsigned m1 = (qmi_hw->m[1].timing & QMI_M1_TIMING_CLKDIV_BITS) >> QMI_M1_TIMING_CLKDIV_LSB;
    const unsigned m0 = (qmi_hw->m[0].timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB;
    snprintf(buf, sizeof buf, "%u / %u / %u MHz", sys, m1 ? sys / m1 : 0, m0 ? sys / m0 : 0);
    return buf;
}

/* ---- the items ---- */

static const char *const audio_opts[] = {"Board", "HDMI", "Speaker", "Headphones", "HAT"};
static const char *const mem_opts[] = {"66 MHz", "84 MHz", "100 MHz", "126 MHz", "168 MHz"};
static const char *const cpu_opts[] = {"378 MHz", "504 MHz"};
static const char *const crt_opts[] = {"Off", "Scan lines", "Aperture grille"};
static const char *const motion_opts[] = {"As on the Amiga", "Smooth"};
static const char *const data_opts[] = {"Amiga", "PC"};

#define CLOCK_HELP " From the next start; one that hangs comes back at the safe clocks."

static const si_item_t picture[] = {
    {"Motion", SI_RADIO, 0, 1, motion_opts, .var = &fo_cfg.smooth,
     .help = "Smooth: 60 pictures a second in a mission, everything placed between the game's own steps. Amiga: 50, moved by its steps. The game's speed is the same."},
    {"CRT look", SI_RADIO, 0, 2, crt_opts, crt_there, .get = get_crt, .set = set_crt,
     .help = "A tube monitor's look: dark lines between the picture's lines; the grille adds its red, green and blue stripes."},
    {"CRT strength", SI_INT, 0, 10, .visible = crt_there, .get = get_crt_strength, .set = set_crt_strength, .help = "How dark the lines are."},
    {"FPS counter", SI_BOOL, .get = get_show_fps, .set = set_show_fps, .help = "Pictures a second, top right."},
};

static const si_item_t sound[] = {
    {"Output", SI_RADIO, 0, 4, audio_opts, NULL, audio_ok, .get = get_audio, .set = set_audio,
     .help = "Board: its DAC, a HAT or PWM (the picture plain DVI). HDMI: in the cable. Speaker, Headphones: the "
             "board's codec. From leaving the menu. DEL held at power-on: Board."},
    {"Music", SI_INT, 0, 10, .get = get_music, .set = set_music, .help = "The music's volume. 0: none."},
    {"Effects", SI_INT, 0, 10, .get = get_effects, .set = set_effects, .help = "The shots', the explosions' and the rest's. 0: none."},
};

static void pad_default(void) { fo_cfg_default_pad(); }
#define PAD(i, label, what) {label, SI_PAD, .var = &fo_cfg.pad[i], .help = what " Enter or A, then the new button. Home, or Select and Start together: this menu."}
static const si_item_t controls[] = {
    {"Mouse speed", SI_INT, 1, 10, .var = &fo_cfg.mouse_speed, .help = "The pointer's. 5: a pixel for each of the mouse's steps."},
    {"Invert up/down", SI_BOOL, .var = &fo_cfg.mouse_invert, .help = "On: the pointer follows the hand. Off: for a mouse that goes the wrong way."},
    {"Swap buttons", SI_BOOL, .var = &fo_cfg.mouse_swap, .help = "On: the left button fires, the right one walks."},
    {"Stick speed", SI_INT, 1, 10, .var = &fo_cfg.stick_speed, .help = "The pointer's, moved by a gamepad's left stick or D-pad."},
    PAD(FO_ACT_WALK, "Pad: walk", "The left mouse button: walk there, choose."),
    PAD(FO_ACT_FIRE, "Pad: fire", "The right mouse button. Held with walk: a grenade or a rocket."),
    PAD(FO_ACT_WEAPON, "Pad: weapon", "Grenades or rockets (Space)."),
    PAD(FO_ACT_SQUAD, "Pad: next squad", "The next squad (1, 2, 3)."),
    PAD(FO_ACT_PAUSE, "Pad: pause", "The game's own pause (P)."),
    PAD(FO_ACT_MAP, "Pad: map", "The whole map (M)."),
    PAD(FO_ACT_ABORT, "Pad: abort", "Give the mission up (Esc)."),
    {"Default buttons", SI_ACTION, .run = pad_default, .help = "A, B, Y, L, Start and Select."},
};

static const si_item_t game[] = {
    {"Data", SI_RADIO, 0, 1, data_opts, .var = &fo_cfg.platform,
     .help = "Which game is played where the card has both. F1 and F2 change it at any time too. From the next start."},
    {"Opening", SI_BOOL, .var = &fo_cfg.intro, .help = "The titles before the menu. From the next start."},
    {"Briefings", SI_BOOL, .var = &fo_cfg.briefing, .help = "The helicopter and the orders before each phase. From the next start."},
    {"Cheat keys", SI_BOOL, .var = &fo_cfg.cheats, .help = "F10: the phase won. F9: the squad cannot be hurt. From the next start."},
};

static const si_item_t system_items[] = {
    {"CPU clock", SI_RADIO, 0, 1, cpu_opts, .visible = cpu_free, .get = get_cpu, .set = set_cpu,
     .help = "504 MHz by default. 378: cooler, as smooth." CLOCK_HELP},
    {"PSRAM clock", SI_RADIO, 0, 4, mem_opts, NULL, psram_ok, .get = get_psram, .set = set_psram,
     .help = "At most: the game's memory (the board's top by default)." CLOCK_HELP},
    {"Flash clock", SI_RADIO, 0, 4, mem_opts, NULL, flash_ok, .get = get_flash, .set = set_flash,
     .help = "At most: the firmware's memory (the board's top by default)." CLOCK_HELP},
    {"Default clocks", SI_ACTION, .run = reset_clocks, .help = "504 MHz and the board's own memory speeds, from the next start."},
    {"Welcome screen", SI_BOOL, .var = &fo_cfg.welcome, .help = "Shown when the board starts."},
    {"Clocks now", SI_INFO, .text = clocks_text, .help = "CPU, PSRAM and flash, as they run."},
    {"Version", SI_INFO, .text = version_text, .help = "FRANK Fodder: Cannon Fodder (the OpenFodder engine) on the RP2350. rh1.tech"},
};

static const si_cat_t cats[] = {
    {"Picture", picture, COUNT(picture), NULL},
    {"Sound", sound, COUNT(sound), NULL},
    {"Controls", controls, COUNT(controls), NULL},
    {"Game", game, COUNT(game), NULL},
    {"System", system_items, COUNT(system_items), NULL},
};

static void bind_pad(const si_item_t *it, int button) {
    if (button == __builtin_ctz(FRANK_PAD_HOME) || button < 4) return;   /* this menu; the D-pad is the pointer's */
    for (int i = 0; i < FO_ACTS; i++)
        if (fo_cfg.pad[i] == button) fo_cfg.pad[i] = *it->var;
    *it->var = button;
}

/* ---- the settings screen ---- */

static void run_settings(int first) {
    const int cpu = fo_cfg.cpu_mhz, psram = fo_cfg.psram_mhz, flash = fo_cfg.flash_mhz;
    static const settings_ui_ctx_t ctx = {
        .board = BOARD, .version = FRANK_VERSION, .cats = cats, .ncats = COUNT(cats),
        .pad_name = fo_pad_name, .bind_pad = bind_pad,
    };
    settings_ui_run(&ctx, first);
    printf("settings: %s\n", fo_cfg_save() ? "saved" : "NOT saved");
    fo_cfg_apply();
    if (fo_cfg.cpu_mhz != cpu || fo_cfg.psram_mhz != psram || fo_cfg.flash_mhz != flash) {
        printf("settings: new clocks, restarting\n");
        fo_quit(NULL);
    }
}

/* ---- before the game ---- */

void fo_ui_init(void) {
    ui_init();
    fo_inject_init();
}

/* the menus' 640x480 screen takes the game's memory */
static void screen_on(void) {
    fo_mem_game_out();
    fo_video_set_ui(true);
}
static void screen_off(void) {
    static const uint32_t black[256];
    ui_hal_palette(black);
    fo_video_wait_vsync();
    fo_video_set_ui(false);
    fo_mem_game_in();
}

static void loading_page(void) {
    theme_load_palette();
    gfx_target(ui_back);
    page_draw(BOARD, FRANK_VERSION);
    text_draw_center(&font_title, GFX_W / 2, 240, "Loading", RAMP_ACCENT);
    text_level_max(9);
    text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, "F12 in the game: menu and settings", RAMP_CHROME);
    text_level_max(15);
    gfx_target(NULL);
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_fade_in(8);
}

void fo_ui_start(const char *notice, bool welcome) {
    screen_on();
    fo_cfg_boot_ok();   /* the menus are up: the clocks work */
    if (welcome && (fo_cfg.welcome || notice)) {
        if (welcome_run(BOARD, FRANK_VERSION, clocks_text(), notice)) {
            run_settings(0);
        }
    }
    loading_page();
    sleep_ms(400);
    screen_off();
    fo_video_restore();
}

void fo_ui_error(const char *title, const char *line1, const char *line2, const char *hint, bool (*ready)(void)) {
    printf("%s: %s %s\n", title, line1, line2 ? line2 : "");
    screen_on();
    fo_cfg_boot_ok();
    theme_load_palette();
    gfx_target(ui_back);
    page_draw(BOARD, FRANK_VERSION);
    text_draw_center(&font_title, GFX_W / 2, 180, title, RAMP_ACCENT);
    text_draw_center(&font_body, GFX_W / 2, 230, line1, RAMP_TEXT);
    if (line2) text_draw_center(&font_body, GFX_W / 2, 256, line2, RAMP_TEXT);
    if (hint) text_draw_center(&font_small, GFX_W / 2, UI_FOOTER_Y + 30, hint, RAMP_CHROME);
    gfx_target(NULL);
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_fade_in(12);
    ui_input_flush();
    for (uint32_t n = 1;; n++) {
        ui_hal_wait_vblank();
        const uint32_t in = ui_input(NULL);
        if (in & ~UI_BTN_MOUSE || ui_clicked) fo_quit(NULL);
        if (ready && n % 60 == 0 && ready()) fo_quit(NULL);
    }
}

/* ---- over the game ---- */

static void ingame(void) {
    static uint8_t *shot;   /* PSRAM, kept */
    static uint8_t rgb[256][3] UI_PSRAM_BSS;
    if (!shot) shot = ui_hal_alloc(SHOT_W * SHOT_H);
    if (!shot) return;
    fo_sound_pause(true);
    memcpy(shot, fo_video_front(), SHOT_W * SHOT_H);
    memcpy(rgb, fo_video_rgb(), sizeof rgb);
    screen_on();
    const ingame_ctx_t ic = {.shot = shot, .rgb = (const uint8_t (*)[3])rgb};
    for (;;) {
        const ig_result_t r = ingame_menu(&ic);
        if (r == IG_QUIT) fo_quit(NULL);
        if (r == IG_RESUME) break;
        run_settings(0);
    }
    screen_off();
    fo_video_restore();
    fo_sound_reopen();
    fo_sound_pause(false);
    fo_input_swallow();
}

void fo_ui_frame(void) {
    static bool within;
    if (within) return;
    frank_watchdog_feed();
    frank_crumb_tick();
    frank_prof_dump_if_done();
    fo_console_poll();
    fo_cfg_dvi_check();
    if (!fo_input_menu_requested()) return;
    within = true;
    ingame();
    within = false;
}
