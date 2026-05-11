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
 * sdl_stub.h - Minimal SDL3 type stubs for RP2350 (no SDL available)
 *
 * Provides just enough types and function stubs so that existing SDL-using
 * code in cWindow / cSurface compiles. The actual rendering path is overridden
 * by cWindow_RP2350 which never calls these stubs.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>   /* malloc/free for SDL_CreateSurfaceFrom */

/* Pico SDK for SDL_Delay / SDL_GetTicks */
#include "pico/stdlib.h"
#include "pico/time.h"

/* -------------------------------------------------------------------------
 * Basic SDL types
 * --------------------------------------------------------------------- */

typedef uint8_t  Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef int32_t  Sint32;
typedef int64_t  Sint64;

/* -------------------------------------------------------------------------
 * SDL_Surface / SDL_Texture / SDL_Renderer / SDL_Window stubs
 * --------------------------------------------------------------------- */

typedef struct SDL_Surface {
    int w, h;
    int pitch;
    void *pixels;
    uint32_t format;
} SDL_Surface;

typedef struct SDL_Texture {
    int w, h;
} SDL_Texture;

typedef struct SDL_Renderer {
    int dummy;
} SDL_Renderer;

typedef struct SDL_Window {
    int dummy;
} SDL_Window;

typedef struct SDL_Mutex {
    int dummy;
} SDL_Mutex;

/* -------------------------------------------------------------------------
 * SDL_PixelFormat values (just the constants we reference)
 * --------------------------------------------------------------------- */
#define SDL_PIXELFORMAT_XRGB8888  0x16161804u
#define SDL_TEXTUREACCESS_STREAMING 1
#define SDL_SCALEMODE_NEAREST  0
#define SDL_SCALEMODE_LINEAR   1
#define SDL_BLENDMODE_ADD      2
#define SDL_BLENDMODE_NONE     0

/* -------------------------------------------------------------------------
 * SDL_Rect
 * --------------------------------------------------------------------- */
typedef struct SDL_Rect {
    int x, y, w, h;
} SDL_Rect;

typedef struct SDL_FRect {
    float x, y, w, h;
} SDL_FRect;

typedef struct SDL_Color {
    Uint8 r, g, b, a;
} SDL_Color;

typedef Uint32 SDL_DisplayID;

typedef struct SDL_DisplayMode {
    SDL_DisplayID displayID;
    Uint32 format;
    int w, h;
    float pixel_density;
    float refresh_rate;
} SDL_DisplayMode;

/* -------------------------------------------------------------------------
 * SDL keyboard / scancode stubs
 * --------------------------------------------------------------------- */
typedef int SDL_Scancode;
typedef int SDL_Keycode;

#define SDL_SCANCODE_UNKNOWN      0
#define SDL_SCANCODE_A            4
#define SDL_SCANCODE_ESCAPE       41
#define SDL_SCANCODE_RETURN       40
#define SDL_SCANCODE_SPACE        44
#define SDL_SCANCODE_LEFT         80
#define SDL_SCANCODE_RIGHT        79
#define SDL_SCANCODE_UP           82
#define SDL_SCANCODE_DOWN         81
#define SDL_SCANCODE_F1           58
#define SDL_SCANCODE_F2           59
#define SDL_SCANCODE_F3           60
#define SDL_SCANCODE_F4           61
#define SDL_SCANCODE_F5           62
#define SDL_SCANCODE_F6           63
#define SDL_SCANCODE_F7           64
#define SDL_SCANCODE_F8           65
#define SDL_SCANCODE_F9           66
#define SDL_SCANCODE_F10          67
#define SDL_SCANCODE_F11          68
#define SDL_SCANCODE_F12          69
#define SDL_SCANCODE_LSHIFT       225
#define SDL_SCANCODE_RSHIFT       229
#define SDL_SCANCODE_LCTRL        224
#define SDL_SCANCODE_RCTRL        228
#define SDL_SCANCODE_LALT         226
#define SDL_SCANCODE_RALT         230

