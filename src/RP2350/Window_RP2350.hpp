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
 * Window_RP2350.hpp - RP2350 hardware window: HDMI + PS/2 keyboard/mouse
 */

#ifdef OPENFODDER_RP2350

#include "Window.hpp"
#include "HDMI.h"

class cWindow_RP2350 : public cWindow {

    // HDMI driver owns a single static SRAM framebuffer; the game blits
    // directly into it via graphics_get_buffer(). No double/triple buffer.
    static constexpr int HDMI_W = 320;
    static constexpr int HDMI_H = 240;

    // Mouse position (absolute within 320x240)
    float mMouseX;
    float mMouseY;

    // Mouse button state for absolute position reporting
    uint8_t mMouseButtons;

    // When > 0, RenderAt scales mScaleFitRows source rows vertically
    // into the 240-row HDMI frame using nearest-neighbour decimation
    // instead of cropping. 0 disables scaling and the default
    // letterbox runs. The intro CANNON FODDER logo opts in around its
    // ShowImage call by passing the actual image height (257 rows).
    int mScaleFitRows = 0;

public:
    cWindow_RP2350();
    virtual ~cWindow_RP2350();

    // 0 disables; a positive value enables scaling that compresses
    // the given source-row range into the full 240-row HDMI frame.
    void setScaleFitRows(int pRows) { mScaleFitRows = pRows; }

    bool  InitWindow(const std::string& pWindowTitle) override;
    void  EventCheck() override;
    void  RenderAt(cSurface* pImage) override;
    void  RenderShrunk(cSurface* pImage) override;
    void  FrameEnd() override;

    // SetMousePosition: not virtual in base; base stub is a no-op (SDL_WarpMouseGlobal stub)
    // GetRenderer: base returns mRenderer which stays nullptr (no SDL renderer on RP2350)

    // HDMI is always full screen
    bool isFullscreen() const override { return true; }
};

#endif /* OPENFODDER_RP2350 */
