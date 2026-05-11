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
 * frank-fodder - RP2350 Port
 * Main entry point: clock, PSRAM, and peripheral initialization
 */

#include "pico/stdlib.h"
#include "hardware/vreg.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/watchdog.h"
#include "pico/multicore.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "psram_init.h"
#include "board_config.h"
#include "hardware/pio.h"
#include "ff.h"
#include "HDMI.h"
#include "frank_fodder_welcome.h"
#ifdef USB_HID_ENABLED
#include "pico/time.h"
#endif

#ifndef HDMI_W
#define HDMI_W 320
#endif
#ifndef HDMI_H
#define HDMI_H 240
#endif

extern uint8_t __psram_data_start__;
extern uint8_t __psram_data_end__;
extern uint8_t __psram_data_load__;
extern uint8_t __psram_bss_start__;
extern uint8_t __psram_bss_end__;

static void init_psram_sections(void) {
    const size_t data_size = (size_t)(&__psram_data_end__ - &__psram_data_start__);
    if (data_size > 0) {
        memcpy(&__psram_data_start__, &__psram_data_load__, data_size);
    }

    const size_t bss_size = (size_t)(&__psram_bss_end__ - &__psram_bss_start__);
    if (bss_size > 0) {
        memset(&__psram_bss_start__, 0, bss_size);
    }
}

/*
 * C++ static constructors allocate before main(). If SRAM is exhausted, the
 * malloc wrapper spills to PSRAM, so the PSRAM controller and heap must already
 * exist before .init_array runs. Keep this tiny and avoid stdio here.
 */
static void check_crash_info(void);  /* forward declaration */
static volatile uint32_t __attribute__((section(".uninitialized_data"))) crash_info[12]; /* forward - also defined below */

static volatile uint32_t __attribute__((section(".uninitialized_data"))) boot_count;

static void __attribute__((used)) psram_preinit(void) {
    /* Minimal preinit: boot counter and crash info only.
     * PSRAM init is deferred to main() after the clock is set to the
     * target frequency — matching the frank-msx pattern exactly.
     * No PSRAM linker sections (.psram_bss/.psram_data) are in use. */
    boot_count++;
}

__attribute__((used, section(".preinit_array")))
static void (*_psram_preinit_entry)(void) = psram_preinit;

/* Declared in fodder_rp2350.cpp */
extern void fodder_rp2350_main(void);

#ifndef FLASH_MAX_FREQ_MHZ
#define FLASH_MAX_FREQ_MHZ 66
#endif

static void __no_inline_not_in_flash_func(set_flash_timings)(int cpu_mhz) {
    const int clock_hz = cpu_mhz * 1000000;
    const int max_flash_freq = FLASH_MAX_FREQ_MHZ * 1000000;

    int divisor = (clock_hz + max_flash_freq - (max_flash_freq >> 4) - 1) / max_flash_freq;
    if (divisor == 1 && clock_hz >= 166000000) {
        divisor = 2;
    }

    int rxdelay = divisor;
    if (clock_hz / divisor > 100000000 && clock_hz >= 166000000) {
        rxdelay += 1;
    }

    qmi_hw->m[0].timing = 0x60007000 |
                          rxdelay << QMI_M0_TIMING_RXDELAY_LSB |
                          divisor << QMI_M0_TIMING_CLKDIV_LSB;
}

/* Crash info survives soft reset in uninitialized RAM.
 * [0] = magic: 0xDEADBEEF = HardFault, 0xDEADCAFE = panic
 * [1] = PC (HardFault) or caller LR (panic)
 * [2] = LR (HardFault) or fmt pointer (panic, in flash)
 * [3] = R0 (HardFault) or core number (panic)
 * [4..8] = HardFault registers
 */
/* crash_info declared near top of file (before preinit) */

/*
 * __wrap_panic — intercept SDK panic() to save crash info for next boot.
 * printf may not work from Core 1 or at fault priority, so we save to
 * crash_info and let check_crash_info() print on the next boot.
 *
 * TinyUSB panics with "Can't continue xfer on inactive ep" when the host
 * serial port disconnects during a CDC transfer.  This is harmless — we
 * suppress it instead of crashing the whole game.
 */
#include <stdarg.h>
#include <string.h>
void __real_panic(const char *fmt, ...);

