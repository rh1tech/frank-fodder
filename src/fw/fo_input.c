/*
 * frank-fodder — the game's input (see fo_input.h).
 *
 * The console, for tests: "~C key HID [MS]~" a key held, "~C mouse DX DY
 * [BUTTONS MS]~" the mouse moved and its buttons held
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "fo_input.h"

#include <stdio.h>

#include "fo_cfg.h"
#include "fo_ui.h"
#include "frank/input.h"
#include "frank/platform.h"
#include "pico/stdlib.h"

int fo_selected_squad;

static bool menu_request, swallow;
static uint32_t pads, pads_was;

/* ---- events of our own: the pads' keys, the console's ---- */

#define QN 16
static struct { uint8_t key; bool down; } q[QN];
static int q_at, q_n;
static void push(uint8_t key, bool down) {
    if (q_n < QN) q[(q_at + q_n) % QN].key = key, q[(q_at + q_n++) % QN].down = down;
}

static uint8_t held_key;
static bool input_up;
static uint32_t held_until, mouse_until;
static int mouse_dx, mouse_dy;
static uint8_t mouse_b;
static uint32_t ms(void) { return to_ms_since_boot(get_absolute_time()); }

static void cmd_key(const char *a) {
    unsigned key, t = 80;
    if (sscanf(a, "%x %u", &key, &t) < 1) return;
    if (key == 0x45) {
        menu_request = true;
        return;
    }
    if (held_key) push(held_key, false);
    push(held_key = (uint8_t)key, true);
    held_until = ms() + t;
}
static void cmd_mouse(const char *a) {
    int x, y;
    unsigned b = 0, t = 100;
    if (sscanf(a, "%d %d %u %u", &x, &y, &b, &t) < 2) return;
    mouse_dx += x, mouse_dy += y, mouse_b = (uint8_t)b, mouse_until = ms() + t;
}
void fo_console_poll(void) { frank_console_poll(NULL, NULL); }

void fo_input_init(void) {
    frank_input_init();
    input_up = true;
    frank_console_add("key", cmd_key, "HID [MS]: hold this key (hex usage; 45: the menu)");
    frank_console_add("mouse", cmd_mouse, "DX DY [BUTTONS MS]: move the mouse, hold its buttons (1 left, 2 right)");
}

static bool act_held(int act) { return fo_cfg.pad[act] >= 0 && (pads >> fo_cfg.pad[act] & 1); }
static bool act_was(int act) { return fo_cfg.pad[act] >= 0 && (pads_was >> fo_cfg.pad[act] & 1); }

/* from the waits for the picture: the first ones are before the USB host is up */
void fo_input_usb(void) {
    if (input_up) frank_input_poll();
}

void fo_input_poll(void) {
    static uint32_t last;
    const uint32_t now = time_us_32();
    if (now - last < 1000) return;
    last = now;
    frank_input_poll();
    if (held_key && (int32_t)(ms() - held_until) >= 0) push(held_key, false), held_key = 0;

    pads_was = pads;
    pads = fo_pads_plain();
    if (swallow) {
        if (pads) {
            pads_was = pads;
            return;
        }
        swallow = false;
    }
    const uint32_t chord = FRANK_PAD_START | FRANK_PAD_SELECT;
    if ((pads & FRANK_PAD_HOME & ~pads_was) || ((pads & chord) == chord && (pads_was & chord) != chord)) menu_request = true;
    static const struct { uint8_t act, key; } keys[] = {{FO_ACT_WEAPON, 0x2C}, {FO_ACT_PAUSE, 0x13}, {FO_ACT_MAP, 0x10}, {FO_ACT_ABORT, 0x29}};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (act_held(keys[i].act) != act_was(keys[i].act)) push(keys[i].key, act_held(keys[i].act));
    static int squad;   /* 1, 2, 3: the ones with nobody in them are passed over by the engine's keys */
    if (act_held(FO_ACT_SQUAD) && !act_was(FO_ACT_SQUAD)) {
        squad = (fo_selected_squad + 1) % 3;
        push((uint8_t)(0x1E + squad), true);
        push((uint8_t)(0x1E + squad), false);
    }
}

