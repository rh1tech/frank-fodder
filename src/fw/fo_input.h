/*
 * frank-fodder — keyboards, mice and gamepads for the game: the pads move the
 * pointer and press the mouse's buttons and the keys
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
void fo_input_init(void);
void fo_input_usb(void);    /* the USB host served, in a wait */
void fo_input_poll(void);
bool fo_input_key(uint8_t *key, bool *down);      /* the next key event, HID usages */
/* the pointer's way since the last call, the buttons held (1 left, 2 right) */
void fo_input_pointer(int *dx, int *dy, int *wheel, uint8_t *buttons);
bool fo_input_menu_requested(void);               /* F12, a pad's Home, Select+Start */
void fo_input_swallow(void);                      /* nothing until all is let go */
void fo_console_poll(void);
const char *fo_pad_name(int button);
extern int fo_selected_squad;                     /* the engine's, for the pad's "next squad" */
#ifdef __cplusplus
}
#endif
