/*
 * frank-fodder — the welcome screen (see welcome.h): the game's title, drawn
 * anew: CANNON and FODDER between rules, the poppy between them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "welcome.h"

#include <stdio.h>
#include <string.h>

#include "fodderlogo.h"
#include "ui_core.h"

#define FRANK_Y 18
#define CANNON_Y 46
#define POPPY_Y 104
#define FODDER_Y 344
#define NOTICE_Y 402
#define FOOT1_Y 444
#define FOOT2_Y 464
#define FRAMES 600

bool welcome_run(const char *board, const char *version, const char *clocks, const char *notice) {
    theme_load_palette();
    pal_set(C_BG, 0);
    fodderlogo_palette_big();
    ui_restore();
    memset(ui_bg, C_BG, GFX_W * GFX_H);
    gfx_target(ui_bg);
    fodderlogo_draw((GFX_W - fodderlogo_width(LOGO_POPPY_BIG)) / 2, POPPY_Y, LOGO_POPPY_BIG);
    fodderlogo_draw((GFX_W - fodderlogo_width(LOGO_FRANK_BIG)) / 2, FRANK_Y, LOGO_FRANK_BIG);
    fodderlogo_draw((GFX_W - fodderlogo_width(LOGO_CANNON_BIG)) / 2, CANNON_Y, LOGO_CANNON_BIG);
    fodderlogo_draw((GFX_W - fodderlogo_width(LOGO_FODDER_BIG)) / 2, FODDER_Y, LOGO_FODDER_BIG);
    if (notice) text_draw_center(&font_bold, GFX_W / 2, NOTICE_Y, notice, RAMP_ACCENT);
    text_draw_center(&font_bold, GFX_W / 2, FOOT1_Y - 22, "F12, or Home on a gamepad: settings", RAMP_CHROME);
    /* the version, the board and its clocks, and the author, at the foot */
    char foot[96];
    snprintf(foot, sizeof foot, "v%s  \xC2\xB7  %s  \xC2\xB7  %s", version, board, clocks);
    text_level_max(10);
    text_draw_center(&font_small, GFX_W / 2, FOOT1_Y + 4, foot, RAMP_CHROME);
    text_draw_center(&font_small, GFX_W / 2, FOOT2_Y + 2, "\xC2\xA9 2026 Mikhail Matveev, https://rh1.tech", RAMP_CHROME);
    text_level_max(15);
    gfx_target(NULL);
    ui_restore();
    ui_mouse_show(false);
    ui_show(0);
    ui_present();
    ui_input_flush();
    ui_fade_in(16);

    const uint32_t t0 = ui_hal_ms();
    uint32_t in = 0;
    while (ui_hal_ms() - t0 < FRAMES * 1000u / 60) {
        in = ui_input(NULL);
        if (in & UI_BTN_MOUSE && !ui_clicked) in &= ~UI_BTN_MOUSE;
        if (in) break;
        ui_hal_wait_vblank();
    }
    ui_fade_out(16);
    ui_mouse_show(true);
    return in & (UI_BTN_MENU | UI_BTN_START | UI_BTN_SELECT);
}