/* Additional scancodes used by Fodder.cpp and GUI_Element.cpp */
#define SDL_SCANCODE_1            30
#define SDL_SCANCODE_2            31
#define SDL_SCANCODE_3            32
#define SDL_SCANCODE_4            33
#define SDL_SCANCODE_5            34
#define SDL_SCANCODE_6            35
#define SDL_SCANCODE_7            36
#define SDL_SCANCODE_8            37
#define SDL_SCANCODE_9            38
#define SDL_SCANCODE_0            39
#define SDL_SCANCODE_P            19
#define SDL_SCANCODE_M            16
#define SDL_SCANCODE_Z            29
#define SDL_SCANCODE_MINUS        45
#define SDL_SCANCODE_EQUALS       46
#define SDL_SCANCODE_BACKSPACE    42
#define SDL_SCANCODE_KP_PLUS      87
#define SDL_SCANCODE_KP_MINUS     86
#define SDL_SCANCODE_KP_ENTER     88
#define SDL_SCANCODE_KP_DIVIDE    84

#define SDL_NUM_SCANCODES         512

typedef struct SDL_Keysym {
    SDL_Scancode scancode;
    SDL_Keycode  sym;
    Uint16       mod;
} SDL_Keysym;

/* -------------------------------------------------------------------------
 * SDL_Event stubs
 * --------------------------------------------------------------------- */
#define SDL_EVENT_QUIT                0x100
#define SDL_EVENT_KEY_DOWN            0x300
#define SDL_EVENT_KEY_UP              0x301
#define SDL_EVENT_MOUSE_MOTION        0x400
#define SDL_EVENT_MOUSE_BUTTON_DOWN   0x401
#define SDL_EVENT_MOUSE_BUTTON_UP     0x402
#define SDL_EVENT_MOUSE_WHEEL         0x403
#define SDL_EVENT_WINDOW_FOCUS_GAINED 0x204
#define SDL_EVENT_WINDOW_FOCUS_LOST   0x205
#define SDL_EVENT_WINDOW_RESIZED      0x206
#define SDL_EVENT_WINDOW_MOUSE_ENTER  0x208
#define SDL_EVENT_WINDOW_MOUSE_LEAVE  0x209
#define SDL_EVENT_FINGER_DOWN         0x700
#define SDL_EVENT_FINGER_UP           0x701
#define SDL_EVENT_FINGER_MOTION       0x702

/* SDL_Init flags */
#define SDL_INIT_VIDEO  0x00000020u
#define SDL_INIT_AUDIO  0x00000010u

/* SDL_SetWindowPosition special values */
#define SDL_WINDOWPOS_CENTERED  0x2FFF0000u
#define SDL_WINDOWPOS_UNDEFINED 0x1FFF0000u

#define SDL_BUTTON_LEFT   1
#define SDL_BUTTON_MIDDLE 2
#define SDL_BUTTON_RIGHT  3
#define SDL_BUTTON_MASK(X)  (1u << ((X)-1))

/* SDL3: SDL_KeyboardEvent has scancode directly (no nested keysym) */
typedef struct SDL_KeyboardEvent {
    Uint32       type;
    Uint32       reserved;
    Uint64       timestamp;
    Uint32       windowID;
    Uint32       which;
    SDL_Scancode scancode;
    SDL_Keycode  key;
    Uint16       mod;
    Uint16       raw;
    bool         down;
    bool         repeat;
} SDL_KeyboardEvent;

typedef struct SDL_MouseMotionEvent {
    Uint32  type;
    Uint32  timestamp;
    Uint32  windowID;
    Uint32  which;
    Uint32  state;
    float   x, y;
    float   xrel, yrel;
} SDL_MouseMotionEvent;

typedef struct SDL_MouseButtonEvent {
    Uint32  type;
    Uint32  timestamp;
    Uint32  windowID;
    Uint32  which;
    Uint8   button;
    Uint8   state;
    Uint8   clicks;
    Uint8   padding1;
    float   x, y;
} SDL_MouseButtonEvent;

typedef struct SDL_MouseWheelEvent {
    Uint32  type;
    Uint32  timestamp;
    Uint32  windowID;
    Uint32  which;
    float   x, y;
    Uint32  direction;
    float   mouseX, mouseY;
} SDL_MouseWheelEvent;

typedef struct SDL_WindowEvent {
    Uint32  type;
    Uint32  timestamp;
    Uint32  windowID;
    Sint32  data1, data2;
} SDL_WindowEvent;

typedef struct SDL_TouchFingerEvent {
    Uint32  type;
    Uint32  timestamp;
    Sint64  touchId;
    Sint64  fingerId;
    float   x, y;
    float   dx, dy;
    float   pressure;
    Uint32  windowID;
} SDL_TouchFingerEvent;

