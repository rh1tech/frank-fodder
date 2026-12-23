/*
 * frank-fodder — the engine's clock and its level's picture, on one core.
 *
 * Upstream runs the 50 Hz "interrupt" on a thread of its own, against locks
 * the game's thread holds while it waits for the screen. Here the tick is taken
 * where the game waits for it anyway (Video_Sleep), so there is nothing to
 * lock, and core 1 is left to the picture's interrupt and the sound.
 *
 * In a level the game moves the camera 50 times a second and everything else
 * at a third of that. With "smooth motion" a picture is drawn for each of the
 * display's 60, everything placed between its last two positions; without it,
 * one a tick, as on the Amiga.
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "stdafx.hpp"
#include "Amiga/Graphics_Amiga.hpp"

#include "fw/fo_cfg.h"
#include "fw/fo_input.h"
#include "fw/fo_mem.h"
#include "fw/fo_ui.h"
#include "fw/fo_video.h"


/* ---- the tick ---- */

static uint64_t next_tick;

static bool tick_due(uint32_t us) {
	const uint64_t now = time_us_64();
	if (now < next_tick) return false;
	next_tick += us;
	if (now > next_tick + 2 * us) next_tick = now;	/* far behind (a load): no catching up */
	return true;
}

/* ---- where things were ---- */

struct sCameraAt { uint32_t us; int32 x, y; };		/* 16.16 */
static sCameraAt cam[3];							/* [0] the latest */

struct sSpriteAt { int16 x, y, h, type; };
#define SMOOTH_SPRITES 64
static sSpriteAt spr[2][SMOOTH_SPRITES];			/* [0] the latest */
static uint32_t spr_us;
static size_t spr_n;

void HOT_FUNC cFodder::Smooth_Camera() {
	fo_selected_squad = mSquad_Selected;
	sCameraAt now = { time_us_32(), mCameraX, mCameraY };
	if ((now.x >> 16) != mMapTile_DrawX) now.x = (int32)mMapTile_DrawX << 16;
	if ((now.y >> 16) != mMapTile_DrawY) now.y = (int32)mMapTile_DrawY << 16;
	const int32 dx = now.x - cam[0].x, dy = now.y - cam[0].y;
	const int32 far = 48 << 16;
	cam[2] = cam[1];
	cam[1] = cam[0];
	cam[0] = now;
	if (dx > far || dx < -far || dy > far || dy < -far)	{	/* a jump: from here on */
		cam[1] = cam[2] = now;
		spr_n = 0;
	}
}

/* after a step of the game (Mission_Sprites_Handle) */
void HOT_FUNC cFodder::Smooth_Sprites() {
	memcpy(spr[1], spr[0], sizeof spr[0]);
	const size_t n = std::min(mSprites.size(), (size_t)SMOOTH_SPRITES);
	for (size_t i = 0; i < n; ++i) {
		const sSprite& s = mSprites[i];
		spr[0][i] = { s.mPosX, s.mPosY, s.mHeight, (int16)s.mSpriteType };
		if (!spr_n) spr[1][i] = spr[0][i];
	}
	spr_n = n;
	spr_us = time_us_32();
}

/* ---- the level's picture ---- */

void HOT_FUNC cFodder::Play_Draw(int16 pCamX, int16 pCamY, int pSpriteBlend) {
	const int16 drawX = mMapTile_DrawX, drawY = mMapTile_DrawY;
	mGraphics->MapTiles_Draw_At(pCamX - drawX, pCamY - drawY);

	mMapTile_DrawX = pCamX;
	mMapTile_DrawY = pCamY;
	if (pSpriteBlend >= 256)
		Sprites_Draw();
	else for (auto& Sprite : mSprite_DrawList_Final) {
		if (Sprite->mPendingDestroy) {
			Sprite->mPendingDestroy = 0;
			Sprite->mPosX = -32768;
			mSprite_SpareUsed = 0;
			mSprite_SpareUsed2 = 0;
			continue;
		}
		const size_t i = Sprite - mSprites.data();
		int16 ox = 0, oy = 0;
		if (i < spr_n) {
			const sSpriteAt& a = spr[1][i], &b = spr[0][i];
			const int dx = b.x - a.x, dy = (b.y - b.h) - (a.y - a.h);
			if (a.type == b.type && a.type == Sprite->mSpriteType && dx > -48 && dx < 48 && dy > -48 && dy < 48) {
				const int back = 256 - pSpriteBlend;
				ox = (int16)((dx * back + 128) >> 8);
				oy = (int16)((dy * back + 128) >> 8);
			}
		}
		Sprite->mPosX -= ox;
		Sprite->mPosY -= oy;
		Sprite_Draw_Frame(Sprite, Sprite->mSheetIndex, Sprite->mFrameIndex);
		Sprite->mPosX += ox;
		Sprite->mPosY += oy;
	}
	mMapTile_DrawX = drawX;
	mMapTile_DrawY = drawY;

	mGraphics->Sidebar_Copy_To_Surface(0, mSurface);
	Mouse_DrawCursor();
}

