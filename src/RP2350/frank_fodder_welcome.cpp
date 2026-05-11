/*
 * frank_fodder_welcome.cpp - Cold-boot welcome screen for frank-fodder
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 *
 * Ported from frank-quest's welcome screen (project-cabal port). Adapted
 * to talk directly to the RP2350 HDMI + PS/2 drivers instead of the
 * ScummVM/Cabal OSystem backend, since frank-fodder doesn't have one.
 *
 * Layers (back to front):
 *   1. Vertical sky gradient (16-band dithered).
 *   2. Three parallax mountain silhouettes.
 *   3. Centered "FRANK FODDER" title in the 6x8 font, 4x scaled with
 *      a per-row vertical color gradient and a hard drop shadow.
 *   4. Horizontal sine-wobbled ticker at the bottom.
 *
 * Resolution: 320x240 (HDMI), 8 bpp indexed. Palette indices 0..29 used.
 * Indices 240..243 are HDMI sync — we never touch those.
 *
 * Any keypress or mouse-button press dismisses the welcome immediately.
 * Stale boot-time events are drained at entry so a buffered press doesn't
 * skip the screen on frame 1.
 */

#ifdef OPENFODDER_RP2350

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "pico/stdlib.h"
#include "pico/time.h"
#include "HDMI.h"
#include "ps2.h"
#include "ps2kbd_wrapper.h"
}

#ifdef USB_HID_ENABLED
extern "C" {
#include "usbhid.h"
}
#endif

#include "gitver.hpp"

namespace {

constexpr int kScreenW = 320;
constexpr int kScreenH = 240;

// ---- 6x8 font (ported from frank-quest, traced from frank-msx) -----
constexpr int kFontGlyphs = 95;
constexpr int kFontCellW  = 6;
constexpr int kFontCellH  = 8;

const uint8_t kFont6x8[kFontGlyphs][kFontCellH] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /*   */
    {0x20,0x20,0x20,0x20,0x20,0x00,0x20,0x00}, /* ! */
    {0x50,0x50,0x50,0x00,0x00,0x00,0x00,0x00}, /* " */
    {0x50,0x50,0xF8,0x50,0xF8,0x50,0x50,0x00}, /* # */
    {0x20,0x78,0xA0,0x70,0x28,0xF0,0x20,0x00}, /* $ */
    {0xC0,0xC8,0x10,0x20,0x40,0x98,0x18,0x00}, /* % */
    {0x40,0xA0,0xA0,0x40,0xA8,0x90,0x68,0x00}, /* & */
    {0x20,0x20,0x40,0x00,0x00,0x00,0x00,0x00}, /* ' */
    {0x10,0x20,0x40,0x40,0x40,0x20,0x10,0x00}, /* ( */
    {0x40,0x20,0x10,0x10,0x10,0x20,0x40,0x00}, /* ) */
    {0x00,0x20,0xA8,0x70,0xA8,0x20,0x00,0x00}, /* * */
    {0x00,0x20,0x20,0xF8,0x20,0x20,0x00,0x00}, /* + */
    {0x00,0x00,0x00,0x00,0x00,0x20,0x20,0x40}, /* , */
    {0x00,0x00,0x00,0xF8,0x00,0x00,0x00,0x00}, /* - */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x20,0x00}, /* . */
    {0x00,0x08,0x10,0x20,0x40,0x80,0x00,0x00}, /* / */
    {0x70,0x88,0x98,0xA8,0xC8,0x88,0x70,0x00}, /* 0 */
    {0x20,0x60,0x20,0x20,0x20,0x20,0x70,0x00}, /* 1 */
    {0x70,0x88,0x08,0x30,0x40,0x80,0xF8,0x00}, /* 2 */
    {0x70,0x88,0x08,0x30,0x08,0x88,0x70,0x00}, /* 3 */
    {0x10,0x30,0x50,0x90,0xF8,0x10,0x10,0x00}, /* 4 */
    {0xF8,0x80,0xF0,0x08,0x08,0x88,0x70,0x00}, /* 5 */
    {0x30,0x40,0x80,0xF0,0x88,0x88,0x70,0x00}, /* 6 */
    {0xF8,0x08,0x10,0x20,0x40,0x40,0x40,0x00}, /* 7 */
    {0x70,0x88,0x88,0x70,0x88,0x88,0x70,0x00}, /* 8 */
    {0x70,0x88,0x88,0x78,0x08,0x10,0x60,0x00}, /* 9 */
    {0x00,0x00,0x20,0x00,0x00,0x20,0x00,0x00}, /* : */
    {0x00,0x00,0x20,0x00,0x00,0x20,0x20,0x40}, /* ; */
    {0x08,0x10,0x20,0x40,0x20,0x10,0x08,0x00}, /* < */
    {0x00,0x00,0xF8,0x00,0xF8,0x00,0x00,0x00}, /* = */
    {0x40,0x20,0x10,0x08,0x10,0x20,0x40,0x00}, /* > */
    {0x70,0x88,0x10,0x20,0x20,0x00,0x20,0x00}, /* ? */
    {0x70,0x88,0xB8,0xA8,0xB8,0x80,0x70,0x00}, /* @ */
    {0x70,0x88,0x88,0xF8,0x88,0x88,0x88,0x00}, /* A */
    {0xF0,0x88,0x88,0xF0,0x88,0x88,0xF0,0x00}, /* B */
    {0x70,0x88,0x80,0x80,0x80,0x88,0x70,0x00}, /* C */
    {0xE0,0x90,0x88,0x88,0x88,0x90,0xE0,0x00}, /* D */
    {0xF8,0x80,0x80,0xF0,0x80,0x80,0xF8,0x00}, /* E */
    {0xF8,0x80,0x80,0xF0,0x80,0x80,0x80,0x00}, /* F */
    {0x70,0x88,0x80,0xB8,0x88,0x88,0x70,0x00}, /* G */
    {0x88,0x88,0x88,0xF8,0x88,0x88,0x88,0x00}, /* H */
    {0x70,0x20,0x20,0x20,0x20,0x20,0x70,0x00}, /* I */
    {0x38,0x10,0x10,0x10,0x90,0x90,0x60,0x00}, /* J */
    {0x88,0x90,0xA0,0xC0,0xA0,0x90,0x88,0x00}, /* K */
    {0x80,0x80,0x80,0x80,0x80,0x80,0xF8,0x00}, /* L */
    {0x88,0xD8,0xA8,0xA8,0x88,0x88,0x88,0x00}, /* M */
    {0x88,0xC8,0xA8,0x98,0x88,0x88,0x88,0x00}, /* N */
    {0x70,0x88,0x88,0x88,0x88,0x88,0x70,0x00}, /* O */
    {0xF0,0x88,0x88,0xF0,0x80,0x80,0x80,0x00}, /* P */
    {0x70,0x88,0x88,0x88,0xA8,0x90,0x68,0x00}, /* Q */
    {0xF0,0x88,0x88,0xF0,0xA0,0x90,0x88,0x00}, /* R */
    {0x70,0x88,0x80,0x70,0x08,0x88,0x70,0x00}, /* S */
    {0xF8,0x20,0x20,0x20,0x20,0x20,0x20,0x00}, /* T */
    {0x88,0x88,0x88,0x88,0x88,0x88,0x70,0x00}, /* U */
    {0x88,0x88,0x88,0x88,0x50,0x50,0x20,0x00}, /* V */
    {0x88,0x88,0x88,0xA8,0xA8,0xD8,0x88,0x00}, /* W */
    {0x88,0x88,0x50,0x20,0x50,0x88,0x88,0x00}, /* X */
    {0x88,0x88,0x50,0x20,0x20,0x20,0x20,0x00}, /* Y */
    {0xF8,0x08,0x10,0x20,0x40,0x80,0xF8,0x00}, /* Z */
    {0x70,0x40,0x40,0x40,0x40,0x40,0x70,0x00}, /* [ */
    {0x00,0x80,0x40,0x20,0x10,0x08,0x00,0x00}, /* \ */
    {0x70,0x10,0x10,0x10,0x10,0x10,0x70,0x00}, /* ] */
    {0x20,0x50,0x88,0x00,0x00,0x00,0x00,0x00}, /* ^ */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xF8}, /* _ */
    {0x40,0x20,0x10,0x00,0x00,0x00,0x00,0x00}, /* ` */
    {0x00,0x00,0x70,0x08,0x78,0x88,0x78,0x00}, /* a */
    {0x80,0x80,0xB0,0xC8,0x88,0xC8,0xB0,0x00}, /* b */
    {0x00,0x00,0x70,0x80,0x80,0x88,0x70,0x00}, /* c */
    {0x08,0x08,0x68,0x98,0x88,0x98,0x68,0x00}, /* d */
    {0x00,0x00,0x70,0x88,0xF8,0x80,0x70,0x00}, /* e */
    {0x30,0x48,0x40,0xE0,0x40,0x40,0x40,0x00}, /* f */
    {0x00,0x00,0x68,0x98,0x98,0x68,0x08,0x70}, /* g */
    {0x80,0x80,0xB0,0xC8,0x88,0x88,0x88,0x00}, /* h */
    {0x20,0x00,0x60,0x20,0x20,0x20,0x70,0x00}, /* i */
    {0x10,0x00,0x30,0x10,0x10,0x90,0x60,0x00}, /* j */
    {0x80,0x80,0x90,0xA0,0xC0,0xA0,0x90,0x00}, /* k */
    {0x60,0x20,0x20,0x20,0x20,0x20,0x70,0x00}, /* l */
    {0x00,0x00,0xD0,0xA8,0xA8,0xA8,0xA8,0x00}, /* m */
    {0x00,0x00,0xB0,0xC8,0x88,0x88,0x88,0x00}, /* n */
    {0x00,0x00,0x70,0x88,0x88,0x88,0x70,0x00}, /* o */
    {0x00,0x00,0xB0,0xC8,0xC8,0xB0,0x80,0x80}, /* p */
    {0x00,0x00,0x68,0x98,0x98,0x68,0x08,0x08}, /* q */
    {0x00,0x00,0xB0,0xC8,0x80,0x80,0x80,0x00}, /* r */
    {0x00,0x00,0x78,0x80,0x70,0x08,0xF0,0x00}, /* s */
    {0x40,0x40,0xE0,0x40,0x40,0x48,0x30,0x00}, /* t */
    {0x00,0x00,0x88,0x88,0x88,0x98,0x68,0x00}, /* u */
    {0x00,0x00,0x88,0x88,0x88,0x50,0x20,0x00}, /* v */
    {0x00,0x00,0x88,0xA8,0xA8,0xA8,0x50,0x00}, /* w */
    {0x00,0x00,0x88,0x50,0x20,0x50,0x88,0x00}, /* x */
    {0x00,0x00,0x88,0x88,0x98,0x68,0x08,0x70}, /* y */
    {0x00,0x00,0xF8,0x10,0x20,0x40,0xF8,0x00}, /* z */
    {0x10,0x20,0x20,0x40,0x20,0x20,0x10,0x00}, /* { */
    {0x20,0x20,0x20,0x20,0x20,0x20,0x20,0x00}, /* | */
    {0x40,0x20,0x20,0x10,0x20,0x20,0x40,0x00}, /* } */
    {0x00,0x00,0x40,0xA8,0x10,0x00,0x00,0x00}, /* ~ */
};

