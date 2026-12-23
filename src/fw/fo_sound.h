/*
 * frank-fodder — the sound's way out: core 1 mixes the engine's Paula between
 * the picture's interrupts, into frank-sdk's ring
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
#define FO_SOUND_RATE 44100
extern uint32_t fo_sound_us, fo_sound_passes;   /* the time it takes */
/* around a change of what the mixer plays: core 1 is out of it */
void fo_sound_lock(void);
void fo_sound_unlock(void);
void fo_sound_volumes(int music, int effects);   /* 0..10 */
extern volatile int fo_music_gain, fo_effects_gain;   /* 0..256 */
void fo_sound_reopen(void);                      /* the output the settings name */
/* the engine's mixer: BYTES of 16-bit stereo, called on core 1 */
void fo_sound_source(void *obj, void (*fill)(void *obj, short *buf, int bytes));
void fo_sound_open(void);
void fo_sound_pause(bool on);
#ifdef __cplusplus
}
#endif
