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
 * Window_RP2350.cpp - HDMI output + PS/2 keyboard/mouse for frank-fodder
 *
 * Rendering path:
 *   cSurface::mSurfaceBuffer  (8-bit indexed, game res)
 *   → letterboxed copy into the HDMI driver's single SRAM framebuffer
 *     returned by graphics_get_buffer()
 *   → HDMI indexed-color output (palette set via graphics_set_palette)
 *
 * Input path:
 *   PS/2 keyboard: ps2kbd_wrapper → Set2 → SDL scancode → cEvent
 *   PS/2 mouse:    ps2_mouse_get_state() → relative delta → cEvent
 */

#ifdef OPENFODDER_RP2350

#include "stdafx.hpp"
#include "Window_RP2350.hpp"
#include "Surface.hpp"
#include "Event.hpp"

#include "HDMI.h"
#include "ps2.h"
#include "ps2kbd_wrapper.h"
#include "board_config.h"
#include "audio.h"
#ifdef USB_HID_ENABLED
#include "usbhid.h"
#endif

extern "C" {
#include "pico/stdlib.h"
#include "pico/time.h"
#include "hardware/gpio.h"
}

namespace {
constexpr uint8_t kReservedPaletteFallback = 239;
// Static SRAM staging buffer for the HDMI handoff. RenderAt writes into
// this under the surface mutex; FrameEnd later copies it to the live HDMI
// framebuffer at vblank, outside the mutex. This decouples Core 0's
// vblank wait from Core 1's Interrupt_Redraw lock contention.
constexpr int kHdmiW = 320;
constexpr int kHdmiH = 240;
alignas(4) uint8_t gHdmiStaging[kHdmiW * kHdmiH];
volatile bool gStagingReady = false;
}

// ============================================================
// Duke3D scancode → SDL scancode translation
// ============================================================
//
// The PS/2 keyboard wrapper (drivers/ps2/ps2kbd_wrapper.c) was written
// for a Duke3D port and translates incoming Set 2 scancodes into
// Duke3D-style codes (sc_A=0x1E, sc_T=0x14, etc.) before queueing.
// Frank-fodder uses SDL HID-usage scancodes internally, so we translate
// the wrapper's Duke3D output back into SDL codes here.

static uint8_t kDuke3DToSdl[256];
static bool kDuke3DToSdlInitialised = false;