inline const uint8_t *glyph6x8(char ch) {
    if ((unsigned char)ch < 32 || (unsigned char)ch > 126)
        return kFont6x8[0];
    return kFont6x8[(unsigned char)ch - 32];
}

// ---- Sine table ---------------------------------------------------
constexpr int kSinSize = 256;
int8_t kSinTab[kSinSize];

void initSinTable() {
    for (int i = 0; i < kSinSize; ++i) {
        double t   = (double)i / kSinSize * 6.28318530718;
        double tw  = t;
        while (tw >  3.14159265) tw -= 6.28318530718;
        while (tw < -3.14159265) tw += 6.28318530718;
        double tw2 = tw * tw;
        double s = tw - tw*tw2/6.0 + tw*tw2*tw2/120.0
                 - tw*tw2*tw2*tw2/5040.0;
        int v = (int)(s * 127.0);
        if (v >  127) v =  127;
        if (v < -127) v = -127;
        kSinTab[i] = (int8_t)v;
    }
}

inline int isin(int phase) {
    return kSinTab[((unsigned)phase) & (kSinSize - 1)];
}

// ---- Palette ------------------------------------------------------
//
// Open Fodder slate-blue sky over 3-layer parallax mountain silhouettes
// (jungle greens, far/dim → near/dark), with a foreground tree
// silhouette layer drawn in pure shadow black on top of the near
// mountain.
//
//   0          : drop shadow / palm silhouette (near-black)
//   1..2       : sky (dark slate, light slate) — Bayer dithered
//   17..19     : 3 mountain silhouette layers (far → near)
//   20..27     : title gradient (sand-yellow → amber → orange-red)
//   28         : ticker text (white)
//   29         : ticker underline glow (sand-yellow)
enum : uint8_t {
    kColShadow      = 0,
    kColSkyDark     = 1,
    kColSkyLight    = 2,
    kColMtnFar      = 17,
    kColMtnMid      = 18,
    kColMtnNear     = 19,
    kColTitle0      = 20,
    kColTitleLast   = 27,
    kColTicker      = 28,
    kColTickerGlow  = 29,
};

constexpr int kPaletteCount = 30;

// Open Fodder palette references (eyeballed from the Amiga campaign-
// select screenshot — the dominant dither pair in that scene).
constexpr uint8_t kSkyDarkRGB [3] = { 0x18, 0x28, 0x60 };
constexpr uint8_t kSkyLightRGB[3] = { 0x40, 0x58, 0x90 };

// Mountain silhouette layers — 3 stops of jungle green going from
// dim/far to dark/near.
constexpr uint8_t kMtnFarRGB [3] = { 0x38, 0x4c, 0x14 };
constexpr uint8_t kMtnMidRGB [3] = { 0x20, 0x30, 0x0c };
constexpr uint8_t kMtnNearRGB[3] = { 0x10, 0x18, 0x06 };

