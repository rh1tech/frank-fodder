/*
 * frank_fodder_welcome.cpp - Cold-boot welcome screen for frank-fodder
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
constexpr int kSkyBands = 16;
enum : uint8_t {
    kColShadow      = 0,
    kColSky0        = 1,
    kColSkyLast     = kColSky0 + kSkyBands - 1,   // 16
    kColMtnFar      = 17,
    kColMtnMid      = 18,
    kColMtnNear     = 19,
    kColTitle0      = 20,
    kColTitleLast   = 27,
    kColTicker      = 28,
    kColTickerGlow  = 29,
};

constexpr int kPaletteCount = 30;

const uint8_t kSkyKeyR[8] = { 0x10, 0x28, 0x4a, 0x76, 0xa2, 0xcc, 0xee, 0xff };
const uint8_t kSkyKeyG[8] = { 0x14, 0x18, 0x20, 0x2a, 0x44, 0x6e, 0xa4, 0xd8 };
const uint8_t kSkyKeyB[8] = { 0x40, 0x58, 0x66, 0x70, 0x70, 0x66, 0x60, 0x88 };

constexpr uint8_t kMtnFarRGB[3]  = { 0x40, 0x20, 0x50 };
constexpr uint8_t kMtnMidRGB[3]  = { 0x20, 0x10, 0x30 };
constexpr uint8_t kMtnNearRGB[3] = { 0x08, 0x06, 0x18 };

inline uint32_t pack888(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void installPalette() {
    // Index 0: drop-shadow / void
    graphics_set_palette(kColShadow, 0u);

    // Sky gradient: linear interpolation between 8 key stops, expanded
    // to 16 palette slots. drawSky() then dithers between adjacent
    // slots so transitions read continuous despite the 16-band palette.
    for (int i = 0; i < kSkyBands; ++i) {
        const int t    = i * (8 - 1);
        const int seg  = t / (kSkyBands - 1);
        const int rem  = t - seg * (kSkyBands - 1);
        const int span = kSkyBands - 1;
        const int r = kSkyKeyR[seg] + (kSkyKeyR[seg + 1] - kSkyKeyR[seg]) * rem / span;
        const int g = kSkyKeyG[seg] + (kSkyKeyG[seg + 1] - kSkyKeyG[seg]) * rem / span;
        const int b = kSkyKeyB[seg] + (kSkyKeyB[seg + 1] - kSkyKeyB[seg]) * rem / span;
        graphics_set_palette(kColSky0 + i, pack888((uint8_t)r, (uint8_t)g, (uint8_t)b));
    }

    // Mountain layers
    graphics_set_palette(kColMtnFar,  pack888(kMtnFarRGB[0],  kMtnFarRGB[1],  kMtnFarRGB[2]));
    graphics_set_palette(kColMtnMid,  pack888(kMtnMidRGB[0],  kMtnMidRGB[1],  kMtnMidRGB[2]));
    graphics_set_palette(kColMtnNear, pack888(kMtnNearRGB[0], kMtnNearRGB[1], kMtnNearRGB[2]));

    // Title gradient: classic demoscene fire (white → yellow → orange →
    // red → magenta).
    const uint8_t titR[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xe0, 0xa8, 0x60 };
    const uint8_t titG[8] = { 0xff, 0xf4, 0xd0, 0x90, 0x40, 0x18, 0x00, 0x00 };
    const uint8_t titB[8] = { 0xff, 0x80, 0x20, 0x00, 0x00, 0x00, 0x40, 0x80 };
    for (int i = 0; i < 8; ++i) {
        graphics_set_palette(kColTitle0 + i, pack888(titR[i], titG[i], titB[i]));
    }

    // Ticker text + warm glow underline.
    graphics_set_palette(kColTicker,     pack888(0xff, 0xff, 0xff));
    graphics_set_palette(kColTickerGlow, pack888(0xff, 0xa0, 0x10));
}

// Fade the three mountain palette slots toward the warm horizon sky color,
// parameterized by `t` = 0..256 where 0 is fully visible and 256 is fully
// merged with the horizon — the silhouettes dissolve into the sunset.
void fadeMountains(int t) {
    if (t < 0)   t = 0;
    if (t > 256) t = 256;
    const uint8_t targetR = kSkyKeyR[7];
    const uint8_t targetG = kSkyKeyG[7];
    const uint8_t targetB = kSkyKeyB[7];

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

// ---- Sky gradient -------------------------------------------------

constexpr int kSkyTop    = 0;
constexpr int kSkyBottom = 156;   // below this, mountains take over (tuned for 240H)

constexpr uint8_t kBayer4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

void drawSky(uint8_t *fb) {
    const int bandH = 16;
    for (int y = kSkyTop; y < kSkyBottom; ++y) {
        const int pos = (y - kSkyTop) * (kSkyBands - 1) * bandH /
                        (kSkyBottom - kSkyTop);
        int bandLo = pos / bandH;
        int weight = pos - bandLo * bandH;
        if (bandLo >= kSkyBands - 1) {
            bandLo = kSkyBands - 1;
            weight = 0;
        }
        const uint8_t cLo = (uint8_t)(kColSky0 + bandLo);
        const uint8_t cHi = (uint8_t)(kColSky0 + bandLo + (weight > 0 ? 1 : 0));
        uint8_t *row = fb + y * kScreenW;
        const uint8_t *bayerRow = kBayer4[y & 3];
        for (int x = 0; x < kScreenW; ++x) {
            row[x] = (weight > bayerRow[x & 3]) ? cHi : cLo;
        }
    }
}

// ---- Parallax mountains -------------------------------------------

constexpr int kPeakCount = 23;
const uint8_t kPeakHeights[kPeakCount] = {
    24, 10, 38,  6, 28, 48, 14, 34,  8, 22,
    44, 18, 30, 12, 40, 26,  4, 36, 20, 32,
    16, 46, 28,
};

struct MountainLayer {
    int     baseY;
    int     spacing;
    int     ampScale;
    int     pxPerSec;
    uint8_t color;
};

// Layer positions tuned for 320x240 (vs 320x200 in cabal). Preserves
// the depth/parallax read while filling the additional 40 px of height.
const MountainLayer kLayers[3] = {
    { 132, 38, 200,  18, kColMtnFar  },
    { 165, 30, 230,  52, kColMtnMid  },
    { 198, 22, 256, 130, kColMtnNear },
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
        hFixed = ((peak << 8) * local) /
                 (halfFixed > 0 ? halfFixed : 1);
    } else {
        const int t = local - halfFixed;
        hFixed = (peak << 8) -
                 ((peak << 8) * t) /
                 (halfFixed > 0 ? halfFixed : 1);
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
            if (top < 0)         top = 0;
            if (top > kScreenH)  top = kScreenH;
            vlineFromY(fb, x, top, kScreenH, L.color);
        }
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

    centered(vline,  108, kColTitle0);
    centered(byline, 122, kColTitle0 + 2);
    centered(url,    136, kColTitle0 + 2);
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