void __attribute__((noreturn)) __wrap_panic(const char *fmt, ...) {
    /* Suppress known-harmless TinyUSB panics. The CDC stack trips on
     * "inactive ep" when the host serial port disconnects mid-transfer;
     * the host stack has its own family of asserts during enumeration
     * (hub power glitches, descriptor races, etc.) that we don't want
     * to crash the game over either. Can't return — panic() is
     * noreturn, the compiler omits code after the call — so we park
     * this core in a tight loop. If Core 1 hits it, Core 0 keeps
     * running. */
    if (fmt && (strstr(fmt, "inactive ep") ||
                strstr(fmt, "Host") ||
                strstr(fmt, "HCD") ||
                strstr(fmt, "tuh") ||
                strstr(fmt, "EP"))) {
        while (1) tight_loop_contents();
    }

    /* Save info for next boot */
    void *lr;
    __asm volatile("mov %0, lr" : "=r"(lr));
    crash_info[0] = 0xDEADCAFE;
    crash_info[1] = (uint32_t)(uintptr_t)lr;
    crash_info[2] = (uint32_t)(uintptr_t)fmt;  /* string literal in flash, survives reboot */
    crash_info[3] = get_core_num();

    /* Best-effort print (works on Core 0 at thread priority) */
    printf("\n*** PANIC on core %u ***\n", (unsigned)crash_info[3]);
    if (fmt) {
        va_list args;
        va_start(args, fmt);
        vprintf(fmt, args);
        va_end(args);
        printf("\n");
    }
    printf("panic caller LR=0x%08x\n", (unsigned)(uintptr_t)lr);
    fflush(stdout);
    sleep_ms(500);  /* let USB drain */
    watchdog_reboot(0, 0, 100);
    while (1) tight_loop_contents();
}

/*
 * __wrap_abort — intercept abort() from uncaught C++ exceptions.
 * abort() → _exit() → __breakpoint → HardFault, which can't print.
 * We save crash info and reboot cleanly.
 */
void __real_abort(void);

void __attribute__((noreturn)) __wrap_abort(void) {
    void *lr;
    __asm volatile("mov %0, lr" : "=r"(lr));
    crash_info[0] = 0xDEADF00D;  /* magic for abort */
    crash_info[1] = (uint32_t)(uintptr_t)lr;
    crash_info[2] = 0;
    crash_info[3] = get_core_num();

    printf("\n*** ABORT on core %u ***\n", (unsigned)crash_info[3]);
    printf("abort caller LR=0x%08x\n", (unsigned)(uintptr_t)lr);
    fflush(stdout);
    sleep_ms(500);
    watchdog_reboot(0, 0, 100);
    while (1) tight_loop_contents();
}

void __attribute__((used)) HardFault_Handler_C(uint32_t *hardfault_args) {
    crash_info[0] = 0xDEADBEEF;
    crash_info[1] = hardfault_args[6]; /* PC */
    crash_info[2] = hardfault_args[5]; /* LR */
    crash_info[3] = hardfault_args[0]; /* R0 */
    crash_info[4] = hardfault_args[1]; /* R1 */
    crash_info[5] = *(volatile uint32_t*)0xE000ED28; /* CFSR */
    crash_info[6] = *(volatile uint32_t*)0xE000ED2C; /* HFSR */
    crash_info[7] = *(volatile uint32_t*)0xE000ED38; /* BFAR */
    uint32_t msp; __asm volatile("mrs %0, msp" : "=r"(msp));
    crash_info[8] = msp;
    /* Try to print crash info via serial (works if stdio was already initialized) */
    printf("\n*** HARDFAULT ***\n");
    printf("PC=0x%08x LR=0x%08x\n", (unsigned)crash_info[1], (unsigned)crash_info[2]);
    printf("CFSR=0x%08x HFSR=0x%08x BFAR=0x%08x\n",
           (unsigned)crash_info[5], (unsigned)crash_info[6], (unsigned)crash_info[7]);
    printf("MSP=0x%08x\n", (unsigned)crash_info[8]);
    /* USB IRQs are blocked at HardFault priority, so printf/fflush above won't
     * actually reach the host.  Reboot via watchdog so check_crash_info() can
     * print the saved data on the NEXT boot when USB is alive. */
    watchdog_reboot(0, 0, 500);  /* reboot in 500 ms */
    while (1) tight_loop_contents();
}

void __attribute__((naked, used)) isr_hardfault(void) {
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b HardFault_Handler_C\n"
    );
}