inline uint32_t pack888(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void installPalette() {
    // Index 0: drop shadow / silhouette black.
    graphics_set_palette(kColShadow, 0u);

    auto setRGB = [](uint8_t idx, const uint8_t rgb[3]) {
        graphics_set_palette(idx, pack888(rgb[0], rgb[1], rgb[2]));
    };

    setRGB(kColSkyDark,  kSkyDarkRGB);
    setRGB(kColSkyLight, kSkyLightRGB);
    setRGB(kColMtnFar,   kMtnFarRGB);
    setRGB(kColMtnMid,   kMtnMidRGB);
    setRGB(kColMtnNear,  kMtnNearRGB);

    // Title gradient: sand-yellow → warm amber → orange-red. Reads as
    // sun-bleached rather than demoscene fire, matching the OPEN FODDER
    // logo lettering.
    const uint8_t titR[8] = { 0xff, 0xff, 0xff, 0xf4, 0xe0, 0xc8, 0xa0, 0x70 };
    const uint8_t titG[8] = { 0xff, 0xf0, 0xd8, 0xa8, 0x70, 0x40, 0x20, 0x10 };
    const uint8_t titB[8] = { 0xc8, 0x70, 0x30, 0x10, 0x00, 0x00, 0x00, 0x00 };
    for (int i = 0; i < 8; ++i) {
        graphics_set_palette(kColTitle0 + i, pack888(titR[i], titG[i], titB[i]));
    }

    graphics_set_palette(kColTicker,     pack888(0xff, 0xff, 0xff));
    graphics_set_palette(kColTickerGlow, pack888(0xf4, 0xc8, 0x40));
}

// Fade the 3 mountain silhouette layers toward the dark sky color.
// Parameterized by `t` = 0..256 where 0 is fully visible and 256 is
// fully merged with the sky — the silhouettes crystallise out of the
// haze during the intro and dissolve back into it during the outro.
void fadeMountains(int t) {
    if (t < 0)   t = 0;
    if (t > 256) t = 256;
    const uint8_t targetR = kSkyDarkRGB[0];
    const uint8_t targetG = kSkyDarkRGB[1];
    const uint8_t targetB = kSkyDarkRGB[2];

    auto mix = [&](const uint8_t src[3], uint8_t dstIdx) {
        const uint8_t r = (uint8_t)(src[0] + ((targetR - src[0]) * t) / 256);
        const uint8_t g = (uint8_t)(src[1] + ((targetG - src[1]) * t) / 256);
        const uint8_t b = (uint8_t)(src[2] + ((targetB - src[2]) * t) / 256);
        graphics_set_palette(dstIdx, pack888(r, g, b));
    };
    mix(kMtnFarRGB,  kColMtnFar);
    mix(kMtnMidRGB,  kColMtnMid);
    mix(kMtnNearRGB, kColMtnNear);
}

// ---- Low-level draw helpers ---------------------------------------

inline void putPixel(uint8_t *fb, int x, int y, uint8_t color) {
    if ((unsigned)x >= (unsigned)kScreenW)  return;
    if ((unsigned)y >= (unsigned)kScreenH) return;
    fb[y * kScreenW + x] = color;
}

void hline(uint8_t *fb, int x, int y, int w, uint8_t color) {
    if (y < 0 || y >= kScreenH) return;
    if (x < 0) { w += x; x = 0; }
    if (x + w > kScreenW) w = kScreenW - x;
    if (w <= 0) return;
    memset(fb + y * kScreenW + x, color, w);
}

void vlineFromY(uint8_t *fb, int x, int y0, int y1, uint8_t color) {
    if ((unsigned)x >= (unsigned)kScreenW) return;
    if (y0 < 0)         y0 = 0;
    if (y1 > kScreenH)  y1 = kScreenH;
    for (int y = y0; y < y1; ++y) {
        fb[y * kScreenW + x] = color;
    }
}

void drawGlyphScaled(uint8_t *fb, int x, int y, char ch,
                     int scale, const uint8_t *colorRows) {
    const uint8_t *g = glyph6x8(ch);
    for (int row = 0; row < kFontCellH; ++row) {
        const uint8_t bits = g[row];
        for (int col = 0; col < kFontCellW; ++col) {
            if (!(bits & (0x80 >> col))) continue;
            for (int dy = 0; dy < scale; ++dy) {
                const int py = y + row * scale + dy;
                if (py < 0 || py >= kScreenH) continue;
                const uint8_t color = colorRows[row * scale + dy];
                const int pxBase = x + col * scale;
                for (int dx = 0; dx < scale; ++dx) {
                    const int px = pxBase + dx;
                    if (px < 0 || px >= kScreenW) continue;
                    fb[py * kScreenW + px] = color;
                }
            }
        }
    }
}

void drawText(uint8_t *fb, int x, int y, const char *s, uint8_t color) {
    for (; *s; ++s) {
        const uint8_t *gr = glyph6x8(*s);
        for (int row = 0; row < kFontCellH; ++row) {
            const uint8_t bits = gr[row];
            const int py = y + row;
            if ((unsigned)py >= (unsigned)kScreenH) continue;
            for (int col = 0; col < kFontCellW; ++col) {
                if (!(bits & (0x80 >> col))) continue;
                putPixel(fb, x + col, py, color);
            }
        }
        x += kFontCellW;
    }
}

// ---- Bayer matrix (used by sky, grass, and mountain dither) -------

constexpr uint8_t kBayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

// ---- Sky -----------------------------------------------------------
//
// Single dithered slate-blue field covering the whole frame. The
// mountain renderer overpaints the lower half with parallax silhouettes,
// so painting sky here for every pixel is the simplest correct path.
//
// Dither rule: Bayer values are 0..15; comparing against a threshold
// of 8 gives the classic 50/50 Amiga checkerboard. (`(thr & 1)`
// produces horizontal stripes — the matrix's bit-0 column doesn't vary
// row-to-row.)

void drawSky(uint8_t *fb) {
    for (int y = 0; y < kScreenH; ++y) {
        uint8_t *row = fb + y * kScreenW;
        const uint8_t *bayer = kBayer4[y & 3];
        for (int x = 0; x < kScreenW; ++x) {
            row[x] = (bayer[x & 3] >= 8) ? kColSkyLight : kColSkyDark;
        }
    }
}

// ---- Parallax mountains -------------------------------------------
//
// Direct port of frank-quest's mountain renderer. Three layers, each a
// chain of triangular peaks at fixed heights with a per-layer
// amplitude scale and scroll speed, plus sub-pixel Bayer dithering on
// the silhouette top edge so slow horizontal scroll reads as smooth
// motion instead of once-every-N-frames jumps. Recolored to the new
// jungle-green palette but otherwise identical to the cabal version.

constexpr int kPeakCount = 23;
const uint8_t kPeakHeights[kPeakCount] = {
    24, 10, 38,  6, 28, 48, 14, 34,  8, 22,
    44, 18, 30, 12, 40, 26,  4, 36, 20, 32,
    16, 46, 28,
};

struct MountainLayer {
    int     baseY;        // y of valleys (peaks rise above this)
    int     spacing;      // average px between peaks
    int     ampScale;     // 256 = 1.0 peak height
    int     pxPerSec;     // horizontal scroll
    uint8_t color;
};

// Layer baselines tuned for 320x240. Highest far-mountain peak lands
// around y=120 — comfortably below the title (y=44..76) and footer
// (y=80..108) so the text always reads against clean sky.
const MountainLayer kLayers[3] = {
    { 168, 38, 200,  18, kColMtnFar  },
    { 192, 30, 230,  52, kColMtnMid  },
    { 216, 22, 256, 130, kColMtnNear },
};

inline int peakHeightAtFixed(const MountainLayer &L, int vxFixed) {
    const int period = L.spacing * kPeakCount;
    if (period <= 0) return 0;
    const int periodFixed = period << 8;
    int wx = vxFixed % periodFixed;
    if (wx < 0) wx += periodFixed;

    const int idx       = (wx >> 8) / L.spacing;
    const int local     = wx - idx * (L.spacing << 8);
    const int halfFixed = (L.spacing << 8) / 2;
    const int peak      = kPeakHeights[idx];

    int hFixed;
    if (local < halfFixed) {
        hFixed = ((peak << 8) * local) / (halfFixed > 0 ? halfFixed : 1);
    } else {
        const int t = local - halfFixed;
        hFixed = (peak << 8) -
                 ((peak << 8) * t) / (halfFixed > 0 ? halfFixed : 1);
    }
    return (hFixed * L.ampScale) >> 8;
}

void drawMountains(uint8_t *fb, uint32_t elapsedMs) {
    for (int li = 0; li < 3; ++li) {
        const MountainLayer &L = kLayers[li];
        const int scrollFixed =
            (int)(((int64_t)elapsedMs * L.pxPerSec << 8) / 1000);
        const int phaseY = li & 3;

        for (int x = 0; x < kScreenW; ++x) {
            const int hFixed = peakHeightAtFixed(L, (x << 8) + scrollFixed);
            const int hInt = hFixed >> 8;
            const int frac = hFixed & 0xFF;
            const int thr  = kBayer4[x & 3][phaseY] * 17;
            const int bump = (frac > thr) ? 1 : 0;
            int top = L.baseY - (hInt + bump);
            if (top < 0)        top = 0;
            if (top > kScreenH) top = kScreenH;
            vlineFromY(fb, x, top, kScreenH, L.color);
        }
    }
}

// ---- Foreground tree silhouettes ----------------------------------
//
// Simple flat-color silhouette palms in the foreground band, drawn AFTER
// the mountains so they appear on top. No shading, no fronds carved out
// — just trunk line + small triangular crown, all rendered in
// kColShadow so they read as the darkest layer in the frame. Scroll a
// touch slower than the front mountain so the parallax stack reads
// (sky, far/mid/near mountains, then trees a hair behind near).

struct PalmTree {
    int baseX;       // virtual world x at t=0
    int trunkH;      // height of the bare trunk
    int crownR;      // half-width of the spiky crown
};

constexpr int kPalmCount = 7;
const PalmTree kPalms[kPalmCount] = {
    {   0, 26, 10 },
    {  85, 22,  9 },
    { 170, 30, 12 },
    { 240, 24, 10 },
    { 320, 28, 11 },
    { 400, 22,  9 },
    { 470, 26, 10 },
};

constexpr int kPalmWorldW   = 540;   // wrap distance for the row
constexpr int kPalmPxPerSec = 110;   // scroll speed (slightly < near mountain)
constexpr int kPalmBaseY    = 218;   // foot y for all palms (in the grass)

// Draw one stylised palm silhouette: a 2-px trunk and a 5-stroke crown
// reaching outward and slightly upward, all in kColShadow.
void drawPalm(uint8_t *fb, int cx, int footY, int trunkH, int crownR) {
    // Trunk — vertical 2-px line. Slight rightward lean every other
    // pixel so it doesn't look like a power-line pole.
    const int trunkTop = footY - trunkH;
    for (int dy = 0; dy < trunkH; ++dy) {
        const int py = trunkTop + dy;
        const int lean = (dy >> 2) & 1;     // 0 / 1 alternating in 4-px bands
        for (int dx = 0; dx < 2; ++dx) {
            putPixel(fb, cx + dx + lean, py, kColShadow);
        }
    }

    // Crown — five fronds emanating from the trunk top, drawn as
    // line strokes. Each frond reaches a different (dx,dy) endpoint;
    // the strokes are integer DDA so the silhouette stays crisp.
    const int cy = trunkTop;
    const int frondsX[5] = { -crownR, -crownR + 2,        0, crownR - 2,  crownR };
    const int frondsY[5] = {       1,        -crownR / 2, -crownR + 1, -crownR / 2, 1 };

    for (int f = 0; f < 5; ++f) {
        const int ex = cx + frondsX[f];
        const int ey = cy + frondsY[f];
        // Bresenham-ish: short strokes so we just walk the longer
        // axis. Frond span max ~ crownR < 16, so this loop is tiny.
        const int dx = ex - cx;
        const int dy = ey - cy;
        const int steps = (abs(dx) > abs(dy) ? abs(dx) : abs(dy));
        if (steps == 0) continue;
        for (int s = 0; s <= steps; ++s) {
            const int x = cx + dx * s / steps;
            const int y = cy + dy * s / steps;
            putPixel(fb, x,     y,     kColShadow);
            putPixel(fb, x + 1, y,     kColShadow);
        }
    }
}

void drawPalms(uint8_t *fb, uint32_t elapsedMs) {
    const int scrollPx = (int)((int64_t)elapsedMs * kPalmPxPerSec / 1000);
    for (int t = 0; t < kPalmCount; ++t) {
        const PalmTree &p = kPalms[t];
        int worldX = p.baseX - scrollPx;
        worldX %= kPalmWorldW;
        if (worldX < 0) worldX += kPalmWorldW;
        // Render two copies for continuity at the wrap seam.
        for (int copy = 0; copy < 2; ++copy) {
            const int cx = worldX - copy * kPalmWorldW;
            if (cx + p.crownR < 0)         continue;
            if (cx - p.crownR >= kScreenW) continue;
            drawPalm(fb, cx, kPalmBaseY, p.trunkH, p.crownR);
        }
    }
}

// ---- Helicopters --------------------------------------------------
//
// Up to a few helicopters cross the sky at any one time. Each spawns
// with a random-ish altitude, direction, and speed; the spawn cadence
// is roughly one every 3..5 seconds so the sky never feels overrun.
// Drawn AFTER the mountains and palms but BEFORE the title and footer
// so the typography always reads cleanly on top.
//
// Body shape is a small flat-color silhouette in kColShadow (matches
// the palms) — fuselage + tail boom + skids + tail rotor. The main
// rotor is animated by switching between two stroke patterns each
// frame so the eye reads it as spinning blur instead of a static stick.
//
// State is kept in static arrays inside drawHelicopters() so the
// caller doesn't need to thread anything through. Spawn timing is
// driven off elapsedMs (the same wall-clock that powers the rest of
// the welcome animation).

constexpr int kMaxHelicopters = 4;

struct Helicopter {
    bool     alive;
    int      x;          // current x position (centre of fuselage)
    int      y;          // current y position (top of fuselage)
    int      vx;         // px/sec, sign = direction (positive = rightward)
    uint16_t bodyW;      // fuselage width in px
    uint8_t  scale;      // 1 = small/distant, 2 = closer/larger
    uint32_t lastUpdateMs;
};

// Tiny PRNG so spawn details look varied without being identical run
// to run. xorshift32 — fits in a register, no warmup needed.
struct XorShift32 {
    uint32_t state;
    uint32_t next() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x ? x : 0x9E3779B9u;
        return state;
    }
};

