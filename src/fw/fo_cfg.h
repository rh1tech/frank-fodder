/*
 * frank-fodder — the settings (F12): key=value lines in frank-fodder.ini at the
 * root of the SD card, and the clocks among them.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* what a gamepad's buttons do, the pointer apart (the left stick and the D-pad) */
enum { FO_ACT_WALK, FO_ACT_FIRE, FO_ACT_WEAPON, FO_ACT_SQUAD, FO_ACT_PAUSE, FO_ACT_MAP, FO_ACT_ABORT, FO_ACTS };
extern const char *const fo_act_id[FO_ACTS];

typedef struct {
    int cpu_mhz;            /* 378, 504 */
    int psram_mhz;          /* the PSRAM's top speed: 66 (safe) .. the board's */
    int flash_mhz;          /* the flash's, the same */
    int smooth;             /* the level drawn 60 times a second, between the game's steps */
    int show_fps;
    int crt, crt_strength;  /* the CRT look: FO_CRT_*, 0..10 */
    int audio;              /* the sound output, FO_AUDIO_* */
    int music, effects;     /* the volumes, 0..10 */
    int mouse_speed;        /* 1..10, 5: as the mouse counts */
    int mouse_swap;         /* the buttons the other way round */
    int mouse_invert;       /* up and down turned over from what frank-sdk gives: 1, the pointer follows the hand */
    int stick_speed;        /* 1..10 */
    int platform;           /* the game's data where both are there: 0 the Amiga's, 1 the PC's */
    int intro, briefing;    /* shown */
    int cheats;             /* F9, F10 */
    int welcome;            /* the welcome screen at boot */
    int pad[FO_ACTS];       /* a gamepad's button (a FRANK_PAD_* bit's number), -1: none */
} fo_cfg_t;

enum { FO_CRT_OFF, FO_CRT_SCANLINES, FO_CRT_GRILLE, FO_CRT_COUNT };

/* the sound output (frank-sdk): auto (a HAT, the DAC or PWM, as it finds
 * them; plain DVI in the HDMI cable), HDMI, or a codec's */
enum { FO_AUDIO_AUTO, FO_AUDIO_HDMI, FO_AUDIO_SPEAKER, FO_AUDIO_HEADPHONES, FO_AUDIO_HAT, FO_AUDIO_COUNT };

extern fo_cfg_t fo_cfg;
extern bool fo_clocks_reverted;       /* the last start with the chosen clocks failed */

#define FO_CPU_DEFAULT 504
#define FO_MEM_SAFE 66

/* read; the clocks put to work (true: mount the SD card again) */
bool fo_cfg_boot(void);
void fo_cfg_default_clocks(void);
int fo_cfg_fit_cpu(int mhz);           /* a clock this picture takes */
int fo_cfg_psram_top(void), fo_cfg_flash_top(void);
void fo_cfg_dvi_check(void);          /* DEL at power-on: the defaults back, saved */
void fo_cfg_boot_ok(void);            /* the menus are up: the clocks are proven */
bool fo_cfg_save(void);
void fo_cfg_apply(void);              /* the picture's and the sound's volume, at once */
void fo_cfg_default_pad(void);
#ifdef __cplusplus
}
#endif
