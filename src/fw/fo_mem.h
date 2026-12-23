/*
 * frank-fodder — the big SRAM block: the game's picture, the two frames shown in turn
 * and the level's tiles. While the menus are up it is their 640x480 screen,
 * the game's part set aside in PSRAM (fo_mem_game_out / _in).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define FO_SURFACE_BYTES (352 * 364)       /* cSurface's largest */
#define FO_FRAME_BYTES (320 * 240)
#define FO_TILES 449                       /* 0..0x1C0 of a level's two sets */
#define FO_TILE_BYTES (FO_TILES * 128)     /* 16x16, two pixels a byte */
typedef struct {
    uint8_t surface[FO_SURFACE_BYTES];
    uint8_t frame[2][FO_FRAME_BYTES];
    uint8_t tiles[FO_TILE_BYTES] __attribute__((aligned(4)));
} fo_block_t;
extern fo_block_t fo_block;
#define FO_MENU_SCREEN ((uint8_t *)&fo_block)
bool fo_mem_game_out(void);
void fo_mem_game_in(void);
#ifdef __cplusplus
}
#endif