// Draw the helicopter silhouette. (cx,cy) is the centre of the cabin.
// Body is roughly:
//
//   ====+----   <- main rotor (animated)
//      | |
//   .--+-+----  <- cabin + tail boom
//   |     |
//   '-----'   <- skids
//
// The whole thing is silhouetted in kColShadow.
void drawHelicopter(uint8_t *fb, int cx, int cy, int dir, int scale,
                    uint32_t elapsedMs) {
    const auto pix = [&](int x, int y) { putPixel(fb, x, y, kColShadow); };
    const auto hl = [&](int x0, int x1, int y) {
        if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
        for (int x = x0; x <= x1; ++x) putPixel(fb, x, y, kColShadow);
    };
    const auto vl = [&](int x, int y0, int y1) {
        if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
        for (int y = y0; y <= y1; ++y) putPixel(fb, x, y, kColShadow);
    };

    const int s = scale;
    const int cabinW = 5 * s;
    const int cabinH = 3 * s;
    const int tailL  = 7 * s;
    // Cabin (filled rect).
    for (int dy = 0; dy < cabinH; ++dy) {
        hl(cx - cabinW / 2, cx + cabinW / 2, cy + dy);
    }
    // Cockpit nose — one extra pixel poking forward in the flight
    // direction so we can read which way it's heading.
    {
        const int noseX = (dir > 0) ? (cx + cabinW / 2 + 1)
                                    : (cx - cabinW / 2 - 1);
        for (int dy = s; dy < cabinH; ++dy) {
            pix(noseX, cy + dy);
        }
    }
    // Tail boom — narrow horizontal stick out the rear.
    const int tailDir = (dir > 0) ? -1 : 1;
    const int tailY = cy + cabinH / 2;
    for (int i = 1; i <= tailL; ++i) {
        const int tx = cx + tailDir * (cabinW / 2 + i);
        pix(tx, tailY);
        if (s > 1) pix(tx, tailY + 1);
    }
    // Tail fin / rotor stub at the very end.
    const int finX = cx + tailDir * (cabinW / 2 + tailL);
    vl(finX, tailY - 2 * s, tailY + s);
    // Skids — short horizontal lines under the cabin connected by
    // little verticals.
    const int skidY = cy + cabinH + s;
    hl(cx - cabinW / 2 - s, cx + cabinW / 2 + s, skidY);
    vl(cx - cabinW / 2,     cy + cabinH, skidY);
    vl(cx + cabinW / 2,     cy + cabinH, skidY);
    // Rotor mast.
    vl(cx, cy - s - 1, cy);
    // Main rotor — two stroke patterns alternating each ~80 ms so the
    // blade reads as a spinning blur. Stroke A is a solid horizontal
    // line; stroke B is two staggered halves with a 1-px vertical
    // offset, suggesting motion. Phase derived from elapsedMs so
    // rotors all spin at the same rate.
    const int rotorY = cy - s - 1;
    const int rotorR = cabinW + 2 * s;
    const bool altPhase = ((elapsedMs / 80) & 1) != 0;
    if (!altPhase) {
        hl(cx - rotorR, cx + rotorR, rotorY);
    } else {
        hl(cx - rotorR,         cx - 1,           rotorY - 1);
        hl(cx + 1,               cx + rotorR,      rotorY + 1);
    }
}

