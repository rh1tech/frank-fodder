/*
 * frank-fodder — the menu over a paused game (see ingame.h)
 *
 * The paused frame fills the screen at 2x, every other pixel black (an old
 * TV's dimmed picture), its 256 colours reduced to the art entries' 88.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ingame.h"

#include <stdio.h>
#include <string.h>

#include "page.h"
#include "ui_core.h"

#define CARD_W 300
#define CARD_H (84 + IG_COUNT * ITEM_H + 46)
#define CARD_X ((640 - CARD_W) / 2)
#define CARD_Y ((480 - CARD_H) / 2)
#define ITEM_X (CARD_X + 26)
#define ITEM_W (CARD_W - 52)
#define ITEM_Y (CARD_Y + 72)
#define ITEM_H 40
#define BTN_H 30

static const char *const labels[IG_COUNT] = {"Return to the game", "Settings", "Restart"};

static const ingame_ctx_t *ctx;
static uint8_t map[256];

/* the paused game at 2x, every other pixel dark (an old TV's dimmed
 * picture), in the art entries */
static void draw_backdrop(void) {
    for (int y = 0; y < 480; y++) {
        ui_hal_pace();
        uint8_t *d = ui_bg + y * GFX_W;
        const uint8_t *s = ctx->shot + (y * SHOT_H / 480) * SHOT_W;
        for (int x = 0; x < 640; x++) d[x] = (x + y) & 1 ? C_BLACK : (uint8_t)(ART_BASE + map[s[x / 2]]);
    }
}

/* the picture's colours to the art entries' 88: the most seen first, each
 * later one kept if it is far enough from those kept */
static void palette(void) {
    theme_load_palette();
    static uint32_t count[256] UI_PSRAM_BSS;
    memset(count, 0, sizeof count);
    for (int i = 0; i < SHOT_W * SHOT_H; i++) count[ctx->shot[i]]++;
    uint8_t kept[ART_COLORS];
    int n = 0;
    for (int far = 1200; n < ART_COLORS; far = far / 2 - 1) {
        for (;;) {
            int best = -1;
            for (int i = 0; i < 256; i++) {
                if (!count[i] || (best >= 0 && count[i] <= count[best])) continue;
                bool ok = true;
                for (int k = 0; k < n && ok; k++) {
                    const int dr = ctx->rgb[i][0] - ctx->rgb[kept[k]][0], dg = ctx->rgb[i][1] - ctx->rgb[kept[k]][1],
                              db = ctx->rgb[i][2] - ctx->rgb[kept[k]][2];
                    ok = dr * dr + dg * dg + db * db > far;
                }
                if (ok) best = i;
            }
            if (best < 0 || n == ART_COLORS) break;
            kept[n++] = (uint8_t)best;
            count[best] = 0;
        }
        if (far < 0) break;
    }
    for (int k = 0; k < n; k++)
        pal_set(ART_BASE + k, (uint32_t)ctx->rgb[kept[k]][0] << 16 | (uint32_t)ctx->rgb[kept[k]][1] << 8 | ctx->rgb[kept[k]][2]);
    for (int i = 0; i < 256; i++) {
        int bd = 1 << 30;
        map[i] = 0;
        for (int k = 0; k < n; k++) {
            const int dr = ctx->rgb[i][0] - ctx->rgb[kept[k]][0], dg = ctx->rgb[i][1] - ctx->rgb[kept[k]][1],
                      db = ctx->rgb[i][2] - ctx->rgb[kept[k]][2], d = dr * dr + dg * dg + db * db;
            if (d < bd) bd = d, map[i] = (uint8_t)k;
        }
    }
}

/* the card: a violet frame, dark buttons, the chosen one in the plate's red */
static void draw_card(int sel) {
    ui_restore();
    gfx_target(ui_back);
    gfx_fill(CARD_X, CARD_Y, CARD_W, CARD_H, C_CARD);
    page_frame(CARD_X, CARD_Y, CARD_W, CARD_H);
    text_draw_center(&font_title, GFX_W / 2, CARD_Y + 48, "Paused", RAMP_ACCENT);
    for (int i = 0; i < IG_COUNT; i++) {
        const int y = ITEM_Y + i * ITEM_H;
        gfx_fill(ITEM_X, y, ITEM_W, BTN_H, i == sel ? C_GOLD : C_GREY);
        gfx_fill(ITEM_X + 2, y + 2, ITEM_W - 4, BTN_H - 4, i == sel ? C_ACCENT : C_BG);
        text_draw_center(&font_bold, GFX_W / 2, y + 20, labels[i], i == sel ? RAMP_ONSEL : RAMP_TEXT);
    }
    char line[64];
    text_level_max(9);
    text_draw_center(&font_small, GFX_W / 2, CARD_Y + CARD_H - 20, ui_hint_line(line, sizeof line, "choose", "return"),
                     RAMP_ONCARD);
    text_level_max(15);
    gfx_target(NULL);
}

ig_result_t ingame_menu(const ingame_ctx_t *c) {
    ctx = c;
    palette();
    draw_backdrop();
    int sel = 0;
    draw_card(sel);
    ui_mouse_show(true);
    ui_show(0);
    ui_present();
    ui_fade_in(10);
    ui_input_flush();
    for (;;) {
        uint32_t in = ui_input(NULL);
        if (!in) {
            if (ui_hints_stale()) draw_card(sel), ui_present();
            ui_hal_wait_vblank();
            continue;
        }
        if (in & UI_BTN_MOUSE) {
            const int was = sel;
            for (int i = 0; i < IG_COUNT; i++)
                if (ui_mouse_in(ITEM_X, ITEM_Y + i * ITEM_H, ITEM_W, BTN_H)) {
                    sel = i;
                    if (ui_clicked) in |= UI_BTN_A;
                }
            if (sel == was && !(in & ~UI_BTN_MOUSE)) continue;
        }
        if (in & (UI_BTN_B | UI_BTN_START | UI_BTN_MENU)) sel = 0, in = UI_BTN_A;
        if (in & UI_BTN_UP) sel = (sel + IG_COUNT - 1) % IG_COUNT;
        if (in & UI_BTN_DOWN) sel = (sel + 1) % IG_COUNT;
        if (in & UI_BTN_A) {
            ui_fade_out(sel == IG_QUIT ? 12 : 8);
            return (ig_result_t)sel;
        }
        draw_card(sel);
        ui_present();
    }
}
