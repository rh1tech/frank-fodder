/*
 * frank-fodder — the engine's window: frank-sdk's keyboards, mice and pads as its
 * events, its surface to the screen
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include "Window.hpp"

class cWindow_Frank : public cWindow {
	float	mMouseX = 160, mMouseY = 120;
	uint8	mButtons = 0;
	uint32	mPads = 0;
public:
			cWindow_Frank();
	bool	InitWindow(const std::string& pWindowTitle) override;
	void	EventCheck() override;
	void	RenderAt(cSurface* pImage) override;
	void	RenderShrunk(cSurface* pImage) override { RenderAt(pImage); }
	void	FrameEnd() override {}
	void	PositionWindow() override {}
	bool	isFullscreen() const override { return true; }

	int		mScaleFitRows = 0;
	void	SetScaleFitRows(int pRows) { mScaleFitRows = pRows; }
};
