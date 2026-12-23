/*
 * frank-fodder — the big SRAM block (see fo_mem.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fo_mem.h"

#include <string.h>

#include "frank/platform.h"

fo_block_t fo_block __attribute__((aligned(8)));
_Static_assert(sizeof(fo_block_t) >= 640 * 480, "the menus' screen");

static uint8_t *aside;   /* PSRAM, kept once taken */
static bool is_out;

bool fo_mem_game_out(void) {
    if (is_out) return true;
    if (!aside) aside = frank_psram_malloc(640 * 480);
    if (!aside) return false;
    memcpy(aside, &fo_block, 640 * 480);
    return is_out = true;
}

void fo_mem_game_in(void) {
    if (!is_out) return;
    memcpy(&fo_block, aside, 640 * 480);
    is_out = false;
}
