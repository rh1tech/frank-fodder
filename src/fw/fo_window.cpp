/*
 * frank-fodder — the engine's window (see fo_window.hpp)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "stdafx.hpp"
#include "fw/fo_window.hpp"

#include "fw/fo_cfg.h"
#include "fw/fo_input.h"
#include "fw/fo_ui.h"
#include "fw/fo_video.h"

cWindow_Frank::cWindow_Frank() {
	mOriginalResolution = { 320, 240 };
	mScreenSize = { 320, 240 };
	mWindowMode = false;
	mHasFocus = true;
}

bool cWindow_Frank::InitWindow(const std::string& pWindowTitle) {
	return true;
}

void cWindow_Frank::EventCheck() {
	static bool focus;
	if (!focus) {
		focus = true;
		cEvent ev(eEvent_Focus);
		ev.mHasFocus = true;
		mEvents.push_back(ev);
	}
	fo_input_poll();

	uint8_t key;
	bool down;
	while (fo_input_key(&key, &down)) {
		cEvent ev(down ? eEvent_KeyDown : eEvent_KeyUp);
		ev.mButton = key;
		mEvents.push_back(ev);
	}

	int dx, dy, wheel;
	uint8_t buttons;
	fo_input_pointer(&dx, &dy, &wheel, &buttons);
	if (dx || dy) {
		cEvent ev(eEvent_MouseMove);
		ev.mPosition = cPosition(160, 120);
		ev.mPositionRelative = cPosition(dx, dy);
		mEvents.push_back(ev);
	}
	const uint8 changed = mButtons ^ buttons;
	if (changed & 1) mEvents.push_back(cEvent(buttons & 1 ? eEvent_MouseLeftDown : eEvent_MouseLeftUp));
	if (changed & 2) mEvents.push_back(cEvent(buttons & 2 ? eEvent_MouseRightDown : eEvent_MouseRightUp));
	mButtons = buttons;
	if (wheel) {
		cEvent ev(eEvent_MouseWheel);
		ev.mPosition = cPosition(0, wheel);
		mEvents.push_back(ev);
	}
}

/* The surface is larger than the screen: 16 columns to the left of it, 16
 * rows above, and what is below is left over */
void HOT_FUNC cWindow_Frank::RenderAt(cSurface* pImage) {
	if (!pImage) return;
	fo_ui_frame();

	static uint8_t rgb[256 * 3];
	const uint32* pal = pImage->GetPaletteShown();
	for (size_t i = 0; i < g_MaxColors; i++) {
		rgb[i * 3] = (uint8_t)(pal[i] >> 16);
		rgb[i * 3 + 1] = (uint8_t)(pal[i] >> 8);
		rgb[i * 3 + 2] = (uint8_t)pal[i];
	}
	/* 255 stays black: the PC pictures draw their outlines with it */

	uint8_t* dst = fo_video_back();
	const int w = (int)pImage->GetWidth(), h = (int)pImage->GetHeight();
	const uint8* src = pImage->GetSurfaceBuffer();
	const int crop = w > 320 ? (w - 320) / 2 : 0, cols = std::min(320, w);
	const int logical = mScreenSize.mHeight ? (int)mScreenSize.mHeight : h;

	if (pImage != g_Fodder->mSurface && w != 352) {		/* the map: all of it, to fit */
		const int side = std::max(w * 3 / 4, h), sw = side * 4 / 3;
		const uint32_t sx = ((uint32_t)sw << 16) / 320, sy = ((uint32_t)side << 16) / 240;
		const int left = (sw - w) / 2, top = (side - h) / 2;
		for (int y = 0; y < 240; y++, dst += 320) {
			const int fy = (int)(y * sy >> 16) - top;
			for (int x = 0; x < 320; x++) {
				const int fx = (int)(x * sx >> 16) - left;
				dst[x] = fx >= 0 && fx < w && fy >= 0 && fy < h ? src[fy * w + fx] : 0;
			}
		}
	} else if (mScaleFitRows > 0) {
		for (int y = 0; y < 240; y++)
			memcpy(dst + y * 320, src + (y * mScaleFitRows / 240 + 16) * w + crop, cols);
	} else {
		const int rows = std::min(logical, 240), from = logical > 240 ? logical - 240 : 16, to = (240 - rows) / 2;
		memset(dst, 0, to * 320);
		memset(dst + (to + rows) * 320, 0, (240 - to - rows) * 320);
		for (int y = 0; y < rows; y++)
			memcpy(dst + (to + y) * 320, src + (from + y) * w + crop, cols);
	}
	fo_video_show(rgb);
}