void drawHelicopters(uint8_t *fb, uint32_t elapsedMs) {
    static Helicopter heli[kMaxHelicopters] = {};
    static uint32_t lastSpawnMs   = 0;
    static uint32_t nextSpawnGap  = 800;     // 0.8 s after entry
    static uint32_t lastFrameMs   = 0;
    static XorShift32 rng = { 0xACE1u };

    // Per-frame dt for movement integration. Clamp wide gaps so a
    // suspended welcome (debugger pause, etc.) doesn't teleport
    // helicopters across the screen on resume.
    uint32_t dtMs = (lastFrameMs == 0) ? 0 : (elapsedMs - lastFrameMs);
    if (dtMs > 64) dtMs = 64;
    lastFrameMs = elapsedMs;

    // Spawn a new helicopter when the gap has elapsed AND we have a
    // free slot.
    if (elapsedMs - lastSpawnMs >= nextSpawnGap) {
        for (int i = 0; i < kMaxHelicopters; ++i) {
            if (heli[i].alive) continue;
            Helicopter &h = heli[i];
            const uint32_t r = rng.next();
            // 50/50 left↔right direction.
            const bool fromLeft = (r & 1) != 0;
            // Vertical band: clear of mountains (y<120) and clear of
            // the upper screen edge (y>16).
            const int yMin = 16;
            const int yMax = 110;
            h.y      = yMin + (int)((r >> 1) % (uint32_t)(yMax - yMin));
            // Speeds: 40..90 px/sec for distant choppers, 70..120 for
            // closer ones — picked from r so each spawn looks
            // different.
            const int closer = ((r >> 16) & 3) > 1;   // ~50/50
            h.scale = closer ? 2 : 1;
            const int speedBase = closer ? 70 : 40;
            const int speedSpan = closer ? 50 : 50;
            const int speed = speedBase + (int)((r >> 8) % (uint32_t)speedSpan);
            const int bodyHalf = (5 * h.scale) / 2 + (7 * h.scale) + 2 * h.scale;
            h.bodyW = (uint16_t)(2 * bodyHalf);
            if (fromLeft) {
                h.x  = -bodyHalf;
                h.vx = speed;
            } else {
                h.x  = kScreenW + bodyHalf;
                h.vx = -speed;
            }
            h.alive = true;
            h.lastUpdateMs = elapsedMs;
            lastSpawnMs = elapsedMs;
            // Next spawn 1.8..4.0 s out.
            nextSpawnGap = 1800 + ((r >> 24) % 2200u);
            break;
        }
    }

    // Update + render.
    for (int i = 0; i < kMaxHelicopters; ++i) {
        Helicopter &h = heli[i];
        if (!h.alive) continue;
        // Move.
        h.x += (int)((int64_t)h.vx * (int)dtMs / 1000);
        // Cull when fully off-screen on the exit side.
        if (h.vx > 0 && h.x - h.bodyW / 2 > kScreenW) { h.alive = false; continue; }
        if (h.vx < 0 && h.x + h.bodyW / 2 < 0)        { h.alive = false; continue; }
        drawHelicopter(fb, h.x, h.y, h.vx, h.scale, elapsedMs);
    }
}

// ---- Title --------------------------------------------------------

constexpr int kTitleScale = 4;
constexpr int kTitleH     = kFontCellH * kTitleScale;   // 32 px

const char *kTitleText = "FRANK FODDER";

void buildTitleGradient(uint8_t out[kTitleH]) {
    for (int y = 0; y < kTitleH; ++y) {
        const int band = y * 8 / kTitleH;
        out[y] = (uint8_t)(kColTitle0 + (band > 7 ? 7 : band));
    }
}

constexpr int kTitleY0 = 44;

int titleX0() {
    const int titleLen = (int)strlen(kTitleText);
    const int titleW   = titleLen * kFontCellW * kTitleScale;
    return (kScreenW - titleW) / 2;
}

void drawTitle(uint8_t *fb) {
    uint8_t gradient[kTitleH];
    buildTitleGradient(gradient);

    uint8_t shadow[kTitleH];
    memset(shadow, kColShadow, sizeof(shadow));

    const int titleLen = (int)strlen(kTitleText);
    const int x0       = titleX0();
    const int y0       = kTitleY0;

    for (int i = 0; i < titleLen; ++i) {
        drawGlyphScaled(fb, x0 + kTitleScale + i * kFontCellW * kTitleScale,
                        y0 + kTitleScale, kTitleText[i], kTitleScale, shadow);
    }
    for (int i = 0; i < titleLen; ++i) {
        drawGlyphScaled(fb, x0 + i * kFontCellW * kTitleScale,
                        y0, kTitleText[i], kTitleScale, gradient);
    }
}

void drawTitleFalling(uint8_t *fb, const int *yOffset) {
    uint8_t gradient[kTitleH];
    buildTitleGradient(gradient);

    uint8_t shadow[kTitleH];
    memset(shadow, kColShadow, sizeof(shadow));

    const int titleLen = (int)strlen(kTitleText);
    const int x0       = titleX0();
    const int y0       = kTitleY0;

    for (int i = 0; i < titleLen; ++i) {
        if (kTitleText[i] == ' ') continue;
        const int gy = y0 + yOffset[i];
        if (gy + kTitleH <= 0)       continue;
        if (gy >= kScreenH)          continue;
        const int gx = x0 + i * kFontCellW * kTitleScale;
        drawGlyphScaled(fb, gx + kTitleScale, gy + kTitleScale,
                        kTitleText[i], kTitleScale, shadow);
        drawGlyphScaled(fb, gx, gy, kTitleText[i], kTitleScale, gradient);
    }
}