typedef union SDL_Event {
    Uint32                type;
    SDL_KeyboardEvent     key;
    SDL_MouseMotionEvent  motion;
    SDL_MouseButtonEvent  button;
    SDL_MouseWheelEvent   wheel;
    SDL_WindowEvent       window;
    SDL_TouchFingerEvent  tfinger;
    Uint8                 padding[56];
} SDL_Event;

/* -------------------------------------------------------------------------
 * SDL hint constants (referenced in Window.cpp SetMouseSpeed)
 * --------------------------------------------------------------------- */
#define SDL_HINT_MOUSE_RELATIVE_WARP_MOTION  "SDL_MOUSE_RELATIVE_WARP_MOTION"
#define SDL_HINT_MOUSE_RELATIVE_SPEED_SCALE  "SDL_MOUSE_RELATIVE_SPEED_SCALE"
#define SDL_HINT_OVERRIDE 1

/* -------------------------------------------------------------------------
 * SDL function stubs (all no-ops / safe returns)
 * --------------------------------------------------------------------- */

static inline bool SDL_Init(Uint32 flags) { (void)flags; return true; }
static inline void SDL_Quit(void) {}

static inline SDL_Window* SDL_CreateWindow(const char *t, int w, int h, Uint32 f) {
    (void)t; (void)w; (void)h; (void)f; return NULL;
}
static inline void SDL_DestroyWindow(SDL_Window *w) { (void)w; }
static inline SDL_Renderer* SDL_CreateRenderer(SDL_Window *w, const char *n) {
    (void)w; (void)n; return NULL;
}
static inline void SDL_DestroyRenderer(SDL_Renderer *r) { (void)r; }

static inline SDL_Surface* SDL_CreateSurface(int w, int h, Uint32 fmt) {
    (void)fmt;
    SDL_Surface *s = (SDL_Surface*)malloc(sizeof(SDL_Surface));
    if (!s) return NULL;
    s->w = w; s->h = h; s->pitch = w * 4; s->pixels = NULL; s->format = fmt;
    return s;
}
static inline void SDL_DestroySurface(SDL_Surface *s) { if (s) free(s); }
static inline int SDL_FillSurfaceRect(SDL_Surface *s, const SDL_Rect *r, Uint32 c) {
    (void)s; (void)r; (void)c; return 0;
}
static inline int SDL_LockSurface(SDL_Surface *s) { (void)s; return 0; }
static inline void SDL_UnlockSurface(SDL_Surface *s) { (void)s; }

static inline SDL_Texture* SDL_CreateTexture(SDL_Renderer *r, Uint32 fmt, int acc, int w, int h) {
    (void)r; (void)fmt; (void)acc;
    SDL_Texture *t = (SDL_Texture*)malloc(sizeof(SDL_Texture));
    if (!t) return NULL;
    t->w = w; t->h = h;
    return t;
}
static inline void SDL_DestroyTexture(SDL_Texture *t) { if (t) free(t); }
static inline int SDL_SetTextureScaleMode(SDL_Texture *t, int m) { (void)t; (void)m; return 0; }
static inline int SDL_SetTextureBlendMode(SDL_Texture *t, int m) { (void)t; (void)m; return 0; }
static inline int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) { (void)t; (void)a; return 0; }
static inline int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b) {
    (void)t; (void)r; (void)g; (void)b; return 0;
}
static inline int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *p, int pitch) {
    (void)t; (void)r; (void)p; (void)pitch; return 0;
}
static inline int SDL_RenderTexture(SDL_Renderer *r, SDL_Texture *t, const SDL_FRect *s, const SDL_FRect *d) {
    (void)r; (void)t; (void)s; (void)d; return 0;
}
static inline int SDL_RenderPresent(SDL_Renderer *r) { (void)r; return 0; }
static inline int SDL_RenderClear(SDL_Renderer *r) { (void)r; return 0; }
static inline int SDL_SetRenderLogicalPresentation(SDL_Renderer *r, int w, int h, int m) {
    (void)r; (void)w; (void)h; (void)m; return 0;
}

static inline bool SDL_PollEvent(SDL_Event *e) { (void)e; return false; }

static inline void SDL_Delay(Uint32 ms) { sleep_ms(ms); }
static inline Uint32 SDL_GetTicks(void) { return to_ms_since_boot(get_absolute_time()); }

static inline SDL_Mutex* SDL_CreateMutex(void) { return NULL; }
static inline void SDL_DestroyMutex(SDL_Mutex *m) { (void)m; }
static inline int SDL_LockMutex(SDL_Mutex *m) { (void)m; return 0; }
static inline int SDL_UnlockMutex(SDL_Mutex *m) { (void)m; return 0; }