static inline int32 blend(int32 a, int32 b, uint32_t at, uint32_t from, uint32_t to) {
	const int32_t span = (int32_t)(to - from), in = (int32_t)(at - from);
	if (span <= 0 || in >= span) return b;
	if (in <= 0) return a;
	return a + (int32)((int64_t)(b - a) * in / span);
}

/* the picture for the blank just gone: the camera a tick behind, the rest a
 * step behind, so there is always a later position to move towards */
void HOT_FUNC cFodder::Smooth_Draw() {
	const uint32_t at = fo_video_vsync_us(), t = at - 20000;
	const sCameraAt &a = (int32_t)(t - cam[1].us) >= 0 ? cam[1] : cam[2], &b = (int32_t)(t - cam[1].us) >= 0 ? cam[0] : cam[1];
	const int32 x = blend(a.x, b.x, t, a.us, b.us), y = blend(a.y, b.y, t, a.us, b.us);
	int32_t in = (int32_t)(at - spr_us) * 256 / 60000;
	in = in < 0 ? 0 : in > 256 ? 256 : in;

	/* the pointer where the hand is now, not at the last tick */
	const int16 mx = mMouseX, my = mMouseY;
	const cDimension screen = mWindow->GetScreenSize();
	mMouseX = (int16)std::max(mSidebar_SmallMode ? -16 : -32, std::min((int)screen.getWidth() - 33, mx + mMouse_EventLastPositionRelative.mX));
	mMouseY = (int16)std::max(4, std::min((int)screen.getHeight() + 3, my + mMouse_EventLastPositionRelative.mY));
	Play_Draw((int16)(x >> 16), (int16)(y >> 16), in);
	mMouseX = mx;
	mMouseY = my;
}

bool cFodder::Smooth_On() const {
	return fo_cfg.smooth && mPhase_In_Progress && !mInterruptCallback && !mPhase_ShowMapOverview && !mPhase_Paused
		&& mGraphics && !mStartParams->mDisableVideo && !mParams->mDemoPlayback && !mParams->mDemoRecord;
}

/* ---- waiting for the tick ---- */

uint32_t fo_draw_us, fo_draws;

void cFodder::Video_Sleep(cSurface* pSurface, const bool pShrink, const bool pVsync) {
	if (!pSurface) pSurface = mSurface;
	const uint32_t period = (uint32_t)mParams->mSleepDelta * 1000;
	const bool smooth = pSurface == mSurface && Smooth_On();

	if (!smooth && !mStartParams->mDisableVideo)
		mWindow->RenderAt(pSurface);
	while (!tick_due(period)) {
		if (smooth && fo_video_ready()) {
			mWindow->Cycle();
			eventsProcess();
			const uint32_t t0 = time_us_32();
			Smooth_Draw();
			mWindow->RenderAt(mSurface);
			fo_draw_us += time_us_32() - t0;
			fo_draws++;
		}
	}
	Interrupt_Redraw();
	mWindow->Cycle();
	eventsProcess();
}

void HOT_FUNC cFodder::Interrupt_Redraw() {
	if (!mGraphics || !mVersionCurrent) return;
	if (mParams->mDemoPlayback || mParams->mDemoRecord)
		mGame_Data.mDemoRecorded.Tick();

	Phase_Loop_Interrupt();
	if (mInterruptCallback) {
		mInterruptCallback();
		return;
	}
	if (!mPhase_In_Progress || mPhase_ShowMapOverview) return;
	Smooth_Camera();
	if (mStartParams->mDisableVideo || Smooth_On()) return;
	const uint32_t t0 = time_us_32();
	Play_Draw(mMapTile_DrawX, mMapTile_DrawY, 256);
	fo_draw_us += time_us_32() - t0;
	fo_draws++;
}

/* ---- the pause ---- */

/* "GAME PAUSED" over the dimmed level, in its own colours: the ones the
 * level's picture does not use are lent to it */
void cFodder::Paused_Text() {
	bool used[256] = {};
	uint8 as[256] = {};
	uint8* to = mSurface->GetSurfaceBuffer();
	const uint8* from = mSurface2->GetSurfaceBuffer();
	const size_t n = mSurface->GetSurfaceBufferSize();
	for (size_t i = 0; i < n; ++i) used[to[i]] = true;
	const uint32* shown = mSurface2->GetPaletteShown();
	size_t next = 1;
	for (size_t i = 0; i < n; ++i) {
		const uint8 c = from[i];
		if (!c) continue;
		if (!as[c]) {
			while (next < g_MaxColors && used[next]) ++next;
			if (next >= g_MaxColors) break;
			as[c] = (uint8)next++;
			cPalette col;
			col.mRed = (uint8)(shown[c] >> 16);
			col.mGreen = (uint8)(shown[c] >> 8);
			col.mBlue = (uint8)shown[c];
			mSurface->paletteSet(&col, as[c], 1, true);
			mSurface->paletteSet(&col, as[c], 1, false);
		}
		to[i] = as[c];
	}
}

