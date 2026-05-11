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
#ifndef HDMI_H_
#define HDMI_H_

#include "inttypes.h"
#include "stdbool.h"
#include "hardware/dma.h" // Added for DMA_IRQ_0

#define VIDEO_DMA_IRQ (DMA_IRQ_0)

#ifndef HDMI_BASE_PIN
#define HDMI_BASE_PIN (6)
#endif

#define HDMI_PIN_RGB_notBGR (1)
#define HDMI_PIN_invert_diffpairs (1)

#ifndef HDMI_BASE_PIN
#define HDMI_BASE_PIN (6)
#endif

#ifndef PIO_VIDEO
#define PIO_VIDEO pio1
#endif
#ifndef PIO_VIDEO_ADDR
#define PIO_VIDEO_ADDR pio1
#endif

#ifndef beginHDMI_PIN_data
#define beginHDMI_PIN_data (HDMI_BASE_PIN+2)
#endif

#ifndef beginHDMI_PIN_clk
#define beginHDMI_PIN_clk (HDMI_BASE_PIN)
#endif


typedef enum g_out{
    g_out_VGA,g_out_HDMI
}g_out;

#ifdef __cplusplus
extern "C" {
#endif

typedef struct video_mode_t{
  int h_total;
  int h_width;
  int freq;
  int vgaPxClk;
} video_mode_t;

enum graphics_mode_t {
    TEXTMODE_DEFAULT,
    GRAPHICSMODE_DEFAULT,
};

uint8_t* graphics_get_buffer(void);
void graphics_init(g_out g_out);
uint32_t get_frame_count(void);
uint32_t hdmi_get_irq_count(void);
uint32_t hdmi_get_vblank_count(void);
void     hdmi_wait_for_vblank(void);
bool hdmi_check_and_restart(void);
void hdmi_pause(void);
void hdmi_resume(void);
void graphics_set_defer_irq_to_core1(bool defer);
void graphics_init_irq_on_this_core(void);
void graphics_rebind_irq_to_current_core(void);
uint32_t graphics_get_width(void);
uint32_t graphics_get_height(void);
void graphics_set_res(int w, int h);
void graphics_set_shift(int x, int y);
void graphics_set_palette(uint8_t i, uint32_t color888);
void graphics_restore_sync_colors(void);
void startVIDEO(uint8_t vol);
void set_palette(uint8_t n); // переключение палитр

struct video_mode_t graphics_get_video_mode(int mode);
void graphics_set_bgcolor(uint32_t color888);

#ifdef __cplusplus
}
#endif

#endif
