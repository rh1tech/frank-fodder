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
// the first one, the game's own, in SRAM (src/fw/fo_engine.cpp)
uint8* fo_surface_alloc(cSurface* pFor, size_t pBytes);
void fo_surface_free(cSurface* pFor, uint8* pBuffer);
#endif

#define STB_IMAGE_IMPLEMENTATION
#include "Utils/stb_image.h"

cSurface::cSurface( size_t pWidth, size_t pHeight ) {
    mIsLoadedImage = false;
	mWidth = pWidth; 
	mHeight = pHeight;
	mPaletteAdjusting = false;

#ifndef OPENFODDER_RP2350
	// Create the screen buffer
	mSDLSurface = SDL_CreateSurface((int)pWidth, (int)pHeight, SDL_PIXELFORMAT_XRGB8888);
	mTexture = 0;

	if (!mSDLSurface) {
		g_Debugger->Error("SDLSurface not initialised");
		exit(1);
	}
    if (g_Window->GetRenderer()) {
        mTexture = SDL_CreateTexture((SDL_Renderer*)g_Window->GetRenderer(), SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, (int)pWidth, (int)pHeight);

		
		if (g_Fodder->mParams->mIntegerScaling || !g_Fodder->mWindow->isFullscreen()) {
			SDL_SetTextureScaleMode(mTexture, SDL_SCALEMODE_NEAREST);
		} else {
			SDL_SetTextureScaleMode(mTexture, SDL_SCALEMODE_LINEAR);
		}
        SDL_SetTextureBlendMode(mTexture, SDL_BLENDMODE_ADD);
        SDL_SetTextureAlphaMod(mTexture, 0xFF);
        SDL_SetTextureColorMod(mTexture, 0xFF, 0xFF, 0xFF);
    }
#else
	mSDLSurface = nullptr;
	mTexture = nullptr;
#endif /* OPENFODDER_RP2350 */

#ifdef OPENFODDER_RP2350
	mSurfaceBuffer = fo_surface_alloc(this, mWidth * mHeight);
#else
	mSurfaceBuffer = new uint8[ mWidth * mHeight ];
#endif
	mSurfaceBufferSaved = nullptr;	// from the first Save()
	mSurfaceBufferSize = mWidth * mHeight;
	
	clearBuffer();
#ifndef OPENFODDER_RP2350
	clearSDLSurface();
#endif
}

cSurface::cSurface(const cDimension& pDimension) : cSurface(pDimension.mWidth, pDimension.mHeight) {

}

cSurface::~cSurface() {
#ifdef OPENFODDER_RP2350
	fo_surface_free(this, mSurfaceBuffer);
#else
	delete[] mSurfaceBuffer;
#endif
	delete[] mSurfaceBufferSaved;

#ifndef OPENFODDER_RP2350
	SDL_DestroySurface( mSDLSurface );

	if(mTexture)
		SDL_DestroyTexture( mTexture );
#endif
}

void cSurface::clearSDLSurface( uint32 pColor ) {
#ifndef OPENFODDER_RP2350
	SDL_FillSurfaceRect(mSDLSurface, nullptr, pColor);
#else
	(void)pColor;
#endif
}

void cSurface::palette_SetToBlack() {

	for(size_t ColorID = 0; ColorID < g_MaxColors; ColorID++) {
		
		// Get the next color values
		mPalette[ColorID].mRed = 0;
		mPalette[ColorID].mGreen = 0;
		mPalette[ColorID].mBlue = 0;
	}

	surfaceSetToPalette();
}

void cSurface::palette_SetFromNew() {

	for (size_t cx = 0; cx < g_MaxColors; ++cx)
		mPalette[cx] = mPaletteNew[cx];
}

void cSurface::paletteNew_SetToBlack() {

	for (size_t cx = 0; cx < g_MaxColors; ++cx) {
		mPaletteNew[cx].mBlue = 0;
		mPaletteNew[cx].mRed = 0;
		mPaletteNew[cx].mGreen = 0;
	}

    mPaletteAdjusting = true;
}