static void duke3d_to_sdl_init() {
    if (kDuke3DToSdlInitialised) return;
    memset(kDuke3DToSdl, 0, sizeof(kDuke3DToSdl));
    kDuke3DToSdl[0x01] = 0x29; // Escape
    kDuke3DToSdl[0x02] = 0x1e; // 1
    kDuke3DToSdl[0x03] = 0x1f; // 2
    kDuke3DToSdl[0x04] = 0x20; // 3
    kDuke3DToSdl[0x05] = 0x21; // 4
    kDuke3DToSdl[0x06] = 0x22; // 5
    kDuke3DToSdl[0x07] = 0x23; // 6
    kDuke3DToSdl[0x08] = 0x24; // 7
    kDuke3DToSdl[0x09] = 0x25; // 8
    kDuke3DToSdl[0x0a] = 0x26; // 9
    kDuke3DToSdl[0x0b] = 0x27; // 0
    kDuke3DToSdl[0x0c] = 0x2d; // -
    kDuke3DToSdl[0x0d] = 0x2e; // =
    kDuke3DToSdl[0x0e] = 0x2a; // Backspace
    kDuke3DToSdl[0x0f] = 0x2b; // Tab
    kDuke3DToSdl[0x10] = 0x14; // Q
    kDuke3DToSdl[0x11] = 0x1a; // W
    kDuke3DToSdl[0x12] = 0x08; // E
    kDuke3DToSdl[0x13] = 0x15; // R
    kDuke3DToSdl[0x14] = 0x17; // T
    kDuke3DToSdl[0x15] = 0x1c; // Y
    kDuke3DToSdl[0x16] = 0x18; // U
    kDuke3DToSdl[0x17] = 0x0c; // I
    kDuke3DToSdl[0x18] = 0x12; // O
    kDuke3DToSdl[0x19] = 0x13; // P
    kDuke3DToSdl[0x1a] = 0x2f; // [
    kDuke3DToSdl[0x1b] = 0x30; // ]
    kDuke3DToSdl[0x1c] = 0x28; // Return
    kDuke3DToSdl[0x1d] = 0xe0; // LCtrl
    kDuke3DToSdl[0x1e] = 0x04; // A
    kDuke3DToSdl[0x1f] = 0x16; // S
    kDuke3DToSdl[0x20] = 0x07; // D
    kDuke3DToSdl[0x21] = 0x09; // F
    kDuke3DToSdl[0x22] = 0x0a; // G
    kDuke3DToSdl[0x23] = 0x0b; // H
    kDuke3DToSdl[0x24] = 0x0d; // J
    kDuke3DToSdl[0x25] = 0x0e; // K
    kDuke3DToSdl[0x26] = 0x0f; // L
    kDuke3DToSdl[0x27] = 0x33; // ;
    kDuke3DToSdl[0x28] = 0x34; // '
    kDuke3DToSdl[0x29] = 0x35; // `
    kDuke3DToSdl[0x2a] = 0xe1; // LShift
    kDuke3DToSdl[0x2b] = 0x31; // backslash
    kDuke3DToSdl[0x2c] = 0x1d; // Z
    kDuke3DToSdl[0x2d] = 0x1b; // X
    kDuke3DToSdl[0x2e] = 0x06; // C
    kDuke3DToSdl[0x2f] = 0x19; // V
    kDuke3DToSdl[0x30] = 0x05; // B
    kDuke3DToSdl[0x31] = 0x11; // N
    kDuke3DToSdl[0x32] = 0x10; // M
    kDuke3DToSdl[0x33] = 0x36; // ,
    kDuke3DToSdl[0x34] = 0x37; // .
    kDuke3DToSdl[0x35] = 0x38; // /
    kDuke3DToSdl[0x36] = 0xe5; // RShift
    kDuke3DToSdl[0x37] = 0x55; // KP *
    kDuke3DToSdl[0x38] = 0xe2; // LAlt
    kDuke3DToSdl[0x39] = 0x2c; // Space
    kDuke3DToSdl[0x3a] = 0x39; // CapsLock
    kDuke3DToSdl[0x3b] = 0x3a; // F1
    kDuke3DToSdl[0x3c] = 0x3b; // F2
    kDuke3DToSdl[0x3d] = 0x3c; // F3
    kDuke3DToSdl[0x3e] = 0x3d; // F4
    kDuke3DToSdl[0x3f] = 0x3e; // F5
    kDuke3DToSdl[0x40] = 0x3f; // F6
    kDuke3DToSdl[0x41] = 0x40; // F7
    kDuke3DToSdl[0x42] = 0x41; // F8
    kDuke3DToSdl[0x43] = 0x42; // F9
    kDuke3DToSdl[0x44] = 0x43; // F10
    kDuke3DToSdl[0x57] = 0x44; // F11
    kDuke3DToSdl[0x58] = 0x45; // F12
    kDuke3DToSdl[0x59] = 0x48; // Pause
    kDuke3DToSdl[0xc8] = 0x52; // Up
    kDuke3DToSdl[0xd2] = 0x49; // Insert
    kDuke3DToSdl[0xd3] = 0x4c; // Delete
    kDuke3DToSdl[0xc7] = 0x4a; // Home
    kDuke3DToSdl[0xcf] = 0x4d; // End
    kDuke3DToSdl[0xc9] = 0x4b; // PgUp
    kDuke3DToSdl[0xd1] = 0x4e; // PgDn
    kDuke3DToSdl[0xb8] = 0xe6; // RAlt
    kDuke3DToSdl[0x9d] = 0xe4; // RCtrl
    kDuke3DToSdl[0xb5] = 0x54; // KP /
    kDuke3DToSdl[0x9c] = 0x58; // KP Enter
    kDuke3DToSdl[0xd0] = 0x51; // Down
    kDuke3DToSdl[0xcb] = 0x50; // Left
    kDuke3DToSdl[0xcd] = 0x4f; // Right
    kDuke3DToSdlInitialised = true;
}

// ============================================================
// Constructor / Destructor
// ============================================================

cWindow_RP2350::cWindow_RP2350() {
    duke3d_to_sdl_init();
    mMouseX = HDMI_W / 2.0f;
    mMouseY = HDMI_H / 2.0f;
    mMouseButtons = 0;

    mOriginalResolution.mWidth  = HDMI_W;
    mOriginalResolution.mHeight = HDMI_H;
    mScreenSize.mWidth  = HDMI_W;
    mScreenSize.mHeight = HDMI_H;
    mWindowMode = false;
    mHasFocus = true;
}