// ---- Ticker -------------------------------------------------------

const char *kTickerMsg =
    "WELCOME TO FRANK FODDER FIRMWARE * "
    "THIS IS A PORT OF OPEN FODDER (CANNON FODDER) TO THE RP2350 MICROCONTROLLER * "
    "RUNS THE AMIGA RETAIL CD ON BARE METAL AT 504 MHZ * "
    "MADE WITH SOME MAGIC AND WHISTLES BY MIKHAIL MATVEEV IN 2026 * "
    "COPY THE GAME DATA TO \"FODDER\" DIR ON MICROSD CARD, "
    "INSERT INTO YOUR BOARD AND REBOOT * "
    "GREETINGS TO MURMULATOR COMMUNITY * "
    "DNCRAPTOR, THANK YOU FOR THE HDMI DRIVER :)";

constexpr int kTickerScale     = 2;
constexpr int kTickerCharW     = kFontCellW * kTickerScale;   // 12
constexpr int kTickerCharH     = kFontCellH * kTickerScale;   // 16
constexpr int kTickerY         = 214;                         // baseline-ish
constexpr int kTickerWobbleAmp = 2;
constexpr int kTickerPxPerSec  = 60;
constexpr int kSineScrollPxStep = 3;

void drawGlowLine(uint8_t *fb, int x0, int x1) {
    if (x0 < 0)         x0 = 0;
    if (x1 > kScreenW)  x1 = kScreenW;
    if (x1 <= x0) return;
    const int y = kTickerY + kTickerCharH + 1;
    hline(fb, x0, y, x1 - x0, kColTickerGlow);
}

void drawTicker(uint8_t *fb, uint32_t elapsedMs) {
    const int msgLen = (int)strlen(kTickerMsg);
    const int scroll  = (int)((int64_t)elapsedMs * kTickerPxPerSec / 1000);
    const int scrollX = kScreenW - scroll;
    const int wobblePhase = (int)((int64_t)elapsedMs * 480 / 1000);

    for (int i = 0; i < msgLen; ++i) {
        const int cx = scrollX + i * kTickerCharW;
        if (cx + kTickerCharW < 0)   continue;
        if (cx >= kScreenW)          continue;

        const uint8_t *gly = glyph6x8(kTickerMsg[i]);
        for (int row = 0; row < kFontCellH; ++row) {
            const uint8_t bits = gly[row];
            for (int col = 0; col < kFontCellW; ++col) {
                if (!(bits & (0x80 >> col))) continue;
                const int px = cx + col * kTickerScale;
                const int sxKey = px & ~1;
                const int wob = (isin(wobblePhase + sxKey * kSineScrollPxStep) *
                                 kTickerWobbleAmp) / 128;
                const int py = kTickerY + wob + row * kTickerScale;
                putPixel(fb, px,     py,     kColTicker);
                putPixel(fb, px + 1, py,     kColTicker);
                putPixel(fb, px,     py + 1, kColTicker);
                putPixel(fb, px + 1, py + 1, kColTicker);
            }
        }
    }
}

uint32_t tickerDurationMs() {
    const int msgLen   = (int)strlen(kTickerMsg);
    const int msgWidth = msgLen * kTickerCharW;
    const int totalPx  = kScreenW + msgWidth;
    return (uint32_t)((int64_t)totalPx * 1000 / kTickerPxPerSec);
}

// ---- Footer (info block under the title) --------------------------

void drawFooter(uint8_t *fb) {
    char vline[40];
    snprintf(vline, sizeof(vline), "VERSION %s",
             gitversion[0] ? gitversion : "DEV");

    const char *url    = "github.com/rh1tech/frank-fodder";
    const char *byline = "(c) 2026 Mikhail Matveev";

    auto centered = [&](const char *s, int y, uint8_t color) {
        const int w = (int)strlen(s) * kFontCellW;
        const int x = (kScreenW - w) / 2;
        drawText(fb, x + 1, y + 1, s, kColShadow);
        drawText(fb, x,     y,     s, color);
    };

    // Footer sits below the title in the upper sky band so it stays on
    // a dark slate-blue background and doesn't fight the wobbly
    // coastline + grass dither below. The brick-red coastline sweeps
    // through ~y=112..148, so we keep all three lines above y=108.
    centered(vline,   80, kColTitle0);
    centered(byline,  90, kColTitle0 + 2);
    centered(url,    100, kColTitle0 + 2);
}

// ---- Input drain --------------------------------------------------
//
// On the embedded port we poll PS/2 (keyboard + mouse) and optionally
// USB HID directly. Returns true if the user pressed a key or mouse
// button this frame, meaning the welcome should be dismissed.
bool drainAndCheckInput() {
    bool gotInput = false;

    // Keyboard
    ps2kbd_tick();
    int pressed;
    unsigned char key;
    while (ps2kbd_get_key(&pressed, &key)) {
        if (pressed) gotInput = true;
    }

    // Mouse: only the button-edge state matters; ignore motion deltas.
    int16_t dx, dy;
    int8_t  wheel;
    uint8_t buttons;
    (void)ps2_mouse_get_state(&dx, &dy, &wheel, &buttons);
    uint8_t edge_pressed = 0, edge_released = 0;
    ps2_mouse_consume_button_edges(&edge_pressed, &edge_released);
    if (edge_pressed & 0x07) gotInput = true;

#ifdef USB_HID_ENABLED
    {
        uint8_t hid_kc;
        int down;
        while (usbhid_get_key_action(&hid_kc, &down)) {
            if (down) gotInput = true;
        }
        usbhid_mouse_state_t um;
        usbhid_get_mouse_state(&um);
        if (um.buttons & 0x07) gotInput = true;
    }
#endif

    return gotInput;
}

// Swallow any pending input without checking it. Used at startup to
// clear stale presses queued before the welcome screen took over, so
// a key buffered during boot doesn't dismiss us instantly.
void flushPendingInput() {
    ps2kbd_tick();
    int pressed;
    unsigned char key;
    while (ps2kbd_get_key(&pressed, &key)) { /* discard */ }

    int16_t dx, dy;
    int8_t  wheel;
    uint8_t buttons;
    (void)ps2_mouse_get_state(&dx, &dy, &wheel, &buttons);
    uint8_t ep = 0, er = 0;
    ps2_mouse_consume_button_edges(&ep, &er);

#ifdef USB_HID_ENABLED
    {
        uint8_t hid_kc;
        int down;
        while (usbhid_get_key_action(&hid_kc, &down)) { /* discard */ }
        usbhid_mouse_state_t um;
        usbhid_get_mouse_state(&um);
        (void)um;
    }
#endif
}

inline uint32_t millis_now() {
    return time_us_32() / 1000u;
}

} // namespace