static void check_crash_info(void) {
    if (crash_info[0] == 0xDEADBEEF) {
        printf("\n*** PREVIOUS CRASH (HardFault) ***\n");
        printf("PC=0x%08x LR=0x%08x\n", (unsigned)crash_info[1], (unsigned)crash_info[2]);
        printf("R0=0x%08x R1=0x%08x\n", (unsigned)crash_info[3], (unsigned)crash_info[4]);
        printf("CFSR=0x%08x HFSR=0x%08x BFAR=0x%08x\n",
               (unsigned)crash_info[5], (unsigned)crash_info[6], (unsigned)crash_info[7]);
        printf("MSP=0x%08x\n", (unsigned)crash_info[8]);
        fflush(stdout);
        crash_info[0] = 0;
    } else if (crash_info[0] == 0xDEADCAFE) {
        printf("\n*** PREVIOUS CRASH (panic) ***\n");
        printf("Caller LR=0x%08x  Core=%u\n", (unsigned)crash_info[1], (unsigned)crash_info[3]);
        /* crash_info[2] is the format string pointer — still valid, it's in flash */
        const char *msg = (const char *)(uintptr_t)crash_info[2];
        if (msg) printf("Message: %s\n", msg);
        fflush(stdout);
        crash_info[0] = 0;
    } else if (crash_info[0] == 0xDEADF00D) {
        printf("\n*** PREVIOUS CRASH (abort) ***\n");
        printf("Caller LR=0x%08x  Core=%u\n", (unsigned)crash_info[1], (unsigned)crash_info[3]);
        fflush(stdout);
        crash_info[0] = 0;
    }
}

#ifdef USB_HID_ENABLED
extern void usbhid_task(void);
static bool usb_hid_pump_cb(repeating_timer_t *rt) {
    (void)rt;
    usbhid_task();
    return true;
}
#endif