void cSurface::paletteNew_SetDimmed(uint8 pScale) {
	for (size_t cx = 0; cx < g_MaxColors; ++cx) {
		mPaletteNew[cx].mRed = (uint8)((mPalette[cx].mRed * pScale) >> 8);
		mPaletteNew[cx].mGreen = (uint8)((mPalette[cx].mGreen * pScale) >> 8);
		mPaletteNew[cx].mBlue = (uint8)((mPalette[cx].mBlue * pScale) >> 8);
	}

	mPaletteAdjusting = true;
}

void cSurface::paletteSet( cPalette* pPalette, uint32 pColorID, uint32 pColors, bool pUseNow ) {

	// immediately switch to this new palette?
	if (pUseNow) {
		for (uint32 ColorID = pColorID; ColorID < pColorID + pColors; ++ColorID) {
			mPalette[ColorID] = pPalette[ColorID - pColorID];
		}

	} else {
		// No, we fade to it later
		for (uint32 ColorID = pColorID; ColorID < pColorID + pColors; ++ColorID) {
			mPaletteNew[ColorID] = pPalette[ColorID - pColorID];
		}
	}

	// Set the actual surface palette to mPalette
	surfaceSetToPalette();

	if (!pUseNow)
		mPaletteAdjusting = true;
}

/**
 * Fade each color of mPalette by a factor of 2, until mPalette reaches mPaletteNew
 *
 * @return True if still fading
 */
bool cSurface::palette_FadeTowardNew() {
	mPaletteAdjusting = false;

	// Loop each color
	for(size_t cx = 0; cx < g_MaxColors; ++cx ) {

		// Each component of the current color
		for( int i = 0; i < 3; ++i ) {

			// 8-bit channels (0..255) don't fit in int8 once we negate
			// for the delta. Promote to int16 before the subtraction so
			// values >127 step toward target correctly. The original
			// Amiga sources used 6-bit values where int8 was enough; the
			// 4-bit-replicated 8-bit promotion overflowed silently and
			// left bright colours (e.g. white text) stuck partway
			// through fades.
			int16 nw = (int16)mPaletteNew[cx].getPos(i);
			int16 cu = (int16)mPalette[cx].getPos(i);

			// Difference between current and target
			int16 d = nw - cu;

			// No Difference?
			if(!d)
				continue;

			// We divide by two, 3 times, unless we reach 1 (the last possible enabled bit)
			if( d != 1 ) {
				d >>= 1;

				if( d != 1 ) {
					d >>= 1;

					if( d != 1 )
						d >>= 1;
				}
			}

			// loc_13918
			// Set the new color
			mPalette[cx].setPos(i, (uint8)(cu + d));

			// Still fading
			mPaletteAdjusting = true;
		}
	}

	surfaceSetToPalette();
	return !mPaletteAdjusting;
}

/**
 * Immediately apply mPalette to the surface palette
 */
void cSurface::surfaceSetToPalette() {

	for(size_t cx = 0; cx < g_MaxColors; ++cx )
		paletteSDLColorSet( cx, &mPalette[cx] );
}

/**
 * Immediately apply mPaletteNew to the surface palette
 */
void cSurface::surfaceSetToPaletteNew() {

	for(size_t cx = 0; cx < g_MaxColors; ++cx )
		paletteSDLColorSet( cx, &mPaletteNew[cx] );
}

/**
 * Calculate the surface palette color from the provided palette entry
 */
inline void cSurface::paletteSDLColorSet( size_t id, cPalette *pPalette ) {
#ifndef OPENFODDER_RP2350
	// All palette decoders now emit 8-bit channel values directly, so
	// pass them through to SDL without further scaling.
	const SDL_PixelFormatDetails* format = SDL_GetPixelFormatDetails(mSDLSurface->format);
	mPaletteSDL[id] = SDL_MapRGB(format, nullptr, pPalette->mRed, pPalette->mGreen, pPalette->mBlue);
#else
    // what cWindow_Frank::RenderAt() shows
    mPaletteSDL[id] = (uint32)(pPalette->mRed << 16 | pPalette->mGreen << 8 | pPalette->mBlue);
#endif
}

