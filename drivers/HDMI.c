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
 * HDMI driver — replicated 1-to-1 from murmapple's drivers/HDMI.c.
 * The only adaptation is the IRQ scanline copy, because frank-fodder's
 * framebuffer is 8 bits-per-pixel (one palette index per byte), whereas
 * murmapple uses a 4-bpp packed format. Everything else — placement
 * (__scratch_x), single SRAM framebuffer, init order, palette logic,
 * sync indices 240–243, IRQ binding, etc. — matches murmapple exactly.
 */

#include "HDMI.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdalign.h>
#include "hardware/dma.h"
#include "hardware/pio.h"
#include "pico/time.h"
#include "pico/multicore.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "pico/platform.h"

// Flag to defer IRQ handler setup to Core 1
// When true, hdmi_init() will NOT set the IRQ handler - Core 1 must call
// graphics_init_irq_on_this_core() after starting.
static bool g_defer_irq_to_core1 = false;

// Globals expected by the driver
int graphics_buffer_width = 320;
int graphics_buffer_height = 240;
int graphics_buffer_shift_x = 0;
int graphics_buffer_shift_y = 0;

static volatile uint32_t graphics_frame_count = 0;

// Incremented when the IRQ enters vertical blanking (line == h_width).
// The game thread blits the framebuffer between vblank-start ticks so that
// CPU writes don't race the DMA scanline read. This is the single-buffer
// equivalent of vsync without a back buffer.
static volatile uint32_t vblank_count = 0;

uint32_t get_frame_count(void) {
    return graphics_frame_count;
}

uint32_t hdmi_get_vblank_count(void) {
    return vblank_count;
}

void hdmi_wait_for_vblank(void) {
    // Bounded wait — vblank fires every ~16.7 ms, so cap at ~25 ms. If the
    // IRQ is somehow unable to advance vblank_count (e.g., not yet bound
    // to this core), we don't want to deadlock the game thread.
    uint32_t start = vblank_count;
    uint32_t deadline = time_us_32() + 25000;
    while (vblank_count == start) {
        if ((int32_t)(time_us_32() - deadline) >= 0) return;
        __asm volatile("" ::: "memory");
    }
}

uint32_t graphics_get_width(void) {
    return graphics_buffer_width;
}

uint32_t graphics_get_height(void) {
    return graphics_buffer_height;
}

void graphics_set_res(int w, int h) {
    graphics_buffer_width = w;
    graphics_buffer_height = h;
}

void graphics_set_shift(int x, int y) {
    graphics_buffer_shift_x = x;
    graphics_buffer_shift_y = y;
}

static struct video_mode_t video_mode[] __scratch_x("video_mode") = {
    { // 640x480 60Hz
        .h_total = 524,
        .h_width = 480,
        .freq = 60,
        .vgaPxClk = 25175000
    }
};

struct video_mode_t __scratch_x() graphics_get_video_mode(int mode) {
    return video_mode[0];
}

int __scratch_x() get_video_mode() {
    return 0;
}

void __scratch_x() vsync_handler() {
    // Called from DMA IRQ at frame boundary.
    graphics_frame_count++;
}

// --- HDMI Driver Code ---

//PIO параметры
static uint offs_prg0 = 0;
static uint offs_prg1 = 0;

//SM
static int SM_video = -1;
static int SM_conv = -1;

//буфер  палитры 256 цветов в формате R8G8B8
static uint32_t palette[256] __scratch_x("palette");

// Color substitution map for HDMI reserved indices 240-243
static uint8_t color_substitute[4] __scratch_x("color_substitute") = {239, 239, 239, 239};


#define SCREEN_WIDTH (320)
#define SCREEN_HEIGHT (240)

// Single SRAM framebuffer — 8 bpp, owned by the driver. Game writes via
// graphics_get_buffer(), DMA reads via the IRQ scanline copy.
// Declared BEFORE dma_handler_HDMI so the IRQ can reference it as a static
// symbol (no flash function call) for minimum scanline-copy latency.
static uint8_t graphics_buffer[SCREEN_WIDTH * SCREEN_HEIGHT] __aligned(4096) = { 0 };