cWindow_RP2350::~cWindow_RP2350() {
    // The HDMI driver owns the framebuffer.
}

// ============================================================
// InitWindow
// ============================================================

bool cWindow_RP2350::InitWindow(const std::string& pWindowTitle) {
    (void)pWindowTitle;

    // PS/2 was initialised in fodder_rp2350_main BEFORE audio + HDMI
    // came online — the mouse bit-bang protocol is sensitive to
    // simultaneous PIO activity on the same instance, so the order
    // matters and is enforced there.
    //
    // HDMI is now initialised in main.c so the welcome and SD-error
    // screens can paint before any game objects exist. Re-running
    // graphics_init here would re-claim PIO state machines and DMA
    // channels that are already in use, so we just use the existing
    // framebuffer.
    //
    // We deliberately do NOT clear the framebuffer here — fodder_rp2350.cpp
    // paints a "loading..." panel before Prepare so the user sees a
    // stable image while plugins, version data, and the intro setup
    // load. Wiping the framebuffer here would hide that panel until
    // the campaign-select draws its first frame.
    uint8_t* fb = graphics_get_buffer();
    printf("HDMI framebuffer: %p (SRAM, single buffer)\n", (void*)fb);

    printf("Window initialized: HDMI %dx%d, PS/2 keyboard + mouse\n", HDMI_W, HDMI_H);
    return true;
}

// ============================================================
// EventCheck - poll PS/2 and build event list
// ============================================================