static inline bool SDL_SetWindowRelativeMouseMode(SDL_Window *w, bool e) { (void)w; (void)e; return true; }
static inline bool SDL_WarpMouseInWindow(SDL_Window *w, float x, float y) { (void)w; (void)x; (void)y; return true; }
static inline bool SDL_HideCursor(void) { return true; }
static inline bool SDL_ShowCursor(void) { return true; }
static inline bool SDL_SetWindowTitle(SDL_Window *w, const char *t) { (void)w; (void)t; return true; }
static inline bool SDL_SetWindowSize(SDL_Window *w, int x, int y) { (void)w; (void)x; (void)y; return true; }
static inline bool SDL_SetWindowFullscreen(SDL_Window *w, bool f) { (void)w; (void)f; return true; }
static inline bool SDL_GetWindowBordersSize(SDL_Window *w, int *t, int *l, int *b, int *r) {
    (void)w; if(t)*t=0; if(l)*l=0; if(b)*b=0; if(r)*r=0; return true;
}
static inline bool SDL_GetWindowPosition(SDL_Window *w, int *x, int *y) {
    (void)w; if(x)*x=0; if(y)*y=0; return true;
}
static inline bool SDL_SetWindowPosition(SDL_Window *w, int x, int y) { (void)w; (void)x; (void)y; return true; }
static inline bool SDL_SetHintWithPriority(const char *n, const char *v, int p) {
    (void)n; (void)v; (void)p; return true;
}
static inline bool SDL_SetHint(const char *n, const char *v) {
    (void)n; (void)v; return true;
}
static inline bool SDL_GetMouseState(float *x, float *y) { if(x)*x=0; if(y)*y=0; return false; }
static inline Uint32 SDL_GetRelativeMouseState(float *x, float *y) { if(x)*x=0; if(y)*y=0; return 0; }
static inline bool SDL_CaptureMouse(bool enabled) { (void)enabled; return true; }
static inline bool SDL_GetWindowMouseGrab(SDL_Window *w) { (void)w; return false; }
static inline bool SDL_WarpMouseGlobal(float x, float y) { (void)x; (void)y; return true; }
static inline bool SDL_GetWindowSize(SDL_Window *w, int *x, int *y) {
    (void)w; if(x)*x=320; if(y)*y=240; return true;
}
static inline int SDL_GetRenderOutputSize(SDL_Renderer *r, int *w, int *h) {
    (void)r; if(w)*w=320; if(h)*h=240; return 0;
}
static inline SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 1; }
static inline SDL_DisplayID SDL_GetDisplayForWindow(SDL_Window *w) { (void)w; return 1; }
static inline const SDL_DisplayMode* SDL_GetCurrentDisplayMode(SDL_DisplayID id) {
    static SDL_DisplayMode dm = {0};
    (void)id; dm.w=320; dm.h=240; dm.refresh_rate=50.0f; return &dm;
}
static inline SDL_Window* SDL_GetMouseFocus(void) { return NULL; }
static inline bool SDL_SetRenderVSync(SDL_Renderer *r, int v) { (void)r; (void)v; return true; }
static inline bool SDL_SetRenderDrawColor(SDL_Renderer *r, Uint8 R, Uint8 G, Uint8 B, Uint8 A) {
    (void)r; (void)R; (void)G; (void)B; (void)A; return true;
}
static inline float SDL_GetDisplayContentScale(int i) { (void)i; return 1.0f; }

/* SDL_GetError - always empty on bare metal */
static inline const char* SDL_GetError(void) { return ""; }

/* -------------------------------------------------------------------------
 * SDL Audio stubs (Sound_Amiga uses SDL audio; guarded via #ifdef RP2350
 * but types still need to exist for compilation of non-guarded code)
 * --------------------------------------------------------------------- */
#define SDL_AUDIO_S16LE           0x8010
#define SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ((Uint32)0xFFFFFFFF)
#define SDLCALL

typedef struct SDL_AudioSpec {
    int    freq;
    Uint16 format;
    Uint8  channels;
} SDL_AudioSpec;

typedef struct SDL_AudioStream {
    int dummy;
} SDL_AudioStream;

static inline SDL_AudioStream* SDL_OpenAudioDeviceStream(Uint32 dev, const SDL_AudioSpec *spec,
    void (*cb)(void*, SDL_AudioStream*, int, int), void *userdata)
{ (void)dev; (void)spec; (void)cb; (void)userdata; return NULL; }