uint8_t* graphics_get_buffer(void) {
    return graphics_buffer;
}

//DMA каналы
//каналы работы с первичным графическим буфером
static int dma_chan_ctrl;
static int dma_chan;
//каналы работы с конвертацией палитры
static int dma_chan_pal_conv_ctrl;
static int dma_chan_pal_conv;

//DMA буферы
//основные строчные данные
static uint32_t* dma_lines[2] __scratch_x("dma_lines") = { NULL,NULL };
static uint32_t* DMA_BUF_ADDR[2];

//ДМА палитра для конвертации
//в хвосте этой памяти выделяется dma_data
alignas(4096) uint32_t conv_color[1224];

//индекс, проверяющий зависание
static uint32_t irq_inx = 0;
static uint32_t last_check_irq = 0;

// Debug function to get DMA IRQ count
uint32_t hdmi_get_irq_count(void) {
    return irq_inx;
}

// Forward declaration
static inline bool hdmi_init(void);

// Check if HDMI DMA has stalled and restart if needed.
// Call this periodically during long operations to maintain HDMI signal.
bool hdmi_check_and_restart(void) {
    static uint32_t last_check_time = 0;
    uint32_t now = time_us_32();

    // Don't check more often than approx 2 frames (33ms) to avoid false positives
    // when called from tight loops (like SD card transfers).
    if (now - last_check_time < 33000) {
        return false;
    }

    uint32_t current = irq_inx;
    if (current == last_check_irq) {
        // IRQ count hasn't changed in >33ms - HDMI has likely stalled
        hdmi_init();
        last_check_irq = irq_inx;
        last_check_time = now;
        return true;
    }

    last_check_irq = current;
    last_check_time = now;
    return false;
}

// Pause HDMI output - stops DMA but keeps configuration
void hdmi_pause(void) {
    irq_set_enabled(VIDEO_DMA_IRQ, false);

    dma_hw->abort = (1 << dma_chan_ctrl) | (1 << dma_chan) |
                    (1 << dma_chan_pal_conv) | (1 << dma_chan_pal_conv_ctrl);
    while (dma_hw->abort) tight_loop_contents();

    pio_sm_set_enabled(PIO_VIDEO, SM_video, false);
    pio_sm_set_enabled(PIO_VIDEO_ADDR, SM_conv, false);
}

// Resume HDMI output - restarts everything
void hdmi_resume(void) {
    hdmi_init();
}

//функции и константы HDMI

#define BASE_HDMI_CTRL_INX (240)
//программа конвертации адреса

uint16_t pio_program_instructions_conv_HDMI[] = {
    //         //     .wrap_target
    0x80a0, //  0: pull   block
    0x40e8, //  1: in     osr, 8
    0x4034, //  2: in     x, 20
    0x8020, //  3: push   block
    //     .wrap
};


const struct pio_program pio_program_conv_addr_HDMI = {
    .instructions = pio_program_instructions_conv_HDMI,
    .length = 4,
    .origin = -1,
};

//программа видеовывода
static const uint16_t instructions_PIO_HDMI[] = {
    0x7006, //  0: out    pins, 6         side 2
    0x7006, //  1: out    pins, 6         side 2
    0x7006, //  2: out    pins, 6         side 2
    0x7006, //  3: out    pins, 6         side 2
    0x7006, //  4: out    pins, 6         side 2
    0x6806, //  5: out    pins, 6         side 1
    0x6806, //  6: out    pins, 6         side 1
    0x6806, //  7: out    pins, 6         side 1
    0x6806, //  8: out    pins, 6         side 1
    0x6806, //  9: out    pins, 6         side 1
};

static const struct pio_program program_PIO_HDMI = {
    .instructions = instructions_PIO_HDMI,
    .length = 10,
    .origin = -1,
};

