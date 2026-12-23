/*
 * frank-fodder — the sound's way out (see fo_sound.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fo_sound.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fo_cfg.h"
#include "fo_video.h"
#include "frank/audio.h"
#include "frank/platform.h"
#include "frank/video.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

#define N 128                    /* frames a pass */
#define AHEAD 1024               /* frames kept queued: 23 ms */

static void *source;
static void (*source_fill)(void *, short *, int);
static volatile bool is_open, paused, busy, want;
volatile int fo_music_gain = 256, fo_effects_gain = 256;
uint32_t fo_sound_us, fo_sound_passes;   /* the time it takes (perf) */

static void __not_in_flash_func(sound_work)(void) {
    if (!is_open || frank_audio_free() < FRANK_AUDIO_RING - AHEAD) return;
    static uint32_t buf[N];
    busy = true;
    __dmb();
    if (want) {              /* core 0 is changing it: a moment later */
        busy = false;
        return;
    }
    const uint32_t t0 = time_us_32();
    if (source_fill && !paused) source_fill(source, (short *)buf, sizeof buf);
    else memset(buf, 0, sizeof buf);
    __dmb();
    busy = false;
    frank_audio_write(buf, N);
    fo_sound_us += time_us_32() - t0;
    fo_sound_passes++;
}

void fo_sound_lock(void) {
    want = true;
    __dmb();
    while (busy) tight_loop_contents();
}
void fo_sound_unlock(void) {
    __dmb();
    want = false;
}

void fo_sound_source(void *obj, void (*fill)(void *, short *, int)) {
    fo_sound_lock();
    source = obj;
    source_fill = fill;
    fo_sound_unlock();
}

void fo_sound_pause(bool on) { paused = on; }

void fo_sound_volumes(int music, int effects) {
    /* roughly even loudness steps */
    static const uint16_t gain[11] = {0, 3, 10, 23, 41, 64, 92, 125, 164, 207, 256};
    fo_music_gain = gain[music], fo_effects_gain = gain[effects];
}

static int opened_for = -1;

static int open_output(bool again) {
    int (*const open)(frank_audio_out_t, uint32_t) = again ? frank_audio_switch : frank_audio_init;
    static const frank_audio_out_t pick[FO_AUDIO_COUNT] = {FRANK_AUDIO_AUTO, FRANK_AUDIO_HDMI, FRANK_AUDIO_SPEAKER,
                                                           FRANK_AUDIO_HEADPHONES, FRANK_AUDIO_HAT};
    const frank_audio_out_t to = pick[fo_cfg.audio];
    int out = -1;
    if (to == FRANK_AUDIO_HDMI) frank_video_set_dvi(false);
    if (to != FRANK_AUDIO_AUTO && frank_audio_available(to)) out = open(to, FO_SOUND_RATE);
    if (out < 0) out = open(FRANK_AUDIO_AUTO, FO_SOUND_RATE);
    if (to != FRANK_AUDIO_HDMI) frank_video_set_dvi(true);
    opened_for = fo_cfg.audio;
    printf("sound: %s\n", out >= 0 ? frank_audio_name() : "no output");
    return out;
}

void fo_sound_open(void) {
    is_open = open_output(false) >= 0;
    fo_core1_work = sound_work;
}

void fo_sound_reopen(void) {
    if (opened_for < 0 || opened_for == fo_cfg.audio) return;
    is_open = false;
    __dmb();
    while (busy) tight_loop_contents();
    sleep_ms(2);
    is_open = open_output(true) >= 0;
}