/* ---- the Amiga's tiles ---- */

static uint32_t tiles_n;

/* bitplanes to two pixels a byte, once a level: the left pixel low */
void cGraphics_Amiga::Tiles_Unpack() {
	const uint8* p = mBlkData->data();
	tiles_n = (uint32_t)std::min(mBlkData->size() / 128, (size_t)FO_TILES);
	for (uint32_t t = 0; t < tiles_n; ++t, p += 128) {
		uint8* d = fo_block.tiles + t * 128;
		for (int y = 0; y < 16; ++y)
			for (int x = 0; x < 16; ++x) {
				uint8 v = 0;
				for (int b = 0; b < 4; ++b)
					v |= ((p[b * 32 + y * 2 + (x >> 3)] >> (7 - (x & 7))) & 1) << b;
				uint8& two = d[y * 8 + (x >> 1)];
				two = x & 1 ? (uint8)(two | v << 4) : v;
			}
	}
}

static inline uint32_t spread(uint32_t v) {	/* abcd nibbles to bytes */
	v = (v | v << 8) & 0x00FF00FF;
	return (v | v << 4) & 0x0F0F0F0F;
}

void HOT_FUNC cGraphics_Amiga::MapTiles_Draw_At(int pX, int pY) {
	const int stride = (int)mSurface->GetWidth(), height = (int)mSurface->GetHeight();
	const int mapw = mFodder->mMapLoaded->getWidth();
	const uint8* const map = mFodder->mMap->data();
	const int mapsize = (int)mFodder->mMap->size();

	/* the surface's corner in the map: pixels in from the map pointer's tile */
	const int px = mFodder->mMapTile_ColumnOffset + pX, py = mFodder->mMapTile_RowOffset + pY;
	int at = mFodder->mMapTile_Ptr + ((px >> 4) * 2) + ((py >> 4) * mapw * 2);
	const int x0 = px & 15;
	const int cols = mFodder->getWindowColumns() + 2, rows = std::min(mFodder->getWindowRows() + 2, height / 16);
	uint8* dst = mSurface->GetSurfaceBuffer();
	int y = -(py & 15);

	for (int r = 0; r < rows; ++r, y += 16, at += mapw * 2) {
		const int from = y < 0 ? -y : 0, to = std::min(16, height - y);
		if (at < 0) {
			memset(dst + (y + from) * stride, 0, (to - from) * stride);
			continue;
		}
		int x = -x0;
		for (int c = 0; c < cols && x < stride; ++c, x += 16) {
			uint32_t t = 0;
			const int a = at + c * 2;
			const bool in = a + 1 < mapsize;
			if (in) t = (map[a] | map[a + 1] << 8) & 0x1FF;
			if (t >= tiles_n) t = 0;
			const uint32_t* s = (const uint32_t*)(fo_block.tiles + t * 128) + from * 2;
			uint8* d = dst + (y + from) * stride + x;
			if (!in) {
				const int l = std::max(0, x), w = std::min(stride, x + 16) - l;
				for (int i = from; i < to; ++i, d += stride) memset(d - x + l, 0, w);
			} else if (x >= 0 && x + 16 <= stride) {
				for (int i = from; i < to; ++i, s += 2, d += stride) {
					const uint32_t v0 = s[0], v1 = s[1];
					uint32_t* w = (uint32_t*)d;
					w[0] = spread(v0 & 0xFFFF);
					w[1] = spread(v0 >> 16);
					w[2] = spread(v1 & 0xFFFF);
					w[3] = spread(v1 >> 16);
				}
			} else {
				const int l = x < 0 ? -x : 0, e = std::min(16, stride - x);
				for (int i = from; i < to; ++i, s += 2, d += stride) {
					const uint8* b = (const uint8*)s;
					for (int k = l; k < e; ++k) d[k] = (b[k >> 1] >> ((k & 1) * 4)) & 15;
				}
			}
		}
	}
}

void cGraphics_Amiga::MapTiles_Draw() {
	MapTiles_Draw_At(0, 0);
}

/* ---- the game's largest surface is in SRAM ---- */

static cSurface* in_sram;

uint8* fo_surface_alloc(cSurface* pFor, size_t pBytes) {
	if (!in_sram && pBytes <= FO_SURFACE_BYTES) {
		in_sram = pFor;
		return fo_block.surface;
	}
	return new uint8[pBytes];
}
void fo_surface_free(cSurface* pFor, uint8* pBuffer) {
	if (pBuffer == fo_block.surface) in_sram = nullptr;
	else delete[] pBuffer;
}
