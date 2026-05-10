/*
 *  Open Fodder
 *  ---------------
 *
 *  Copyright (C) 2008-2026 Open Fodder
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 */

#include "stdafx.hpp"

#ifdef OPENFODDER_RP2350
#include "RP2350/Window_RP2350.hpp"
#endif

void cFodder::Image_FadeIn() {
    mSurface->Save();
    mGraphics->PaletteSet();
    mGame_Data.mDemoRecorded.DisableTicks();
    while (mSurface->isPaletteAdjusting()) {
        mSurface->palette_FadeTowardNew();

        Video_Sleep();
        Video_Sleep();
        Video_Sleep();
    }

    mGame_Data.mDemoRecorded.EnableTicks();
}

void cFodder::Image_FadeOut() {

    mSurface->Save();
    mSurface->paletteNew_SetToBlack();
#ifdef EMSCRIPTEN
	return;
#endif
    printf("[fadeout] start adj=%d\n", mSurface->isPaletteAdjusting());
    int fadeN = 0;
    mGame_Data.mDemoRecorded.DisableTicks();
    while (mSurface->isPaletteAdjusting()) {

        mSurface->palette_FadeTowardNew();

        if (fadeN < 3) printf("[fadeout] sleep %d\n", fadeN);
        Video_Sleep();
        if (fadeN < 3) printf("[fadeout] woke %d\n", fadeN);
        fadeN++;
    }
    printf("[fadeout] done after %d cycles\n", fadeN);
    mGame_Data.mDemoRecorded.EnableTicks();

}

int16 cFodder::ShowImage_ForDuration(const std::string& pFilename, uint16 pDuration, size_t pBackColor, bool pCanAbort) {
    bool DoBreak = false;

    mGraphics->Load_And_Draw_Image(pFilename, 0x100, pBackColor);
    mGraphics->PaletteSet();
    mSurface->Save();

#ifdef OPENFODDER_RP2350
    // The cftitle (CANNON FODDER poppy logo) is a 320x257 image drawn
    // into a 320x260 surface. The default crop letterbox loses either
    // the FODDER wordmark or the top of CANNON. Opt this one image
    // into the scale-fit path with the real image height so the FODDER
    // wordmark at the bottom is preserved.
    auto* rp = dynamic_cast<cWindow_RP2350*>(mWindow.get());
    const bool fitImage = (pFilename.find("cftitle") != std::string::npos);
    // 270 rows chosen empirically: cftitle.raw is 320x257 according to
    // Graphics_Amiga.cpp:404, but FODDER's wordmark and underline
    // visibly extend further down on the rendered surface (the +16
    // draw offset alone doesn't account for it). Sample 270 rows so
    // FODDER lands in the visible HDMI frame.
    if (rp) rp->setScaleFitRows(fitImage ? 270 : 0);
#endif

    while (mSurface->isPaletteAdjusting() || DoBreak == false) {
        --pDuration;

        if (pDuration) {
            if (mSurface->isPaletteAdjusting()) {
                mSurface->palette_FadeTowardNew();
                if (!DoBreak) {
                    Video_Sleep();
                    Video_Sleep();
                    Video_Sleep();
                    continue;
                }
            }

            if (pCanAbort && (mMouseButtonStatus || mPhase_Aborted)) {
                mPhase_Aborted = false;
                mImage_Aborted = -1;
                mSurface->paletteNew_SetToBlack();
                DoBreak = true;
            }
        }
        else {
            if (DoBreak == false) {
                mSurface->paletteNew_SetToBlack();
                DoBreak = true;
            }
        }

        Video_Sleep();
    }

#ifdef OPENFODDER_RP2350
    // Turn scale-fit back off so subsequent screens use the default
    // crop letterbox.
    if (rp) rp->setScaleFitRows(0);
#endif

    return mImage_Aborted;
}