static uint64_t get_ser_diff_data(const uint16_t dataR, const uint16_t dataG, const uint16_t dataB) {
    uint64_t out64 = 0;
    for (int i = 0; i < 10; i++) {
        out64 <<= 6;
        if (i == 5) out64 <<= 2;
#ifdef PICO_PC
        uint8_t bG = (dataR >> (9 - i)) & 1;
        uint8_t bR = (dataG >> (9 - i)) & 1;
#else
        uint8_t bR = (dataR >> (9 - i)) & 1;
        uint8_t bG = (dataG >> (9 - i)) & 1;
#endif
        uint8_t bB = (dataB >> (9 - i)) & 1;

        bR |= (bR ^ 1) << 1;
        bG |= (bG ^ 1) << 1;
        bB |= (bB ^ 1) << 1;

        if (HDMI_PIN_invert_diffpairs) {
            bR ^= 0b11;
            bG ^= 0b11;
            bB ^= 0b11;
        }
        uint8_t d6;
        if (HDMI_PIN_RGB_notBGR) {
            d6 = (bR << 4) | (bG << 2) | (bB << 0);
        }
        else {
            d6 = (bB << 4) | (bG << 2) | (bR << 0);
        }


        out64 |= d6;
    }
    return out64;
}

//конвертор TMDS
static uint tmds_encoder(const uint8_t d8) {
    int s1 = 0;
    for (int i = 0; i < 8; i++) s1 += (d8 & (1 << i)) ? 1 : 0;
    bool is_xnor = false;
    if ((s1 > 4) || ((s1 == 4) && ((d8 & 1) == 0))) is_xnor = true;
    uint16_t d_out = d8 & 1;
    uint16_t qi = d_out;
    for (int i = 1; i < 8; i++) {
        d_out |= ((qi << 1) ^ (d8 & (1 << i))) ^ (is_xnor << i);
        qi = d_out & (1 << i);
    }

    if (is_xnor) d_out |= 1 << 9;
    else d_out |= 1 << 8;

    return d_out;
}

static void pio_set_x(PIO pio, const int sm, uint32_t v) {
    uint instr_shift = pio_encode_in(pio_x, 4);
    uint instr_mov = pio_encode_mov(pio_x, pio_isr);
    for (int i = 0; i < 8; i++) {
        const uint32_t nibble = (v >> (i * 4)) & 0xf;
        pio_sm_exec(pio, sm, pio_encode_set(pio_x, nibble));
        pio_sm_exec(pio, sm, instr_shift);
    }
    pio_sm_exec(pio, sm, instr_mov);
}

static void __scratch_x() dma_handler_HDMI() {
    static uint32_t inx_buf_dma;
    static uint line = 0;
    struct video_mode_t mode = video_mode[0];
    irq_inx++;

    dma_hw->ints0 = 1u << dma_chan_ctrl;
    dma_channel_set_read_addr(dma_chan_ctrl, &DMA_BUF_ADDR[inx_buf_dma & 1], false);

    if (line >= mode.h_total ) {
        line = 0;
        vsync_handler();
    } else {
        ++line;
    }

    if ((line & 1) == 0) return;
    inx_buf_dma++;

    uint8_t* activ_buf = (uint8_t *)dma_lines[inx_buf_dma & 1];

    if (line < mode.h_width ) {
        int y = line >> 1;
        // 8 bits per pixel: one palette index per byte. SCREEN_WIDTH bytes
        // per scanline. Substitute reserved sync indices (240–243) with
        // their nearest-color match so they don't appear as noise.
        register uint8_t* input_buffer = graphics_buffer + y * SCREEN_WIDTH;
        register uint8_t* output_buffer = activ_buf + 72; //для выравнивания синхры;
        for (register int i = 0; i < SCREEN_WIDTH; i++) {
            register uint8_t c = input_buffer[i];
            if (c >= 240 && c <= 243) c = color_substitute[c - 240];
            output_buffer[i] = c;
        }

        // Signal "vblank starting" exactly once, on the line right after the
        // last active line. The game thread waits on this so its full-frame
        // blit happens entirely during vblank — DMA never reads bytes the
        // CPU is mid-writing.
        if (y == (mode.h_width >> 1) - 1) {
            vblank_count++;
        }

        //ССИ
        //для выравнивания синхры

        // --|_|---|_|---|_|----
        //---|___________|-----
        memset(activ_buf + 48,BASE_HDMI_CTRL_INX, 24);
        memset(activ_buf,BASE_HDMI_CTRL_INX + 1, 48);
        memset(activ_buf + 392,BASE_HDMI_CTRL_INX, 8);
    }
    else {
        if ((line >= 490) && (line < 492)) {
            //кадровый синхроимпульс
            memset(activ_buf + 48,BASE_HDMI_CTRL_INX + 2, 352);
            memset(activ_buf,BASE_HDMI_CTRL_INX + 3, 48);
        }
        else {
            //ССИ без изображения
            memset(activ_buf + 48,BASE_HDMI_CTRL_INX, 352);
            memset(activ_buf,BASE_HDMI_CTRL_INX + 1, 48);
        };
    }
}