static inline int SDL_PutAudioStreamData(SDL_AudioStream *s, const void *buf, int len)
{ (void)s; (void)buf; (void)len; return 0; }

static inline bool SDL_ResumeAudioStreamDevice(SDL_AudioStream *s) { (void)s; return true; }
static inline bool SDL_PauseAudioStreamDevice(SDL_AudioStream *s)  { (void)s; return true; }
static inline void SDL_DestroyAudioStream(SDL_AudioStream *s)       { (void)s; }
static inline int SDL_ClearAudioStream(SDL_AudioStream *s)          { (void)s; return 0; }

/* -------------------------------------------------------------------------
 * SDL pixel format stubs (referenced by Surface.cpp palette code)
 * --------------------------------------------------------------------- */
typedef Uint32 SDL_PixelFormat;
#define SDL_PIXELFORMAT_UNKNOWN 0

typedef struct SDL_PixelFormatDetails {
    SDL_PixelFormat format;
    Uint8 bits_per_pixel;
    Uint8 bytes_per_pixel;
    Uint8 padding[2];
    Uint32 Rmask, Gmask, Bmask, Amask;
    Uint8  Rbits, Gbits, Bbits, Abits;
    Uint8  Rshift, Gshift, Bshift, Ashift;
} SDL_PixelFormatDetails;

static inline const SDL_PixelFormatDetails* SDL_GetPixelFormatDetails(SDL_PixelFormat fmt) {
    (void)fmt; return NULL;
}
static inline Uint32 SDL_MapRGB(const SDL_PixelFormatDetails *fmt, const void *pal,
    Uint8 r, Uint8 g, Uint8 b)
{ (void)fmt; (void)pal; return (Uint32)((r<<16)|(g<<8)|b); }

static inline SDL_PixelFormat SDL_GetPixelFormatForMasks(int bpp,
    Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask)
{ (void)bpp; (void)Rmask; (void)Gmask; (void)Bmask; (void)Amask;
  return SDL_PIXELFORMAT_UNKNOWN; }

static inline SDL_Surface* SDL_CreateSurfaceFrom(int w, int h, SDL_PixelFormat fmt,
    void *pixels, int pitch)
{ (void)fmt; (void)pixels; (void)pitch;
  SDL_Surface *s = (SDL_Surface*)malloc(sizeof(SDL_Surface));
  if (!s) return NULL;
  s->w = w; s->h = h; s->pitch = pitch; s->pixels = pixels; s->format = fmt;
  return s; }

static inline SDL_Texture* SDL_CreateTextureFromSurface(SDL_Renderer *r, SDL_Surface *s) {
    (void)r; (void)s; return NULL; }

/* -------------------------------------------------------------------------
 * SDL_BYTEORDER for Surface.cpp LoadPng
 * --------------------------------------------------------------------- */
#define SDL_LIL_ENDIAN 1234
#define SDL_BIG_ENDIAN 4321
#define SDL_BYTEORDER  SDL_LIL_ENDIAN  /* RP2350 is little-endian */

/* -------------------------------------------------------------------------
 * std::mutex stub for bare-metal RP2350
 * arm-none-eabi libstdc++ has <mutex> but std::mutex requires gthreads.
 * lock_guard and unique_lock are available; only std::mutex is missing.
 * We back it with pico_sync mutex_t for real inter-core locking.
 * --------------------------------------------------------------------- */
#include "pico/mutex.h"

namespace std {
    struct mutex {
        ::mutex_t _m;
        mutex()  { ::mutex_init(&_m); }
        mutex(const mutex&)            = delete;
        mutex& operator=(const mutex&) = delete;
        void lock()    { ::mutex_enter_blocking(&_m); }
        void unlock()  { ::mutex_exit(&_m); }
        bool try_lock() { uint32_t owner; return ::mutex_try_enter(&_m, &owner); }
    };
    struct recursive_mutex {
        ::recursive_mutex_t _m;
        recursive_mutex()  { ::recursive_mutex_init(&_m); }
        recursive_mutex(const recursive_mutex&)            = delete;
        recursive_mutex& operator=(const recursive_mutex&) = delete;
        void lock()    { ::recursive_mutex_enter_blocking(&_m); }
        void unlock()  { ::recursive_mutex_exit(&_m); }
        bool try_lock() { return ::recursive_mutex_try_enter(&_m, nullptr); }
    };
} /* namespace std */