int main(void) {
    /* Stay at the boot clock (~150 MHz) until PS/2 mouse is initialised.
     * The PS/2 host-to-device bit-bang protocol is timing-sensitive: at
     * 504 MHz our gpio_get poll loops outrun the device's CLK pulse
     * cadence and the mouse aborts the byte transmission. Doing init
     * at the slower boot clock matches what murmsnes effectively does
     * (its USB-wait loop runs at boot clock too). After the mouse is
     * in streaming mode the host only RECEIVES via PIO RX, which has
     * its own clkdiv and is unaffected by the CPU clock. */

    stdio_init_all();
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("\n======== BOOT #%u ========\n", (unsigned)boot_count);
    if (watchdog_caused_reboot()) {
        printf("*** WATCHDOG REBOOT (crash on previous boot) ***\n");
    }
    printf("\nfrank-fodder booting...\n");

#ifndef USB_HID_ENABLED
    /* USB CDC stdio is up — wait briefly so the host has a chance to
     * attach and capture the early boot log. With USB_HID we own the
     * USB controller in Host mode instead, so there is no CDC console
     * to wait for; skip the dots and start immediately. */
    printf("Waiting for USB...");
    for (int i = 0; i < 50; i++) {
        sleep_ms(100);
        printf(".");
    }
    printf("\n");
#endif
    printf("Boot clock: %lu Hz (PS/2 init runs here)\n",
           clock_get_hz(clk_sys));

    /* PS/2 keyboard + mouse init AT BOOT CLOCK.
     *
     * The PS/2 host-to-device protocol is bit-banged in software with
     * tight gpio_get loops polling for the device's CLK pulses. At
     * 504 MHz those loops execute fast enough that they outrun the
     * device's clock cadence, our gpio_get window slips past the
     * pulse, the device samples DATA at the wrong moment and aborts
     * the byte transmission.
     *
     * Doing the handshake at the slow boot clock (~150 MHz) gives the
     * loops natural slack so the protocol completes cleanly. After the
     * mouse is in streaming mode the host only RECEIVES bytes via the
     * PIO RX state machine, which has its own clkdiv calculated from
     * clk_sys at PIO init time — so any later overclock is fine. */
    {
        extern void ps2kbd_init(void);
        extern bool ps2_mouse_is_initialized(void);
        printf("Initializing PS/2 keyboard + mouse...\n");
        ps2kbd_init();
        printf("PS/2 mouse: %s\n",
               ps2_mouse_is_initialized() ? "ONLINE" : "NOT DETECTED");
    }

    /* 1. NOW overclock voltage + clock to the target speed. PS/2 mouse
     *    is already initialised and in streaming mode. */
#if CPU_CLOCK_MHZ > 252
    vreg_disable_voltage_limit();
    vreg_set_voltage(CPU_VOLTAGE);
    set_flash_timings(CPU_CLOCK_MHZ);
    sleep_ms(10);
    printf("Voltage set, flash timings set for %dMHz\n", CPU_CLOCK_MHZ);
#endif

    if (!set_sys_clock_khz(CPU_CLOCK_MHZ * 1000, false)) {
        printf("%dMHz unreachable, falling back to 252MHz\n", CPU_CLOCK_MHZ);
        set_sys_clock_khz(252 * 1000, true);
    }
    printf("System clock: %lu Hz\n", clock_get_hz(clk_sys));

    /* PIO RX clkdiv was calculated from the boot clock during ps2kbd_init.
     * After overclocking, recalculate so PS/2 receive timing remains
     * correct — without this, the PIO samples bytes too fast at 504 MHz
     * and we get frame errors. */
    {
        extern void ps2_mouse_recompute_pio_clkdiv(void);
        extern void ps2_kbd_recompute_pio_clkdiv(void);
        ps2_mouse_recompute_pio_clkdiv();
        ps2_kbd_recompute_pio_clkdiv();
    }

    /* 2. PSRAM — single init at the final clock speed (no preinit, no retime) */
    uint psram_pin = get_psram_pin();
    printf("Initializing PSRAM (CS pin %d)...\n", psram_pin);
    psram_init(psram_pin);
    printf("PSRAM initialized\n");

    /* Init PSRAM linker sections (currently empty, but kept for future use) */
    init_psram_sections();

    /* Create PSRAM dlmalloc heap */
    extern void psram_heap_auto_init(void);
    psram_heap_auto_init();
    printf("PSRAM heap ready\n");

    /* Show crash info from previous run if the hardfault handler saved any */
    check_crash_info();

#ifdef USB_HID_ENABLED
    /* Bring up TinyUSB Host so a USB keyboard/mouse can supplement the
     * PS/2 ones. CDC stdio is disabled in this build (Host and Device
     * can't both own the controller), so all debug output goes over UART. */
    {
        extern void usbhid_wrapper_init(void);
        printf("Initializing USB HID Host...\n");
        usbhid_wrapper_init();
    }

    /* Pump tuh_task() at ~1 kHz from a repeating alarm. The game's
     * EventCheck only runs at ~50 Hz, which is far too slow for USB
     * mouse reports — they queue up inside TinyUSB and the cursor
     * stutters / lags by a frame. Polling at 1 ms drains the queue
     * fast enough that movement feels real-time. tuh_task() itself
     * is short and runs in IRQ context here; the actual report
     * processing happens inside hid_app.c which only twiddles a
     * few volatile counters and a small key queue, so it's
     * IRQ-safe. */
    {
        static repeating_timer_t s_usb_timer;
        add_repeating_timer_us(-1000, usb_hid_pump_cb, NULL, &s_usb_timer);
    }
#endif

    printf("=== frank-fodder (Cannon Fodder) RP2350 ===\n");

    /* Bring HDMI up early so the welcome and SD-error screens have a
     * framebuffer to draw into. cWindow_RP2350::InitWindow is now a
     * no-op for HDMI bring-up — it just clears the framebuffer.
     *
     * graphics_init internally times the TMDS PIO clkdiv against
     * clock_get_hz(clk_sys), so it must run AFTER the overclock above. */
    graphics_init(g_out_HDMI);
    graphics_set_res(HDMI_W, HDMI_H);
    {
        uint8_t* fb = graphics_get_buffer();
        if (fb) memset(fb, 0, HDMI_W * HDMI_H);
    }

    /* Show the cold-boot welcome. Skippable with any keypress; capped
     * at ~30 s so a board left running in attract mode will eventually
     * advance to the SD mount on its own. */
    frank_fodder_show_welcome(30000u);

    /* Replace the welcome screen with a loading panel. The framebuffer
     * holds this image while we mount the SD card, init the audio I2S,
     * load plugins, switch to the retail Amiga version, decode hills.lbm
     * + pstuff.lbm into PSRAM, and play through the intro setup — none
     * of which write to the framebuffer until the game starts blitting
     * frames into the campaign-select. Without this, the user stares at
     * a black screen for several seconds. */
    frank_fodder_show_loading("LOADING...", "MOUNTING MICROSD CARD");

    /* Mount SD card */
    static FATFS fs;
    FRESULT fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        printf("SD card mount failed: %d\n", fr);
        char detail[64];
        snprintf(detail, sizeof(detail), "FATFS MOUNT FAILED (CODE %d)", fr);
        frank_fodder_show_sd_error(detail, "NO READABLE FILESYSTEM ON THE CARD.");
        /* Never returns. */
    }
    printf("SD card mounted\n");

    /* Change to game data directory */
    fr = f_chdir("/fodder");
    if (fr != FR_OK) {
        fr = f_chdir("/FODDER");
        if (fr != FR_OK) {
            printf("No /fodder directory on SD card (err %d)\n", fr);
            char detail[64];
            snprintf(detail, sizeof(detail), "/FODDER DIRECTORY MISSING (CODE %d)", fr);
            frank_fodder_show_sd_error(detail, "GAME DATA NOT FOUND ON THE CARD.");
            /* Never returns. */
        }
    }
    printf("Working directory: /fodder\n");

    printf("Calling fodder_rp2350_main\n");
    fflush(stdout);
    fodder_rp2350_main();

    printf("Game exited.\n");
    while (1) {
        tight_loop_contents();
    }

    return 0;
}