static inline void irq_remove_handler_DMA_core1() {
    irq_set_enabled(VIDEO_DMA_IRQ, false);
    irq_remove_handler(VIDEO_DMA_IRQ, irq_get_exclusive_handler(VIDEO_DMA_IRQ));
}

static inline void irq_set_exclusive_handler_DMA_core1() {
    irq_set_exclusive_handler(VIDEO_DMA_IRQ, dma_handler_HDMI);
    irq_set_priority(VIDEO_DMA_IRQ, 0);
    irq_set_enabled(VIDEO_DMA_IRQ, true);
}

void graphics_set_palette_hdmi(const uint8_t i, const uint32_t color888);

//деинициализация - инициализация ресурсов
static inline bool hdmi_init() {
    //выключение прерывания DMA
    if (VIDEO_DMA_IRQ == DMA_IRQ_0) {
        dma_channel_set_irq0_enabled(dma_chan_ctrl, false);
    }
    else {
        dma_channel_set_irq1_enabled(dma_chan_ctrl, false);
    }

    irq_remove_handler_DMA_core1();


    //остановка всех каналов DMA
    dma_hw->abort = (1 << dma_chan_ctrl) | (1 << dma_chan) | (1 << dma_chan_pal_conv) | (
                        1 << dma_chan_pal_conv_ctrl);
    while (dma_hw->abort) tight_loop_contents();

    //выключение SM основной и конвертора

#if ZERO2
    pio_set_gpio_base(PIO_VIDEO, 16);
    pio_set_gpio_base(PIO_VIDEO_ADDR, 16);
#endif

    pio_sm_set_enabled(PIO_VIDEO, SM_video, false);
    pio_sm_set_enabled(PIO_VIDEO_ADDR, SM_conv, false);


    //удаление программ из соответствующих PIO
    pio_remove_program(PIO_VIDEO_ADDR, &pio_program_conv_addr_HDMI, offs_prg1);
    pio_remove_program(PIO_VIDEO, &program_PIO_HDMI, offs_prg0);


    offs_prg1 = pio_add_program(PIO_VIDEO_ADDR, &pio_program_conv_addr_HDMI);
    offs_prg0 = pio_add_program(PIO_VIDEO, &program_PIO_HDMI);

    pio_set_x(PIO_VIDEO_ADDR, SM_conv, ((uint32_t)conv_color >> 12));

    //заполнение палитры (skip only sync control 240-243, but initialize 244-254)
    for (int ci = 0; ci < 240; ci++) graphics_set_palette_hdmi(ci, palette[ci]);
    for (int ci = 244; ci < 256; ci++) {
        if (palette[ci] == 0) palette[ci] = 0x000000;
        graphics_set_palette_hdmi(ci, palette[ci]);
    }

    //240-243 служебные данные(синхра) напрямую вносим в массив -конвертер
    uint64_t* conv_color64 = (uint64_t *)conv_color;
    const uint16_t b0 = 0b1101010100;
    const uint16_t b1 = 0b0010101011;
    const uint16_t b2 = 0b0101010100;
    const uint16_t b3 = 0b1010101011;
    const int base_inx = BASE_HDMI_CTRL_INX;

    conv_color64[2 * base_inx + 0] = get_ser_diff_data(b0, b0, b3);
    conv_color64[2 * base_inx + 1] = get_ser_diff_data(b0, b0, b3);

    conv_color64[2 * (base_inx + 1) + 0] = get_ser_diff_data(b0, b0, b2);
    conv_color64[2 * (base_inx + 1) + 1] = get_ser_diff_data(b0, b0, b2);

    conv_color64[2 * (base_inx + 2) + 0] = get_ser_diff_data(b0, b0, b1);
    conv_color64[2 * (base_inx + 2) + 1] = get_ser_diff_data(b0, b0, b1);

    conv_color64[2 * (base_inx + 3) + 0] = get_ser_diff_data(b0, b0, b0);
    conv_color64[2 * (base_inx + 3) + 1] = get_ser_diff_data(b0, b0, b0);

    //настройка PIO SM для конвертации

    pio_sm_config c_c = pio_get_default_sm_config();
    sm_config_set_wrap(&c_c, offs_prg1, offs_prg1 + (pio_program_conv_addr_HDMI.length - 1));
    sm_config_set_in_shift(&c_c, true, false, 32);

    pio_sm_init(PIO_VIDEO_ADDR, SM_conv, offs_prg1, &c_c);
    pio_sm_set_enabled(PIO_VIDEO_ADDR, SM_conv, true);

    //настройка PIO SM для вывода данных
    c_c = pio_get_default_sm_config();
    sm_config_set_wrap(&c_c, offs_prg0, offs_prg0 + (program_PIO_HDMI.length - 1));

    //настройка side set
    sm_config_set_sideset_pins(&c_c,beginHDMI_PIN_clk);
    sm_config_set_sideset(&c_c, 2,false,false);
    for (int i = 0; i < 2; i++) {
        pio_gpio_init(PIO_VIDEO, beginHDMI_PIN_clk + i);
        gpio_set_drive_strength(beginHDMI_PIN_clk + i, GPIO_DRIVE_STRENGTH_12MA);
        gpio_set_slew_rate(beginHDMI_PIN_clk + i, GPIO_SLEW_RATE_FAST);
    }

#if ZERO2
    pio_sm_set_consecutive_pindirs(PIO_VIDEO, SM_video, HDMI_BASE_PIN, 8, true);
    pio_sm_set_consecutive_pindirs(PIO_VIDEO_ADDR, SM_conv, HDMI_BASE_PIN, 8, true);

    uint64_t mask64 = (uint64_t)(3u << beginHDMI_PIN_clk);
    pio_sm_set_pins_with_mask64(PIO_VIDEO, SM_video, mask64, mask64);
    pio_sm_set_pindirs_with_mask64(PIO_VIDEO, SM_video, mask64, mask64);
#else
    pio_sm_set_pins_with_mask(PIO_VIDEO, SM_video, 3u << beginHDMI_PIN_clk, 3u << beginHDMI_PIN_clk);
    pio_sm_set_pindirs_with_mask(PIO_VIDEO, SM_video, 3u << beginHDMI_PIN_clk, 3u << beginHDMI_PIN_clk);
#endif

    for (int i = 0; i < 6; i++) {
        gpio_set_slew_rate(beginHDMI_PIN_data + i, GPIO_SLEW_RATE_FAST);
        pio_gpio_init(PIO_VIDEO, beginHDMI_PIN_data + i);
        gpio_set_drive_strength(beginHDMI_PIN_data + i, GPIO_DRIVE_STRENGTH_12MA);
        gpio_set_slew_rate(beginHDMI_PIN_data + i, GPIO_SLEW_RATE_FAST);
    }
    pio_sm_set_consecutive_pindirs(PIO_VIDEO, SM_video, beginHDMI_PIN_data, 6, true);
    sm_config_set_out_pins(&c_c, beginHDMI_PIN_data, 6);

    sm_config_set_out_shift(&c_c, true, true, 30);
    sm_config_set_fifo_join(&c_c, PIO_FIFO_JOIN_TX);

    int hdmi_hz = graphics_get_video_mode(get_video_mode()).freq;
    sm_config_set_clkdiv(&c_c, (clock_get_hz(clk_sys) / 252000000.0f) * (60 / hdmi_hz));
    pio_sm_init(PIO_VIDEO, SM_video, offs_prg0, &c_c);
    pio_sm_set_enabled(PIO_VIDEO, SM_video, true);

    //настройки DMA
    dma_lines[0] = &conv_color[1024];
    dma_lines[1] = &conv_color[1124];

    //основной рабочий канал
    dma_channel_config cfg_dma = dma_channel_get_default_config(dma_chan);
    channel_config_set_transfer_data_size(&cfg_dma, DMA_SIZE_8);
    channel_config_set_chain_to(&cfg_dma, dma_chan_ctrl);
    channel_config_set_high_priority(&cfg_dma, true);

    channel_config_set_read_increment(&cfg_dma, true);
    channel_config_set_write_increment(&cfg_dma, false);


    uint dreq = DREQ_PIO1_TX0 + SM_conv;
    if (PIO_VIDEO_ADDR == pio0) dreq = DREQ_PIO0_TX0 + SM_conv;

    channel_config_set_dreq(&cfg_dma, dreq);

    dma_channel_configure(
        dma_chan,
        &cfg_dma,
        &PIO_VIDEO_ADDR->txf[SM_conv],
        &dma_lines[0][0],
        400,
        false
    );

    //контрольный канал для основного
    cfg_dma = dma_channel_get_default_config(dma_chan_ctrl);
    channel_config_set_transfer_data_size(&cfg_dma, DMA_SIZE_32);
    channel_config_set_chain_to(&cfg_dma, dma_chan);
    channel_config_set_high_priority(&cfg_dma, true);

    channel_config_set_read_increment(&cfg_dma, false);
    channel_config_set_write_increment(&cfg_dma, false);

    DMA_BUF_ADDR[0] = &dma_lines[0][0];
    DMA_BUF_ADDR[1] = &dma_lines[1][0];

    dma_channel_configure(
        dma_chan_ctrl,
        &cfg_dma,
        &dma_hw->ch[dma_chan].read_addr,
        &DMA_BUF_ADDR[0],
        1,
        false
    );

    //канал - конвертер палитры

    cfg_dma = dma_channel_get_default_config(dma_chan_pal_conv);
    channel_config_set_transfer_data_size(&cfg_dma, DMA_SIZE_32);
    channel_config_set_chain_to(&cfg_dma, dma_chan_pal_conv_ctrl);
    channel_config_set_high_priority(&cfg_dma, true);

    channel_config_set_read_increment(&cfg_dma, true);
    channel_config_set_write_increment(&cfg_dma, false);

    dreq = DREQ_PIO1_TX0 + SM_video;
    if (PIO_VIDEO == pio0) dreq = DREQ_PIO0_TX0 + SM_video;

    channel_config_set_dreq(&cfg_dma, dreq);

    dma_channel_configure(
        dma_chan_pal_conv,
        &cfg_dma,
        &PIO_VIDEO->txf[SM_video],
        &conv_color[0],
        4,
        false
    );

    //канал управления конвертером палитры

    cfg_dma = dma_channel_get_default_config(dma_chan_pal_conv_ctrl);
    channel_config_set_transfer_data_size(&cfg_dma, DMA_SIZE_32);
    channel_config_set_chain_to(&cfg_dma, dma_chan_pal_conv);
    channel_config_set_high_priority(&cfg_dma, true);

    channel_config_set_read_increment(&cfg_dma, false);
    channel_config_set_write_increment(&cfg_dma, false);

    dreq = DREQ_PIO1_RX0 + SM_conv;
    if (PIO_VIDEO_ADDR == pio0) dreq = DREQ_PIO0_RX0 + SM_conv;

    channel_config_set_dreq(&cfg_dma, dreq);

    dma_channel_configure(
        dma_chan_pal_conv_ctrl,
        &cfg_dma,
        &dma_hw->ch[dma_chan_pal_conv].read_addr,
        &PIO_VIDEO_ADDR->rxf[SM_conv],
        1,
        true
    );

    //стартуем прерывание и канал
    if (VIDEO_DMA_IRQ == DMA_IRQ_0) {
        dma_channel_acknowledge_irq0(dma_chan_ctrl);
        dma_channel_set_irq0_enabled(dma_chan_ctrl, true);
    }
    else {
        dma_channel_acknowledge_irq1(dma_chan_ctrl);
        dma_channel_set_irq1_enabled(dma_chan_ctrl, true);
    }

    if (!g_defer_irq_to_core1) {
        irq_set_exclusive_handler_DMA_core1();
    }

    dma_start_channel_mask((1u << dma_chan_ctrl));

    return true;
};