extern "C" void frank_fodder_show_welcome(uint32_t timeoutMs) {
    uint8_t *fb = graphics_get_buffer();
    if (!fb) return;

    installPalette();
    initSinTable();

    // Drop anything the input drivers buffered before we got here so
    // the welcome doesn't dismiss itself on a stale boot-time keypress.
    flushPendingInput();

    const uint32_t startMs = millis_now();

    // Phase boundaries — see frank-quest welcome for the original
    // scheduling logic. Same intent here, just adapted to 240H.
    constexpr uint32_t kIntroMaxMs = 4000;
    uint32_t tickerStartMs  = 0;
    uint32_t tickerDoneMs   = 0;
    uint32_t lockEndMs      = 0;
    uint32_t exitDeadlineMs = 0;

    constexpr uint32_t kIntroLineStart    = 0;
    constexpr uint32_t kIntroLineDuration = 400;
    constexpr uint32_t kIntroFadeStart    = 100;
    constexpr uint32_t kIntroFadeDuration = 1100;
    constexpr uint32_t kIntroFallStart    = 150;

    constexpr uint32_t kOutroLineStart    = 0;
    constexpr uint32_t kOutroLineDuration = 400;
    constexpr uint32_t kOutroFadeStart    = 300;
    constexpr uint32_t kOutroFadeDuration = 1800;
    constexpr uint32_t kOutroFallStart    = 700;

    const int titleLen      = (int)strlen(kTitleText);
    int titleYOffset[32]    = { 0 };
    int titleVel[32]        = { 0 };
    bool titleStarted[32]   = { false };
    bool titleSettled[32]   = { false };
    bool outroStarted[32]   = { false };

    const uint8_t kStaggerMs = 40;
    const uint8_t kSeedRng[16] = {
        13, 5, 21, 9, 27, 17, 3, 31, 11, 25, 7, 19, 1, 29, 15, 23
    };

    for (int i = 0; i < titleLen; ++i) {
        if (kTitleText[i] == ' ') continue;
        titleYOffset[i] = -(kTitleY0 + kTitleH + 8);
    }

    int lineX0 = 0;
    int lineX1 = 0;

    int lastFadeT = -1;
    fadeMountains(256);
    lastFadeT = 256;

    constexpr uint32_t kFrameMs = 16;
    uint32_t nextFrameMs = millis_now();

    while (true) {
        const uint32_t now     = millis_now();
        const uint32_t elapsed = now - startMs;

        if (tickerStartMs == 0) {
            bool allSettled = true;
            for (int i = 0; i < titleLen; ++i) {
                if (kTitleText[i] == ' ') continue;
                if (!titleSettled[i])     { allSettled = false; break; }
            }
            const bool fallActive = elapsed >= kIntroFallStart;
            if ((allSettled && fallActive) || elapsed >= kIntroMaxMs) {
                tickerStartMs  = elapsed;
                tickerDoneMs   = tickerStartMs + tickerDurationMs();
                lockEndMs      = tickerDoneMs + 5000u;
                exitDeadlineMs =
                    (timeoutMs > lockEndMs) ? timeoutMs : lockEndMs;
            }
        }

        if (tickerStartMs != 0 && elapsed >= exitDeadlineMs) break;

        if (drainAndCheckInput()) break;

        const bool inIntro = (tickerStartMs == 0);
        const bool inOutro = (tickerStartMs != 0) && (elapsed >= tickerDoneMs);
        const uint32_t introT = elapsed;
        const uint32_t outroT = inOutro ? (elapsed - tickerDoneMs) : 0;

        // ---- Glow line --------------------------------------------
        if (inIntro) {
            lineX0 = 0;
            if (introT < kIntroLineStart) {
                lineX1 = 0;
            } else {
                const uint32_t dt = introT - kIntroLineStart;
                lineX1 = dt >= kIntroLineDuration
                          ? kScreenW
                          : (int)((int64_t)dt * kScreenW / kIntroLineDuration);
            }
        } else if (inOutro) {
            lineX1 = kScreenW;
            if (outroT < kOutroLineStart) {
                lineX0 = 0;
            } else {
                const uint32_t dt = outroT - kOutroLineStart;
                lineX0 = dt >= kOutroLineDuration
                          ? kScreenW
                          : (int)((int64_t)dt * kScreenW / kOutroLineDuration);
            }
        } else {
            lineX0 = 0;
            lineX1 = kScreenW;
        }

        // ---- Mountain fade ----------------------------------------
        int fadeT = 0;
        if (inIntro) {
            if (introT < kIntroFadeStart) {
                fadeT = 256;
            } else {
                const uint32_t dt = introT - kIntroFadeStart;
                fadeT = dt >= kIntroFadeDuration
                          ? 0
                          : 256 - (int)((int64_t)dt * 256 / kIntroFadeDuration);
            }
        } else if (inOutro && outroT >= kOutroFadeStart) {
            const uint32_t dt = outroT - kOutroFadeStart;
            fadeT = dt >= kOutroFadeDuration
                      ? 256
                      : (int)((int64_t)dt * 256 / kOutroFadeDuration);
        }
        if (fadeT != lastFadeT) {
            fadeMountains(fadeT);
            lastFadeT = fadeT;
        }

        // ---- Title physics ----------------------------------------
        if (inIntro && introT >= kIntroFallStart) {
            const uint32_t dt = introT - kIntroFallStart;
            for (int i = 0; i < titleLen; ++i) {
                if (kTitleText[i] == ' ') continue;
                if (titleSettled[i])      continue;

                const uint32_t startDelay = (uint32_t)i * kStaggerMs;
                if (!titleStarted[i] && dt >= startDelay) {
                    titleStarted[i] = true;
                    titleVel[i] = (kSeedRng[i & 15] & 0x07) << 6;
                }
                if (!titleStarted[i]) continue;

                titleVel[i] += 115;
                titleYOffset[i] += titleVel[i] >> 8;

                if (titleYOffset[i] >= 0) {
                    if (titleVel[i] < 256) {
                        titleYOffset[i] = 0;
                        titleVel[i]     = 0;
                        titleSettled[i] = true;
                    } else {
                        titleYOffset[i] = -titleYOffset[i];
                        titleVel[i]     = -(titleVel[i] * 35 / 100);
                    }
                }
            }
        }

        if (inOutro && outroT >= kOutroFallStart) {
            const uint32_t dt = outroT - kOutroFallStart;
            for (int i = 0; i < titleLen; ++i) {
                if (kTitleText[i] == ' ') continue;
                const uint32_t startDelay = (uint32_t)i * kStaggerMs;
                if (!outroStarted[i] && dt >= startDelay) {
                    outroStarted[i] = true;
                    titleYOffset[i] = 0;
                    titleVel[i]     = -((kSeedRng[i & 15] & 0x07) << 6);
                }
                if (!outroStarted[i]) continue;

                titleVel[i] += 115;
                titleYOffset[i] += titleVel[i] >> 8;
            }
        }

        // ---- Render ------------------------------------------------
        // Wait for vblank so writes don't tear against the scanline
        // DMA, then paint the frame.
        hdmi_wait_for_vblank();

        drawSky(fb);
        drawMountains(fb, elapsed);
        drawPalms(fb, elapsed);
        drawHelicopters(fb, elapsed);

        if (inIntro || (inOutro && outroT >= kOutroFallStart)) {
            drawTitleFalling(fb, titleYOffset);
        } else {
            drawTitle(fb);
        }

        if (!inIntro) {
            drawFooter(fb);
        }
        drawGlowLine(fb, lineX0, lineX1);

        if (!inIntro && !inOutro) {
            drawTicker(fb, elapsed - tickerStartMs);
        }

        // Frame pacing — same 60 FPS budget as cabal.
        nextFrameMs += kFrameMs;
        const uint32_t after = millis_now();
        if ((int32_t)(nextFrameMs - after) > 0) {
            sleep_ms(nextFrameMs - after);
        } else {
            nextFrameMs = after;
        }
    }

    // Clear the framebuffer on exit so the next stage starts clean.
    memset(fb, 0, kScreenW * kScreenH);
    hdmi_wait_for_vblank();
}

