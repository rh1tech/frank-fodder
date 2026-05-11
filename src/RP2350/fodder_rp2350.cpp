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
 * fodder_rp2350.cpp - RP2350 C++ entry point for frank-fodder
 *
 * Called from main.c after clocks, PSRAM, USB console, and SD card are ready.
 * Sets up the game objects, runs Interrupt_Sim on core1, and launches the main loop.
 *
 * Thread model:
 *   Core 0: main game loop (g_Fodder->Start())
 *   Core 1: sim interrupt thread (cFodder::Interrupt_Sim)
 */

#ifdef OPENFODDER_RP2350

#include "stdafx.hpp"
/* Window_RP2350, audio.h, audio_bridge not in stdafx — include explicitly */
#include "Window_RP2350.hpp"
#include "audio.h"
#include "audio_bridge.hpp"

extern "C" {
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "pico/stdio.h"
#include "hardware/irq.h"
#include "hardware/dma.h"
#include "board_config.h"
#include "HDMI.h"
#include "ps2.h"
#include "ps2kbd_wrapper.h"
#include "frank_fodder_welcome.h"
extern stdio_driver_t stdio_usb;
}

// Hand-off flag: Core 1 sets this after enabling the HDMI DMA IRQ for
// itself, signalling Core 0 that it is safe to disable its own copy
// without leaving the DMA chain unserviced.
static volatile bool g_core1_hdmi_irq_ready = false;

// Wrapper run on Core 1: takes over the HDMI DMA IRQ so it's serviced
// on Core 1 (away from Core 0's audio fill + game thread), then does
// the regular Interrupt_Sim work.
//
// main.c brought HDMI up early to draw the welcome and loading screens,
// so the DMA IRQ is currently enabled on Core 0. The hand-off must
// not leave a window where neither core services the IRQ — if the
// chain stalls even briefly, the TMDS PIO drains and the monitor
// drops sync. Sequence:
//
//   Core 1 here: enable IRQ (irq_set_enabled is per-core — Core 0 keeps
//                its copy enabled at this point, so the IRQ is now
//                handled twice per fire; ints0 is cleared on first
//                handler entry so the second core just no-ops).
//   Core 1 here: set the hand-off flag.
//   Core 0 in fodder_rp2350_main: spins on the flag, then disables IRQ
//                on Core 0 — at which point only Core 1 services it.
static void core1_with_hdmi_irq(void) {
    graphics_init_irq_on_this_core();
    __sync_synchronize();
    g_core1_hdmi_irq_ready = true;
    g_Fodder->Interrupt_Sim();
}

// ============================================================
// Core 1: sim interrupt wrapper
// ============================================================

static void interrupt_sim_core1_wrapper(void) {
    g_Fodder->Interrupt_Sim();
}

// ============================================================
// I2S audio init (called before constructing cSound_Amiga)
// ============================================================

static void rp2350_audio_init(void) {
    i2s_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.sample_freq    = 22050;
    cfg.channel_count  = 2;
    cfg.data_pin       = PICO_AUDIO_I2S_DATA_PIN;
    cfg.clock_pin_base = PICO_AUDIO_I2S_CLOCK_PIN_BASE;
    cfg.pio            = pio0;
    cfg.sm             = 0;
    cfg.volume         = 255;
    // Buffer size: ~40ms at 22050 Hz stereo = 880 frames. Larger buffer
    // → fewer audio fill IRQs → less flash XIP traffic from Paula synth →
    // more CPU left for the game thread. At the cost of ~30ms more audio
    // latency (imperceptible for a 50Hz game).
    cfg.dma_trans_count = 880;

    i2s_init(&cfg);
}

// ============================================================
// fodder_rp2350_main — called from main.c
// ============================================================

