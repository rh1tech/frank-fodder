/*
 * frank-fodder — the picture (see fo_video.h)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fo_video.h"

#include <stdio.h>
#include <string.h>

#include "fo_input.h"
#include "fo_mem.h"
#include "font6x8.h"
#include "frank/platform.h"
#include "frank/input.h"
#include "frank/video.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

void (*volatile fo_core1_work)(void);

static uint8_t *volatile front;
static uint8_t *volatile next_front;       /* from the next blank */
static int back;
static volatile uint32_t frames, vsync_us;
static volatile bool ui_on;
static uint8_t rgb_shown[256 * 3];

static const uint8_t *__not_in_flash_func(row_cb)(uint32_t row) {
    if (ui_on) return row < 480 ? FO_MENU_SCREEN + row * 640 : NULL;
    const uint8_t *fb = front;
    return fb && row < 240 ? fb + row * 320 : NULL;
}

static void __not_in_flash_func(vsync_cb)(void) {
    frames++;
    vsync_us = time_us_32();
    uint8_t *n = next_front;
    if (!n) return;
    front = n;
    __dmb();
    next_front = NULL;
}

static void __not_in_flash_func(core1_idle)(void) {
    void (*work)(void) = fo_core1_work;
    if (work) work();
}
static void core1_main(void) { frank_video_run(core1_idle); }

static bool crt_ok;
bool fo_video_crt_available(void) { return crt_ok; }

void fo_video_init(void) {
    frank_video_init();
    frank_video_set_row_callback(row_cb);
    frank_video_set_vsync_callback(vsync_cb);
    crt_ok = frank_video_set_crt(FRANK_CRT_SCANLINES, 5) && frank_video_set_crt(FRANK_CRT_OFF, 5);
    frank_launch_core1(core1_main);
}

uint32_t fo_video_frames(void) { return frames; }
uint32_t fo_video_vsync_us(void) { return vsync_us; }
bool __not_in_flash_func(fo_video_ready)(void) { return !next_front; }

bool fo_video_wait_vsync(void) {
    const uint32_t f = frames;
    const absolute_time_t until = make_timeout_time_ms(50);
    while (frames == f) {
        if (time_reached(until)) return false;
        fo_input_usb();   /* the mouse on time: its reports come one for each request */
    }
    return true;
}

static void wait_flip(void) {
    const absolute_time_t until = make_timeout_time_ms(50);
    while (next_front) {
        if (time_reached(until)) front = next_front, next_front = NULL;
        fo_input_usb();
    }
}

uint8_t *fo_video_back(void) {
    wait_flip();
    return fo_block.frame[back];
}

bool fo_video_show_fps;
static uint32_t shown, fps;
uint32_t fo_video_fps(void) { return fps; }

static void draw_fps(uint8_t *fb) {
    static uint32_t t0;
    const uint32_t now = time_us_32();
    shown++;
    if (now - t0 >= 1000000) fps = (uint32_t)((shown * 1000000ull + (now - t0) / 2) / (now - t0)), shown = 0, t0 = now;
    if (!fo_video_show_fps) return;
    /* in the picture's own colours: every entry may be in use */
    static uint8_t ink, paper;
    for (int i = 0, hi = -1, lo = 1 << 20; i < 256; i++) {
        const uint8_t *c = rgb_shown + i * 3;
        const int v = 2 * c[0] + 5 * c[1] + c[2];
        if (v > hi) hi = v, ink = (uint8_t)i;
        if (v < lo) lo = v, paper = (uint8_t)i;
    }
    char text[12];
    snprintf(text, sizeof text, "%lu", (unsigned long)fps);
    for (int pass = 0; pass < 2; pass++) {
        int x = 316 - 6 * (int)strlen(text) + !pass;
        for (const char *s = text; *s; s++, x += 6)
            for (int r = 0; r < 8; r++)
                for (int k = 0; k < 6; k++)
                    if (font6x8[*s - 32][r] & (0x80 >> k)) fb[(r + 9 + !pass) * 320 + x + k] = pass ? ink : paper;
    }
}

void fo_video_show(const uint8_t *rgb) {
    if (rgb && memcmp(rgb, rgb_shown, sizeof rgb_shown)) {
        memcpy(rgb_shown, rgb, sizeof rgb_shown);
        frank_video_set_palette(rgb_shown, 3);
    }
    draw_fps(fo_block.frame[back]);
    __dmb();
    next_front = fo_block.frame[back];
    back ^= 1;
}

const uint8_t *fo_video_front(void) {
    wait_flip();
    return front;
}
const uint8_t *fo_video_rgb(void) { return rgb_shown; }
void fo_video_restore(void) { frank_video_set_palette(rgb_shown, 3); }

bool fo_video_set_crt(int mode, int strength) {
    if (!frank_video_set_crt(mode, strength)) return false;
    if (mode && !ui_on) frank_video_set_palette(rgb_shown, 3);   /* its tables */
    return true;
}

bool fo_video_set_ui(bool on) {
    if (on == ui_on) return true;
    static const uint8_t black[256 * 3];
    frank_video_set_palette(black, 3);
    fo_video_wait_vsync();
    if (!frank_video_set_mode(on ? 640 : 320, on ? 480 : 240)) return false;
    ui_on = on;
    fo_video_wait_vsync();
    return true;
}