// =====================================================================
// SD-card error screen
// =====================================================================
//
// Displayed when the SD card cannot be mounted or the /fodder data
// directory is missing. Shows a centered red panel with a clear error
// message, a hint about what the user needs to do, and a slowly pulsing
// indicator so the user can tell the system isn't frozen.
//
// Loops forever — there is nothing the firmware can do without game
// data on the SD card. User must power-cycle after fixing the card.

namespace {

// Reuse a small palette for the error screen. Lives in slots 0..7 so it
// doesn't collide with anything the game would later install (the game
// owns 0..255 too, but this screen is terminal — control never returns
// to the game from here).
enum : uint8_t {
    kErrColBg     = 0,    // dark blue background
    kErrColPanel  = 1,    // panel fill
    kErrColBorder = 2,    // panel border (warning red)
    kErrColTitle  = 3,    // title text (bright red)
    kErrColText   = 4,    // body text (white)
    kErrColDim    = 5,    // hint text (light grey)
    kErrColAccent = 6,    // pulsing indicator
    kErrColShadow = 7,    // text drop shadow (near-black)
};

void installErrorPalette() {
    graphics_set_palette(kErrColBg,     pack888(0x10, 0x14, 0x28));
    graphics_set_palette(kErrColPanel,  pack888(0x28, 0x18, 0x18));
    graphics_set_palette(kErrColBorder, pack888(0xc8, 0x30, 0x30));
    graphics_set_palette(kErrColTitle,  pack888(0xff, 0x60, 0x60));
    graphics_set_palette(kErrColText,   pack888(0xf0, 0xf0, 0xf0));
    graphics_set_palette(kErrColDim,    pack888(0xa0, 0xa0, 0xb0));
    graphics_set_palette(kErrColAccent, pack888(0xff, 0xc0, 0x40));
    graphics_set_palette(kErrColShadow, pack888(0x00, 0x00, 0x00));
}

void fillRect(uint8_t *fb, int x, int y, int w, int h, uint8_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > kScreenW) w = kScreenW - x;
    if (y + h > kScreenH) h = kScreenH - y;
    if (w <= 0 || h <= 0) return;
    for (int row = 0; row < h; ++row) {
        memset(fb + (y + row) * kScreenW + x, color, w);
    }
}

// Centered text helper that draws a 1-px shadow.
void drawCentered(uint8_t *fb, int y, const char *s, uint8_t color) {
    const int w = (int)strlen(s) * kFontCellW;
    const int x = (kScreenW - w) / 2;
    drawText(fb, x + 1, y + 1, s, kErrColShadow);
    drawText(fb, x,     y,     s, color);
}

} // namespace

// =====================================================================
// Loading screen
// =====================================================================
//
// Painted once after the welcome screen exits and held on the framebuffer
// while SD mount, FatFS chdir, plugin load, and intro setup take their
// time. The HDMI driver scans out the same buffer continuously, so as
// long as nothing else writes to it the user sees a stable "loading..."
// panel instead of a black screen.

extern "C" void frank_fodder_show_loading(const char *line1, const char *line2) {
    uint8_t *fb = graphics_get_buffer();
    if (!fb) return;

    installErrorPalette();   // reuses the dark-blue/panel palette

    // Panel layout — narrower and shorter than the SD-error screen so
    // the message reads as transient rather than terminal.
    constexpr int kPanelX = 40;
    constexpr int kPanelW = kScreenW - 2 * kPanelX;
    constexpr int kPanelY = 84;
    constexpr int kPanelH = 72;

    hdmi_wait_for_vblank();

    fillRect(fb, 0, 0, kScreenW, kScreenH, kErrColBg);
    fillRect(fb, kPanelX,     kPanelY,     kPanelW,     kPanelH,     kErrColAccent);
    fillRect(fb, kPanelX + 2, kPanelY + 2, kPanelW - 4, kPanelH - 4, kErrColPanel);

    drawCentered(fb, kPanelY + 14, "FRANK FODDER", kErrColAccent);

    if (line1 && line1[0]) {
        drawCentered(fb, kPanelY + 32, line1, kErrColText);
    }
    if (line2 && line2[0]) {
        drawCentered(fb, kPanelY + 48, line2, kErrColDim);
    }
}

extern "C" void frank_fodder_show_sd_error(const char *line1, const char *line2) {
    uint8_t *fb = graphics_get_buffer();
    if (!fb) {
        // No HDMI yet — just halt. main.c already printed the error to
        // serial, so the developer still has a way to diagnose.
        while (true) tight_loop_contents();
    }

    installErrorPalette();

    // Panel layout — centered, leaves 16 px gutter on each side.
    constexpr int kPanelX = 16;
    constexpr int kPanelW = kScreenW - 2 * kPanelX;
    constexpr int kPanelY = 36;
    constexpr int kPanelH = kScreenH - 2 * kPanelY;

    uint32_t frame = 0;
    constexpr uint32_t kFrameMs = 33;   // 30 FPS, the indicator pulses slowly anyway

    while (true) {
        hdmi_wait_for_vblank();

        // Background.
        fillRect(fb, 0, 0, kScreenW, kScreenH, kErrColBg);

        // Panel with a warning border (1 px outer + 1 px inner gap).
        fillRect(fb, kPanelX,     kPanelY,     kPanelW,     kPanelH,     kErrColBorder);
        fillRect(fb, kPanelX + 2, kPanelY + 2, kPanelW - 4, kPanelH - 4, kErrColPanel);

        // Title — large, in red.
        drawCentered(fb, kPanelY + 14, "FRANK FODDER", kErrColTitle);
        drawCentered(fb, kPanelY + 28, "SD CARD ERROR", kErrColTitle);

        // Body — two caller-supplied lines (the actual error).
        if (line1 && line1[0]) {
            drawCentered(fb, kPanelY + 56, line1, kErrColText);
        }
        if (line2 && line2[0]) {
            drawCentered(fb, kPanelY + 70, line2, kErrColText);
        }

        // Hint block.
        drawCentered(fb, kPanelY + 96,  "PLEASE INSERT A FAT-FORMATTED MICROSD",  kErrColDim);
        drawCentered(fb, kPanelY + 108, "CARD WITH THE GAME DATA IN /FODDER",     kErrColDim);
        drawCentered(fb, kPanelY + 120, "THEN POWER-CYCLE THE BOARD.",            kErrColDim);

        // Pulsing indicator at the bottom of the panel — 1 Hz heartbeat
        // so the user can see the firmware is alive even though it's
        // stuck. Phase derived from frame count, not wall clock, so a
        // missed frame can't strobe.
        const int phase = (int)(frame & 0x3F);          // 64 frames period
        const int amp = isin(phase * (kSinSize / 64));  // -127..127
        const int level = (amp + 128) >> 1;             // 0..127
        const uint8_t pulse = (uint8_t)(level > 96 ? kErrColAccent
                                                   : level > 32 ? kErrColTitle
                                                                : kErrColPanel);
        const int dotY = kPanelY + kPanelH - 14;
        for (int i = 0; i < 3; ++i) {
            fillRect(fb, kScreenW / 2 - 16 + i * 16 - 2, dotY, 4, 4, pulse);
        }

        ++frame;
        sleep_ms(kFrameMs);
    }
}

#endif /* OPENFODDER_RP2350 */