void graphics_set_palette_hdmi(uint8_t i, uint32_t color888) {
    palette[i] = color888 & 0x00ffffff;

    // For HDMI sync control indices (240-243), defer the nearest-color
    // search: the game's PaletteSet writes 0..255 in order, so when
    // palette[240..243] arrives the upper font palette[244..255] is still
    // stale from the previous frame. Just remember the request and
    // recompute substitutes whenever any palette entry is set, so by the
    // time the *last* font entry lands, color_substitute[] is correct.
    if (i >= 240 && i <= 243) {
        // Recompute on subsequent calls below.
    }

    // After every palette write, refresh color_substitute[] for indices
    // 240..243 by finding their nearest colour in the current 244..255
    // font palette range. This converges to the correct substitute after
    // PaletteSet finishes a full pass.
    for (int k = 0; k < 4; k++) {
        uint32_t want = palette[240 + k];
        uint8_t  rW = (want >> 16) & 0xff;
        uint8_t  gW = (want >> 8) & 0xff;
        uint8_t  bW = want & 0xff;
        int best_match = 244 + k;
        int best_distance = 999999;
        for (int j = 244; j < 256; j++) {
            uint32_t c = palette[j];
            int dr = rW - (int)((c >> 16) & 0xff);
            int dg = gW - (int)((c >> 8)  & 0xff);
            int db = bW - (int)( c        & 0xff);
            int distance = dr*dr + dg*dg + db*db;
            if (distance < best_distance) {
                best_distance = distance;
                best_match = j;
            }
        }
        color_substitute[k] = best_match;
    }
    if (i >= 240 && i <= 243) return;

    uint64_t* conv_color64 = (uint64_t *)conv_color;
    const uint8_t R = (color888 >> 16) & 0xff;
    const uint8_t G = (color888 >> 8) & 0xff;
    const uint8_t B = (color888 >> 0) & 0xff;
    conv_color64[i * 2] = get_ser_diff_data(tmds_encoder(R), tmds_encoder(G), tmds_encoder(B));
    conv_color64[i * 2 + 1] = conv_color64[i * 2] ^ 0x0003ffffffffffffl;
};