void cWindow_RP2350::EventCheck() {
    mEvents.clear();

    // Push a focus event the first time around so cFodder::mWindow_Focus
    // is set true. The desktop SDL build flips it on WINDOW_FOCUS_GAINED
    // events; we have none here.
    static bool focus_pushed = false;
    if (!focus_pushed) {
        cEvent fev;
        fev.mType     = eEvent_Focus;
        fev.mHasFocus = true;
        mEvents.push_back(fev);
        focus_pushed = true;
    }

    // --- Keyboard ---
    // ps2kbd_get_key returns Duke3D-style scancodes (the wrapper was
    // originally written for a Duke3D port). Translate to SDL HID
    // usage scancodes which is what the rest of the game expects.
    ps2kbd_tick();

    int pressed;
    unsigned char raw_key;
    while (ps2kbd_get_key(&pressed, &raw_key)) {
        uint8_t sdl_sc = kDuke3DToSdl[raw_key];
        if (sdl_sc == 0) continue;

        cEvent ev;
        ev.mType   = pressed ? eEvent_KeyDown : eEvent_KeyUp;
        ev.mButton = (unsigned int)sdl_sc;
        mEvents.push_back(ev);
    }

#ifdef USB_HID_ENABLED
    // USB HID keyboard. The driver returns Usage-Page-0x07 codes, which
    // are exactly the SDL HID-usage scancodes the game already speaks,
    // so no Duke3D translation table is needed. Modifier pseudocodes
    // 0xE0/E1/E2 from hid_app.c also match SDL_SCANCODE_L{CTRL,SHIFT,ALT}.
    // tuh_task() is pumped from the repeating-alarm timer in main.c at
    // ~1 kHz, so we don't call usbhid_task() here — the queue is
    // already drained.
    {
        uint8_t hid_kc;
        int down;
        while (usbhid_get_key_action(&hid_kc, &down)) {
            cEvent ev;
            ev.mType   = down ? eEvent_KeyDown : eEvent_KeyUp;
            ev.mButton = (unsigned int)hid_kc;
            mEvents.push_back(ev);
        }
    }
#endif

    // --- Mouse ---
    // Always read state, even if no motion — a button click without
    // any cursor movement still needs to fire a button event. The
    // previous gate (only emit events if has_data was true) dropped
    // every still-cursor click and made the mouse feel unresponsive.
    int16_t dx, dy;
    int8_t  wheel;
    uint8_t buttons;
    (void)ps2_mouse_get_state(&dx, &dy, &wheel, &buttons);

#ifdef USB_HID_ENABLED
    // Merge USB mouse on top of PS/2: deltas add, buttons OR. The game
    // sees one logical mouse regardless of which port the user plugged
    // their device into. Y is already inverted inside the USB driver
    // (hid_app.c negates report->y), matching ps2_mouse_get_state.
    //
    // tuh_task() is now pumped at ~1 kHz from a repeating alarm in
    // main.c, so by the time we read the accumulator here it already
    // holds a full frame's worth of per-millisecond deltas summed
    // up. No extra scale factor is needed — pass the deltas through
    // 1:1, same as the PS/2 path. PS/2 stays untouched either way.
    {
        usbhid_mouse_state_t um;
        usbhid_get_mouse_state(&um);
        int32_t sx = (int32_t)dx + (int32_t)um.dx;
        int32_t sy = (int32_t)dy + (int32_t)um.dy;
        if (sx >  32767) sx =  32767;
        if (sx < -32768) sx = -32768;
        if (sy >  32767) sy =  32767;
        if (sy < -32768) sy = -32768;
        dx = (int16_t)sx;
        dy = (int16_t)sy;
        if (um.wheel != 0 && wheel == 0) wheel = um.wheel;
        buttons = (uint8_t)(buttons | (um.buttons & 0x07));
    }
#endif

    bool moved = (dx != 0) || (dy != 0);
    if (moved) {
        // Accumulate absolute position (clamped to display)
        mMouseX += (float)dx;
        mMouseY -= (float)dy;  // PS/2 Y is inverted vs screen Y
        if (mMouseX < 0.0f) mMouseX = 0.0f;
        if (mMouseY < 0.0f) mMouseY = 0.0f;
        if (mMouseX >= HDMI_W) mMouseX = (float)(HDMI_W - 1);
        if (mMouseY >= HDMI_H) mMouseY = (float)(HDMI_H - 1);

        cEvent ev;
        ev.mType = eEvent_MouseMove;
        ev.mPosition         = cPosition((int)mMouseX, (int)mMouseY);
        ev.mPositionRelative = cPosition((int)dx, -(int)dy);
        mEvents.push_back(ev);
    }

    // Pull edge masks the driver latched since last frame. These cover
    // the case where the user tapped the button so quickly that
    // press+release both happened entirely inside one game frame —
    // the level-only ps2_mouse_get_state() above would see no change
    // (button is still 0) and we'd drop the click. Edges always fire,
    // then we resync mMouseButtons to the current level afterwards.
    uint8_t edge_pressed = 0, edge_released = 0;
    ps2_mouse_consume_button_edges(&edge_pressed, &edge_released);

    auto emit_button = [&](uint8_t mask, bool down, int sdl_button) {
        cEvent bev;
        if (mask == 0x01) {
            bev.mType = down ? eEvent_MouseLeftDown : eEvent_MouseLeftUp;
        } else if (mask == 0x02) {
            bev.mType = down ? eEvent_MouseRightDown : eEvent_MouseRightUp;
        } else {
            return;
        }
        bev.mButton = (unsigned int)sdl_button;
        bev.mPosition = cPosition((int)mMouseX, (int)mMouseY);
        bev.mButtonCount = 1;
        mEvents.push_back(bev);
    };

    // 1) Edges latched by the driver (covers ultra-short taps).
    if (edge_pressed  & 0x01) emit_button(0x01, true,  1);
    if (edge_released & 0x01) emit_button(0x01, false, 1);
    if (edge_pressed  & 0x02) emit_button(0x02, true,  3);
    if (edge_released & 0x02) emit_button(0x02, false, 3);

    // 2) Level changes vs the last frame's reported state. This catches
    //    the steady-state "still held" / "still released" transitions
    //    that survive across a frame boundary without a sandwiched
    //    edge, e.g. a button held longer than one frame.
    uint8_t changed = mMouseButtons ^ buttons;
    if (changed & 0x01) {
        // If the driver already latched the matching edge above, skip
        // it here so we don't emit duplicate events.
        bool down = (buttons & 0x01) != 0;
        uint8_t already = down ? (edge_pressed & 0x01)
                               : (edge_released & 0x01);
        if (!already) emit_button(0x01, down, 1);
    }
    if (changed & 0x02) {
        bool down = (buttons & 0x02) != 0;
        uint8_t already = down ? (edge_pressed & 0x02)
                               : (edge_released & 0x02);
        if (!already) emit_button(0x02, down, 3);
    }

    if (wheel != 0) {
        cEvent wev;
        wev.mType = eEvent_MouseWheel;
        wev.mPosition = cPosition(0, (int)wheel);
        mEvents.push_back(wev);
    }

    mMouseButtons = buttons;
}