/**
 * Draw the Surface Buffer to SDLSurface, using the surface palette
 */
void cSurface::draw(const int16 pSkipX, const int16 pSkipY) {
#ifdef OPENFODDER_RP2350
    // On RP2350 rendering goes directly via cWindow_Frank::RenderAt()
    // SDL surface/texture pipeline is not used
    (void)pSkipX; (void)pSkipY;
    return;
#else
	if (mIsLoadedImage)
		return;

	const uint8_t* bufferCurrent = mSurfaceBuffer;
	const uint8_t* const bufferEnd = mSurfaceBuffer + mSurfaceBufferSize;
	uint32_t* bufferTarget = reinterpret_cast<uint32_t*>(mSDLSurface->pixels);
	const int width = mSDLSurface->w, height = mSDLSurface->h;

	clearSDLSurface(0);

	// Skip 'skipY' rows of pixels
	bufferCurrent += width * pSkipY;
	bufferTarget += width * pSkipY;

	for (int y = pSkipY; y < height; ++y) {
		// Skip first 'skipX' pixels
		bufferCurrent += pSkipX;
		bufferTarget += pSkipX;

		// Process remaining pixels
		for (int x = pSkipX; x < width; ++x) {
			if (bufferCurrent >= bufferEnd) break;

			uint8_t currentPixel = *bufferCurrent++;
			if (currentPixel) {
				*bufferTarget = (currentPixel < g_MaxColors) ? mPaletteSDL[currentPixel] : 0;
			}

			++bufferTarget;
		}
	}

	if (mTexture) {
		SDL_UpdateTexture(mTexture, NULL, mSDLSurface->pixels, mSDLSurface->pitch);
	}
#endif /* OPENFODDER_RP2350 */
}

void cSurface::copyFrom(const cSurface* pFrom) {
	
	memcpy(mSurfaceBuffer, pFrom->mSurfaceBuffer, mSurfaceBufferSize);

	for (size_t cx = 0; cx < g_MaxColors; ++cx) {
		mPalette[cx] = pFrom->mPalette[cx];
		mPaletteNew[cx] = pFrom->mPaletteNew[cx];
		mPaletteSDL[cx] = pFrom->mPaletteSDL[cx];
	}
}

void cSurface::mergeFrom(const cSurface* pFrom) {
	const uint8* source = pFrom->GetSurfaceBuffer();
	const size_t sourceSize = pFrom->GetSurfaceBufferSize();
	const size_t copySize = std::min(mSurfaceBufferSize, sourceSize);

	for (size_t i = 0; i < copySize; ++i) {
		const uint8 value = source[i];
		if (value) {
			mSurfaceBuffer[i] = value;
		}
	}
}


/**
 * Merge another SDLsurface onto our rendered surface
 */
void cSurface::mergeSurfaceBuffer( const cSurface* pFrom ) {
#ifdef OPENFODDER_RP2350
    // On RP2350, merge the raw 8-bit surface buffer (indexed pixels)
    // This preserves the same "overwrite non-zero pixels" semantic
    const uint8* src = pFrom->GetSurfaceBuffer();
    const size_t copySize = std::min(mSurfaceBufferSize, pFrom->GetSurfaceBufferSize());
    for (size_t i = 0; i < copySize; i++) {
        if (src[i]) mSurfaceBuffer[i] = src[i];
    }
#else
    auto SourceSurface = pFrom->GetSurface();

    const uint32 *bufferCurrent = ((uint32*)SourceSurface->pixels);
    const uint32 *bufferCurrentMax = (uint32*)(((uint8*)SourceSurface->pixels) + (SourceSurface->h * SourceSurface->pitch));

    uint32 *bufferTarget = (uint32*)mSDLSurface->pixels;
    uint32 *bufferTargetMax = (uint32*)(((uint8*)mSDLSurface->pixels) + (mSDLSurface->h * mSDLSurface->pitch));

    // Loop until we reach the destination end
    while (bufferTarget < bufferTargetMax) {

        // Break out if we pass the source end
        if (bufferCurrent >= bufferCurrentMax)
            break;

        // Non zero value to draw
        if (*bufferCurrent) {

            // Value in palette range?
            *bufferTarget = *bufferCurrent;
        }

        // Next Source/Destination
        ++bufferCurrent;
        ++bufferTarget;
    }

    if (mTexture)
        SDL_UpdateTexture(mTexture, NULL, mSDLSurface->pixels, mSDLSurface->pitch);
#endif /* OPENFODDER_RP2350 */
}