#define RGB888(r, g, b) ((r<<16) | (g << 8 ) | b )

void graphics_init_hdmi() {
    // Initialize default palette with basic colors before hdmi_init.
    static const uint32_t default_colors[16] = {
        0x000000, 0xDD0033, 0x000099, 0xDD22DD,
        0x007722, 0x555555, 0x2222FF, 0x66AAFF,
        0x885500, 0xFF6600, 0xAAAAAA, 0xFF9988,
        0x11DD00, 0xFFFF00, 0x44FF99, 0xFFFFFF,
    };
    for (int i = 0; i < 16; i++) {
        palette[i] = default_colors[i];
    }
    for (int i = 16; i < 240; i++) {
        uint8_t gray = (i * 255) / 239;
        palette[i] = (gray << 16) | (gray << 8) | gray;
    }

    SM_video = pio_claim_unused_sm(PIO_VIDEO, true);
    SM_conv = pio_claim_unused_sm(PIO_VIDEO_ADDR, true);
    dma_chan_ctrl = dma_claim_unused_channel(true);
    dma_chan = dma_claim_unused_channel(true);
    dma_chan_pal_conv_ctrl = dma_claim_unused_channel(true);
    dma_chan_pal_conv = dma_claim_unused_channel(true);

    hdmi_init();
}

