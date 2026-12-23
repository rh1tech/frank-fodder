/*
 * frank-fodder — the logo: FRANK, CANNON and FODDER in wide thin capitals and
 * a poppy, after the game's title (tools/mklogo.py).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

typedef enum {
    LOGO_CANNON_BIG, LOGO_FODDER_BIG, LOGO_FRANK_BIG, LOGO_POPPY_BIG,
    LOGO_POPPY_SMALL, LOGO_FRANK_SMALL, LOGO_CANNON_SMALL, LOGO_FODDER_SMALL
} fodderlogo_t;

/* the logo's entries; the big poppy's own, finer ones are in the picture's
 * (ART_BASE): only for the welcome screen */
void fodderlogo_palette(void);
void fodderlogo_palette_big(void);
int fodderlogo_width(fodderlogo_t which);
int fodderlogo_height(fodderlogo_t which);
/* with its top left at x, y, into the current target (gfx.h) */
void fodderlogo_draw(int x, int y, fodderlogo_t which);
