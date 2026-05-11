/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

/*
 * frank_fodder_welcome.h - cold-boot welcome + SD-error screens
 *
 * Both functions assume HDMI has already been initialized (graphics_init
 * + graphics_set_res). PS/2 should also be up so the welcome screen can
 * be dismissed by user input.
 */

#ifndef FRANK_FODDER_WELCOME_H
#define FRANK_FODDER_WELCOME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Render the welcome screen. Returns when the ticker has scrolled out
// (or the user dismissed it with a keypress / mouse button), but no
// later than `timeoutMs` after entry.
void frank_fodder_show_welcome(uint32_t timeoutMs);

// Render a terminal error screen with the supplied two-line message
// (typically the underlying FatFS error and the offending operation).
// Loops forever — there is no return.
void frank_fodder_show_sd_error(const char *line1, const char *line2);

// Paint a transient loading panel and return. The framebuffer holds the
// image until something else writes to it, so this is the right primitive
// for "system is busy doing N seconds of work — show the user something
// other than a black screen."
void frank_fodder_show_loading(const char *line1, const char *line2);

#ifdef __cplusplus
}
#endif

#endif /* FRANK_FODDER_WELCOME_H */