void graphics_set_bgcolor_hdmi(uint32_t color888) {
    graphics_set_palette_hdmi(255, color888);
};

void graphics_restore_sync_colors(void) {
    uint64_t* conv_color64 = (uint64_t *)conv_color;
    const uint16_t b0 = 0b1101010100;
    const uint16_t b1 = 0b0010101011;
    const uint16_t b2 = 0b0101010100;
    const uint16_t b3 = 0b1010101011;
    const int base_inx = BASE_HDMI_CTRL_INX;

    conv_color64[2 * base_inx + 0] = get_ser_diff_data(b0, b0, b3);
    conv_color64[2 * base_inx + 1] = get_ser_diff_data(b0, b0, b3);

    conv_color64[2 * (base_inx + 1) + 0] = get_ser_diff_data(b0, b0, b2);
    conv_color64[2 * (base_inx + 1) + 1] = get_ser_diff_data(b0, b0, b2);

    conv_color64[2 * (base_inx + 2) + 0] = get_ser_diff_data(b0, b0, b1);
    conv_color64[2 * (base_inx + 2) + 1] = get_ser_diff_data(b0, b0, b1);

    conv_color64[2 * (base_inx + 3) + 0] = get_ser_diff_data(b0, b0, b0);
    conv_color64[2 * (base_inx + 3) + 1] = get_ser_diff_data(b0, b0, b0);
}

