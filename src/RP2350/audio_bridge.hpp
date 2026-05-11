/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

#pragma once
/*
 * audio_bridge.hpp - Bridge between I2S DMA callback and cSound_Amiga
 */

#ifdef OPENFODDER_RP2350

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Called from DMA interrupt when a new I2S buffer needs to be filled.
 * buf_index: 0 or 1 (ping-pong)
 * buf:       stereo 16-bit interleaved, cast to uint32_t*
 * frames:    number of 32-bit stereo samples
 */
void audio_fill_cb(int buf_index, uint32_t *buf, uint32_t frames);

#ifdef __cplusplus
} /* extern "C" */
#endif

/*
 * Register the sound object and its audioBufferFill wrapper.
 * Called from Sound_Amiga.cpp::devicePrepare() under OPENFODDER_RP2350.
 */
void audio_bridge_set(void* sound_obj, void (*fill_fn)(void*, short*, int));

#endif /* OPENFODDER_RP2350 */
