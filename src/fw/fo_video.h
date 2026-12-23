/*
 * frank-fodder — the picture: frank-sdk's frank/video.h, its interrupt on core 1. The
 * game's frames are 320x240, two in turn, each up at a vertical blank with its
 * palette; the menus are 640x480.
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
void fo_video_init(void);
bool fo_video_wait_vsync(void);            /* false: no frame in 50 ms */
uint32_t fo_video_frames(void);
uint32_t fo_video_vsync_us(void);          /* the last blank */
bool fo_video_ready(void);                 /* the last picture is up: draw the next */
/* the frame to draw next (320x240); waits until the last one is up */
uint8_t *fo_video_back(void);
/* it goes up at the next blank, with these 256 RGB triplets where not NULL */
void fo_video_show(const uint8_t *rgb);
const uint8_t *fo_video_front(void);       /* what is on the screen */
const uint8_t *fo_video_rgb(void);
bool fo_video_set_ui(bool on);             /* the menus' 640x480, through black */
void fo_video_restore(void);               /* the game's colours again */
bool fo_video_crt_available(void);
extern bool fo_video_show_fps;
uint32_t fo_video_fps(void);
bool fo_video_set_crt(int mode, int strength);   /* false: not on this output */
extern void (*volatile fo_core1_work)(void);   /* between the interrupts: the sound */
#ifdef __cplusplus
}
#endif