// ============================================================
// RenderAt - blit surface buffer to HDMI
// ============================================================

void cWindow_RP2350::RenderAt(cSurface* pImage) {
    if (!pImage) return;

    const uint8_t* src = pImage->GetSurfaceBuffer();
    if (!src) return;

    // FPS counter: kept off the serial log by default. Define
    // OPENFODDER_RP2350_PROFILE_FPS to re-enable.
#ifdef OPENFODDER_RP2350_PROFILE_FPS
    static uint32_t fps_count = 0;
    static uint32_t fps_last_us = 0;
    static uint32_t fps_value = 0;
    fps_count++;
    uint32_t now_us = time_us_32();
    if (fps_last_us == 0) fps_last_us = now_us;
    if ((now_us - fps_last_us) >= 1000000u) {
        fps_value = fps_count;
        printf("[fps] %lu fps\n", (unsigned long)fps_value);
        fps_count = 0;
        fps_last_us = now_us;
    }
#endif

    // Update HDMI palette from surface palette, but only entries that
    // actually changed. All palette decoders (DecodePalette /
    // LoadPalette_Amiga / CMAP) emit 8-bit channel values, so values
    // pass through unchanged below the TMDS reserved range.
    //
    // The HDMI driver reserves indices 0xf0..0xf3 as TMDS sync-control
    // codes and substitutes them at scan-out with the nearest color in
    // 0xf4..0xff. The game's source pixels use 0xf1 (letter body),
    // 0xf2 (AA), 0xf3 (darker AA), and 0xf4 (drop shadow). To keep
    // text legible during palette fades we mirror the live values of
    // 0xf1..0xf3 into 0xff/0xfe/0xfd respectively, so the substitute
    // lookup lands on a matching colour. 0xf0 is unused by the game so
    // we leave it black.
    auto pack888 = [](const cPalette& p) -> uint32_t {
        return ((uint32_t)p.mRed << 16) |
               ((uint32_t)p.mGreen << 8) |
                (uint32_t)p.mBlue;
    };

    const cPalette* pal = pImage->GetPalette();
    {
        static uint32_t last_palette[256] = { 0 };
        static bool first = true;
        for (size_t i = 0; i < g_MaxColors; i++) {
            uint32_t c;
            if (i == 0xf0) {
                c = 0u;
            } else if (i == 0xff) {
                c = pack888(pal[0xf1]);     // mirror letter body
            } else if (i == 0xfe) {
                c = pack888(pal[0xf2]);     // mirror AA
            } else if (i == 0xfd) {
                c = pack888(pal[0xf3]);     // mirror darker AA
            } else {
                c = pack888(pal[i]);
            }
            if (first || c != last_palette[i]) {
                graphics_set_palette((uint8_t)i, c);
                last_palette[i] = c;
            }
        }
        first = false;
    }


    // Wait for vblank, then blit directly to graphics_buffer. The wait is
    // back inside the surface mutex (so Core 1 stalls briefly during
    // vblank wait), but in practice the blit completes during the vblank
    // window and the cycle ends up faster than the staging-buffer split.
    hdmi_wait_for_vblank();

    uint8_t* dst = graphics_get_buffer();
    if (!dst) return;
    const int srcW = (int)pImage->GetWidth();
    const int srcH = (int)pImage->GetHeight();

    const int dstW = HDMI_W;
    const int dstH = HDMI_H;

    if (srcW == dstW && srcH == dstH) {
        memcpy(dst, src, (size_t)(dstW * dstH));
    } else {
        // The cSurface backing buffer is always oversized (e.g. 352x364)
        // but only the top-left mScreenSize area carries the live frame;
        // everything below is leftover. Letterbox the logical screen into
        // the 320x240 HDMI buffer, centred horizontally and vertically.
        memset(dst, 0, (size_t)(dstW * dstH));

        // Letterbox the logical screen into the 320x240 HDMI buffer.
        //
        // Two regimes:
        //  - Short screens (logH <= 240): centre vertically; skip the
        //    first kTopSrcSkip rows so the snow/sprite content above
        //    the OPEN FODDER title bar is never written to HDMI (a
        //    post-copy memset would race the scan-out DMA).
        //  - Tall screens (logH > 240, e.g. intros at 260): drop the
        //    snow mask and crop equally from top and bottom so the
        //    centred logo art (CANNON FODDER poppy, A VIRGIN
        //    PUBLICATION) keeps both ends visible.
        const int gameW = 320;
        const int gameH = 240;
        const int kTopSrcSkip = 16;

        // Logical screen size (set per-screen via SetScreenSize), not
        // the full surface size. Using srcH would include the unused
        // rows below the rendered area and pull garbage onto HDMI.
        const int logW = (mScreenSize.mWidth > 0) ? mScreenSize.mWidth : srcW;
        const int logH = (mScreenSize.mHeight > 0) ? mScreenSize.mHeight : srcH;

        int xCrop = (srcW - gameW) / 2;        // 16 for 352
        if (xCrop < 0) xCrop = 0;

        const int srcAvailW = (logW < (srcW - xCrop)) ? logW : (srcW - xCrop);
        int colsToCopy = (srcAvailW < gameW) ? srcAvailW : gameW;

        if (mScaleFitRows > 0) {
            // Caller has opted into scale-fit and supplied the actual
            // content height (e.g. cftitle.raw is 320x257). Map those
            // source rows into the full 240-row HDMI frame via
            // nearest-neighbour decimation.
            //
            // Load_And_Draw_Image (Graphics_Amiga.cpp:414-415) draws
            // images with a +16 row vertical offset, so the actual
            // content lives in surface rows kTopSrcSkip..kTopSrcSkip+
            // mScaleFitRows. Skipping kTopSrcSkip aligns the scaled
            // output with the source content.
            const int srcRows = mScaleFitRows;
            for (int dy = 0; dy < gameH; dy++) {
                int sy = (dy * srcRows) / gameH;
                if (sy >= srcRows) sy = srcRows - 1;
                const uint8_t* srcPtr = src + (sy + kTopSrcSkip) * srcW + xCrop;
                uint8_t* dstPtr = dst + dy * dstW;
                memcpy(dstPtr, srcPtr, (size_t)colsToCopy);
            }
        } else if (logH > gameH) {
            // Tall screen, default behaviour: keep the bottom intact
            // by skipping the entire overflow from the top. Loses the
            // leading whitespace above the upper title.
            const int overflow = logH - gameH;
            const int ySrcStart = overflow;
            for (int y = 0; y < gameH; y++) {
                const uint8_t* srcPtr = src + (y + ySrcStart) * srcW + xCrop;
                uint8_t* dstPtr = dst + y * dstW;
                memcpy(dstPtr, srcPtr, (size_t)colsToCopy);
            }
        } else {
            // Short screen: skip kTopSrcSkip-worth of snow above the
            // OPEN FODDER title bar, then centre the visible content
            // in the 240-row HDMI frame.
            //
            // logH (mScreenSize) understates the actual rendered
            // extent because GUI_Draw_Frame_8 / Load_And_Draw_Image
            // render with a +16 row vertical offset
            // (GUI_Element.cpp:1017, Graphics_Amiga.cpp:414). Logical
            // Y values up to logH-1 land at surface rows up to
            // logH+15, so the visible footprint after the kTopSrcSkip
            // mask is logH rows (logH-kTopSrcSkip visible above the
            // logical bottom + kTopSrcSkip below it). Without this
            // fix-up the bottom row of menu buttons (ABOUT/EXIT,
            // OPTIONS) on the campaign-select got clipped.
            const int srcAvail = logH;
            int rowsToCopy = (srcAvail < gameH) ? srcAvail : gameH;
            if (rowsToCopy < 0) rowsToCopy = 0;
            const int ySrcStart = kTopSrcSkip;
            const int yDstStart = (gameH - rowsToCopy) / 2;
            for (int y = 0; y < rowsToCopy; y++) {
                const uint8_t* srcPtr = src + (y + ySrcStart) * srcW + xCrop;
                uint8_t* dstPtr = dst + (y + yDstStart) * dstW;
                memcpy(dstPtr, srcPtr, (size_t)colsToCopy);
            }
        }
    }

}

void cWindow_RP2350::RenderShrunk(cSurface* pImage) {
    RenderAt(pImage);
}

void cWindow_RP2350::FrameEnd() {
    // No-op on the embedded port: RenderAt already wrote graphics_buffer
    // synchronously after a vblank wait.
    (void)gStagingReady; (void)gHdmiStaging;
}

#endif /* OPENFODDER_RP2350 */
