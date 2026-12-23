/*
 * frank-fodder — the logo (see fodderlogo.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fodderlogo.h"

#include <stdint.h>

#include "fonts/logo_pixels.h"
#include "gfx.h"
#include "palette.h"
#include "theme.h"

#define RAMPS 3
#define FINE 28     /* tones of each, in the picture's entries */
#define COARSE 8    /* and in the logo's */

static const uint32_t stops[RAMPS][5] = {
    {0x000000, 0x4C4C40, 0x94947C, 0xD4D4B4, 0xFFFFE0},   /* the title's cream */
    {0x0A0000, 0x5C0400, 0xB00600, 0xE81408, 0xFF6048},
    {0x040A02, 0x142806, 0x2C5410, 0x508028, 0x84B050},
};

static void ramps(int base, int tones) {
    for (int r = 0; r < RAMPS; r++)
        for (int i = 0; i < tones; i++) {
            const int pos = i * 4 * 256 / (tones - 1), k = pos >> 8;
            pal_set(base + r * tones + i, k >= 4 ? stops[r][4] : pal_mix(stops[r][k], stops[r][k + 1], pos & 255));
        }
}
void fodderlogo_palette(void) { ramps(LOGO_BASE, COARSE); }
void fodderlogo_palette_big(void) { ramps(ART_BASE, FINE); }

static const struct {
    const uint8_t *px;
    int w, h;
} logos[] = {
    [LOGO_CANNON_BIG] = {cannon_big_px, CANNON_BIG_W, CANNON_BIG_H},
    [LOGO_FODDER_BIG] = {fodder_big_px, FODDER_BIG_W, FODDER_BIG_H},
    [LOGO_FRANK_BIG] = {frank_big_px, FRANK_BIG_W, FRANK_BIG_H},
    [LOGO_POPPY_BIG] = {poppy_big_px, POPPY_BIG_W, POPPY_BIG_H},
    [LOGO_POPPY_SMALL] = {poppy_small_px, POPPY_SMALL_W, POPPY_SMALL_H},
    [LOGO_FRANK_SMALL] = {frank_small_px, FRANK_SMALL_W, FRANK_SMALL_H},
    [LOGO_CANNON_SMALL] = {cannon_small_px, CANNON_SMALL_W, CANNON_SMALL_H},
    [LOGO_FODDER_SMALL] = {fodder_small_px, FODDER_SMALL_W, FODDER_SMALL_H},
};

int fodderlogo_width(fodderlogo_t l) { return logos[l].w; }
int fodderlogo_height(fodderlogo_t l) { return logos[l].h; }

void fodderlogo_draw(int x0, int y0, fodderlogo_t l) {
    uint8_t *fb = gfx_target_buf();
    const int w = logos[l].w;
    const int base = l <= LOGO_POPPY_BIG ? ART_BASE : LOGO_BASE, tones = l <= LOGO_POPPY_BIG ? FINE : COARSE;
    for (int y = 0; y < logos[l].h; y++) {
        if ((unsigned)(y0 + y) >= GFX_H) continue;
        for (int x = 0; x < w; x++) {
            const int v = logos[l].px[y * w + x] - 1;
            if (v < 0 || (unsigned)(x0 + x) >= GFX_W) continue;
            fb[(y0 + y) * GFX_W + x0 + x] = (uint8_t)(base + (v >> 5) * tones + ((v & 31) * (tones - 1) + 15) / 31);
        }
    }
}