extern "C" void fodder_rp2350_main(void) {
    printf("[fodder] Creating game objects...\n"); sleep_ms(50);

    g_Debugger    = std::make_shared<cDebugger>();
    g_Window      = std::make_shared<cWindow_RP2350>();
    g_ResourceMan = std::make_shared<cResourceMan>();
    g_Fodder      = std::make_shared<cFodder>(g_Window);
    printf("[fodder] Game objects ready\n"); sleep_ms(50);

    auto params = std::make_shared<sFodderParameters>();
    // Run the full retail intro (title scroll + music + Legion message)
    // before reaching campaign-select. mDisableIntroVideo is still true
    // since we don't have the FFmpeg path on RP2350.
    params->mSkipIntro          = false;
    params->mMouseLocked        = true;
    params->mMouseSpeed         = 1.0f;
    params->mWindowMode         = false;
    params->mDefaultPlatform    = ePlatform::Amiga;
    params->mDefaultGame        = eGame::CF1;
    params->mDisableIntroVideo  = true;
    params->mDisableSound       = false;

    // Leave mCampaignName empty so Fodder::Start runs Campaign_Selection,
    // which lets the detected retail Amiga CD pick its own default campaign.
    // If only the XMAS demo is available, GetDemo() handles the fallback.

    // PS/2 was initialised in main() before SD mount and any other
    // peripheral activity, matching the murmsnes init order. See
    // src/RP2350/main.c.

    rp2350_audio_init();
    printf("[fodder] Audio initialised\n"); sleep_ms(50);

    // HDMI was brought up in main.c so the welcome and SD-error
    // screens have a framebuffer. The DMA IRQ is currently bound to
    // Core 0; we move it to Core 1 (away from the game thread, audio
    // fill IRQ, USB CDC, and SD card I/O) just before the multicore
    // launch below — see the irq_set_enabled hand-off there.

    // Loading panels held on the framebuffer through the long surface
    // allocations and asset decodes — without this the user stares at
    // a black screen for several seconds.
    frank_fodder_show_loading("LOADING...", "ALLOCATING SURFACES");
    g_Fodder->Prepare(params);
    printf("[fodder] Prepare done\n"); sleep_ms(50);
    frank_fodder_show_loading("LOADING...", "DECODING GAME ASSETS");

    /* ---- Pre-game diagnostics ---- */
    {
        auto avail = g_ResourceMan->GetAvailable();
        printf("[diag] %d versions available\n", (int)avail.size());
        for (auto* v : avail) {
            printf("[diag]   plat=%d game=%d rel=%d name=%s\n",
                   (int)v->mPlatform, (int)v->mGame, (int)v->mRelease, v->mName.c_str());
        }
        auto* retail = g_Fodder->mVersions->GetRetail(params->mDefaultPlatform, params->mDefaultGame);
        auto* demo   = g_Fodder->mVersions->GetDemo();
        printf("[diag] GetRetail=%p GetDemo=%p\n", (void*)retail, (void*)demo);
    }

    // Hand the HDMI DMA IRQ off to Core 1. main.c enabled it on Core 0
    // for the welcome and loading screens; the hand-off has to overlap
    // — disabling on Core 0 BEFORE Core 1 enables would leave the DMA
    // chain unserviced for the multicore-launch latency window, draining
    // the TMDS PIO and dropping HDMI sync.
    //
    // Order:
    //   1. Launch Core 1 (still has only Core 0 servicing the IRQ).
    //   2. Wait for Core 1 to enable IRQ on itself and raise the
    //      ready flag (now BOTH cores service it; harmless because
    //      ints0 is cleared on first entry).
    //   3. Disable IRQ on Core 0 (now only Core 1 services it).
    multicore_launch_core1(core1_with_hdmi_irq);

    // Bounded wait so a misbehaving Core 1 can't deadlock us.
    {
        const uint32_t deadline = time_us_32() + 200000;   // 200 ms
        while (!g_core1_hdmi_irq_ready) {
            if ((int32_t)(time_us_32() - deadline) >= 0) {
                printf("[fodder] WARN: Core1 HDMI IRQ ready timeout — keeping IRQ on Core 0\n");
                break;
            }
            tight_loop_contents();
        }
    }
    if (g_core1_hdmi_irq_ready) {
        irq_set_enabled(VIDEO_DMA_IRQ, false);
    }

    printf("[fodder] Core1 launched, entering main loop\n");
    fflush(stdout);
    sleep_ms(200);

    // USB stdio kept enabled to print [fps] each second.
    // stdio_set_driver_enabled(&stdio_usb, false);

    g_Fodder->Start();

    g_Fodder->mExit = true;
    sleep_ms(100);

    printf("[fodder] Game exited\n");
    while (true) tight_loop_contents();
}

#endif /* OPENFODDER_RP2350 */