bool fo_input_key(uint8_t *key, bool *down) {
    if (q_n) {
        *key = q[q_at].key, *down = q[q_at].down;
        q_at = (q_at + 1) % QN, q_n--;
        return true;
    }
    frank_key_t ev;
    while (frank_input_key(&ev)) {
        if (ev.key == 0x45) {   /* F12 */
            if (ev.down) menu_request = true;
            continue;
        }
        *key = ev.key, *down = ev.down;
        return true;
    }
    return false;
}

void fo_input_pointer(int *dx, int *dy, int *wheel, uint8_t *buttons) {
    static int rx, ry;            /* what was less than a pixel, in fifths */
    static float px, py, speed;   /* the pads' */
    static uint32_t last;
    static uint8_t held;
    int x = 0, y = 0;
    *wheel = 0;
    frank_input_mouse(&x, &y, wheel, &held);
    if (fo_cfg.mouse_invert) y = -y;
    uint8_t b = held & 3u;
    if (fo_cfg.mouse_swap) b = (uint8_t)((b & 1) << 1 | b >> 1);
    rx += x * fo_cfg.mouse_speed, ry += y * fo_cfg.mouse_speed;
    *dx = rx / 5, *dy = ry / 5;
    rx -= *dx * 5, ry -= *dy * 5;

    const uint32_t now = time_us_32();
    float dt = (float)(now - last) * 1e-6f;
    last = now;
    if (dt > 0.05f) dt = 0.05f;
    int8_t ax[4] = {0};
    frank_input_pad_axes(0, ax);
    float sx = ax[0] / 127.0f, sy = ax[1] / 127.0f;
    if (sx * sx + sy * sy < 0.04f) sx = sy = 0;
    if (pads & FRANK_PAD_LEFT && sx > -0.5f) sx = -1;
    if (pads & FRANK_PAD_RIGHT && sx < 0.5f) sx = 1;
    if (pads & FRANK_PAD_UP && sy > -0.5f) sy = -1;
    if (pads & FRANK_PAD_DOWN && sy < 0.5f) sy = 1;
    if (swallow) sx = sy = 0;
    if (sx != 0 || sy != 0) {     /* gathers speed over a third of a second */
        speed += dt * 3;
        if (speed > 1) speed = 1;
    } else speed = 0.3f;
    const float v = 50.0f * (float)fo_cfg.stick_speed * speed * dt;
    px += sx * v, py += sy * v;
    const int ix = (int)px, iy = (int)py;
    px -= (float)ix, py -= (float)iy;
    *dx += ix + mouse_dx, *dy += iy + mouse_dy;
    mouse_dx = mouse_dy = 0;
    if (mouse_b && (int32_t)(ms() - mouse_until) >= 0) mouse_b = 0;
    if (!swallow) b |= (uint8_t)((act_held(FO_ACT_WALK) ? 1 : 0) | (act_held(FO_ACT_FIRE) ? 2 : 0));
    *buttons = b | mouse_b;
}

bool fo_input_menu_requested(void) {
    const bool r = menu_request;
    menu_request = false;
    return r;
}
void fo_input_swallow(void) {
    frank_key_t ev;
    int x, y, w;
    uint8_t b;
    while (frank_input_key(&ev)) {}
    frank_input_mouse(&x, &y, &w, &b);
    swallow = true, menu_request = false;
}

const char *fo_pad_name(int b) {
    static const char *const names[] = {"D-pad up", "D-pad down", "D-pad left", "D-pad right", "A", "B", "X", "Y",
                                        "L1", "R1", "L2", "R2", "Start", "Select", "L3", "R3", "Home"};
    return b >= 0 && b < (int)(sizeof names / sizeof names[0]) ? names[b] : "\xE2\x80\x93";
}
