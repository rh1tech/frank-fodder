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
#include "board_config.h"
#include "HDMI.h"
#include "ps2.h"
#include "ps2kbd_wrapper.h"
extern stdio_driver_t stdio_usb;
}

// Wrapper run on Core 1: rebinds the HDMI DMA IRQ so it's serviced on Core 1
// (away from Core 0's Paula audio + Fodder game thread), then does the
// regular Interrupt_Sim work.
static void core1_with_hdmi_irq(void) {
    graphics_init_irq_on_this_core();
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

    // Bind HDMI DMA IRQ to Core 1 instead of Core 0. Core 0 runs the game
    // loop, audio fill IRQ, USB CDC, and SD card I/O — any of which can
    // delay the HDMI scanline IRQ enough to cause a moving black bar.
    // Core 1 only runs Interrupt_Sim so HDMI timing is deterministic there.
    graphics_set_defer_irq_to_core1(true);

    g_Fodder->Prepare(params);
    printf("[fodder] Prepare done\n"); sleep_ms(50);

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

    multicore_launch_core1(core1_with_hdmi_irq);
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
