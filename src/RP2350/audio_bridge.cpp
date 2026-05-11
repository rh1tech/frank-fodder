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
 * audio_bridge.cpp - Bridge between I2S DMA fill callback and cSound_Amiga
 *
 * The I2S driver calls the fill callback from a DMA interrupt when a new
 * ping-pong buffer needs to be filled. We forward that call to
 * cSound_Amiga::audioBufferFill() which runs the Paula/RJP1 synthesis.
 *
 * Call sequence:
 *   1. fodder_rp2350.cpp calls rp2350_audio_init() -> i2s_init()
 *   2. Sound_Amiga::devicePrepare() calls audio_bridge_set(this, wrapper_fn)
 *      which registers audio_fill_cb with the I2S driver and stores the C++ ptr
 *   3. At runtime, DMA IRQ -> audio_fill_cb() -> C++ audioBufferFill()
 */

#ifdef OPENFODDER_RP2350

#include "stdafx.hpp"
#include "audio_bridge.hpp"
#include "audio.h"

namespace audio_bridge_internal {
    static void* g_sound_obj  = nullptr;
    static void (*g_fill_fn)(void*, short*, int) = nullptr;
}

static void audio_fill_cb(int buf_index, uint32_t *buf, uint32_t frames) {
    (void)buf_index;
    if (!audio_bridge_internal::g_fill_fn) {
        memset(buf, 0, frames * sizeof(uint32_t));
        return;
    }
    // frames = number of stereo 32-bit words; audioBufferFill wants byte count
    audio_bridge_internal::g_fill_fn(
        audio_bridge_internal::g_sound_obj,
        (short*)buf,
        (int)(frames * sizeof(uint32_t))
    );
}

void audio_bridge_set(void* sound_obj, void (*fill_fn)(void*, short*, int)) {
    audio_bridge_internal::g_sound_obj = sound_obj;
    audio_bridge_internal::g_fill_fn   = fill_fn;
    // Register with the I2S driver (must be called before i2s_start())
    i2s_set_fill_callback(audio_fill_cb);
}

#endif /* OPENFODDER_RP2350 */