void HOT_FUNC cSurface::clearBuffer(size_t pColor) {

	memset(mSurfaceBuffer, (int) pColor, mSurfaceBufferSize);
#ifndef OPENFODDER_RP2350
	// On the embedded port, the Saved buffer is overwritten by the next
	// Save() anyway. Skipping a 128 KB PSRAM memset saves ~3 ms/frame.
	if (mSurfaceBufferSaved)
		memset(mSurfaceBufferSaved, (int) pColor, mSurfaceBufferSize);
#endif

	clearSDLSurface();
}

bool cSurface::LoadPng(const std::string& pFile) {
    int32 width, height, bytesPerPixel;
    void* data = stbi_load(pFile.c_str(), &width, &height, &bytesPerPixel, 0);

#ifdef OPENFODDER_RP2350
    // On RP2350, store the raw pixel data but don't create SDL surface/texture
    // About screen is skipped on embedded builds
    stbi_image_free(data);
    (void)width; (void)height; (void)bytesPerPixel;
    return false; // not supported on RP2350
#else
    // Calculate pitch
    int pitch;
    pitch = width * bytesPerPixel;
    pitch = (pitch + 3) & ~3;

    // Setup relevance bitmask
    uint32 Rmask, Gmask, Bmask, Amask;
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
    Rmask = 0x000000FF;
    Gmask = 0x0000FF00;
    Bmask = 0x00FF0000;
    Amask = (bytesPerPixel == 4) ? 0xFF000000 : 0;
#else
    int s = (bytesPerPixel == 4) ? 0 : 8;
    Rmask = 0xFF000000 >> s;
    Gmask = 0x00FF0000 >> s;
    Bmask = 0x0000FF00 >> s;
    Amask = 0x000000FF >> s;
#endif
    SDL_PixelFormat format = SDL_GetPixelFormatForMasks(bytesPerPixel * 8, Rmask, Gmask, Bmask, Amask);
    if (format == SDL_PIXELFORMAT_UNKNOWN) {
        return false;
    }
    auto Surface = SDL_CreateSurfaceFrom(width, height, format, data, pitch);
    if (!Surface)
        return false;
    SDL_DestroySurface(mSDLSurface);
    mSDLSurface = Surface;

    mIsLoadedImage = true;
    mWidth = mSDLSurface->w;
    mHeight = mSDLSurface->h;

    if (g_Window->GetRenderer()) {
        SDL_DestroyTexture(mTexture);
        mTexture = SDL_CreateTextureFromSurface((SDL_Renderer*)g_Window->GetRenderer(), mSDLSurface );
        SDL_SetTextureBlendMode(mTexture, SDL_BLENDMODE_ADD);
        SDL_SetTextureAlphaMod(mTexture, 0xa0);
        SDL_SetTextureColorMod(mTexture, 0xFF, 0xFF, 0xFF);
    }

    return mSDLSurface != nullptr;
#endif /* OPENFODDER_RP2350 */
}

void HOT_FUNC cSurface::Save() {

	if (!mSurfaceBufferSaved)
		mSurfaceBufferSaved = new uint8[ mSurfaceBufferSize ];
	memcpy( mSurfaceBufferSaved, mSurfaceBuffer, mSurfaceBufferSize );
}

void HOT_FUNC cSurface::Restore() {

	if (mSurfaceBufferSaved)
		memcpy( mSurfaceBuffer, mSurfaceBufferSaved, mSurfaceBufferSize );
	else
		memset( mSurfaceBuffer, 0, mSurfaceBufferSize );
}