// Wrappers for existing API
void graphics_init(g_out g_out) {
    graphics_init_hdmi();
}

void graphics_set_palette(uint8_t i, uint32_t color888) {
    graphics_set_palette_hdmi(i, color888);
}

void graphics_set_bgcolor(uint32_t color888) {
    graphics_set_bgcolor_hdmi(color888);
}

void startVIDEO(uint8_t vol) {
    // Stub
}

void graphics_set_defer_irq_to_core1(bool defer) {
    g_defer_irq_to_core1 = defer;
}

void graphics_init_irq_on_this_core(void) {
    irq_set_exclusive_handler(VIDEO_DMA_IRQ, dma_handler_HDMI);
    irq_set_priority(VIDEO_DMA_IRQ, 0);
    irq_set_enabled(VIDEO_DMA_IRQ, true);
}

void graphics_rebind_irq_to_current_core(void) {
    uint32_t save = save_and_disable_interrupts();

    irq_set_enabled(VIDEO_DMA_IRQ, false);

    if (VIDEO_DMA_IRQ == DMA_IRQ_0) {
        dma_channel_acknowledge_irq0(dma_chan_ctrl);
    } else {
        dma_channel_acknowledge_irq1(dma_chan_ctrl);
    }

    irq_set_exclusive_handler(VIDEO_DMA_IRQ, dma_handler_HDMI);
    irq_set_priority(VIDEO_DMA_IRQ, 0);
    irq_set_enabled(VIDEO_DMA_IRQ, true);

    restore_interrupts(save);
}

void set_palette(uint8_t n) {
    // Stub
}
