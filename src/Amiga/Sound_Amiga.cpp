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
#include "RP2350/audio_bridge.hpp"
#include "audio.h"
#endif

const sSoundData Tracks1[] = {
	{ "JON.SNG", "JON.INS" },
	{ "WARX4.SNG", "WARX1.INS" },
	{ "JUNBASE.SNG", "JUNBASE.INS" },
	{ "DESBASE.SNG", "DESBASE.INS" },
	{ "ICEBASE.SNG", "ICEBASE.INS" },
	{ "MORBASE.SNG", "MORBASE.INS" },
	{ "INTBASE.SNG", "INTBASE.INS" },
	{ "", "" },
	{ "AFXBASE.SNG", "AFXBASE.INS" }
};

const sSoundData Tracks2[] = {
    { "JON.SNG", "JON.INS" },
    { "KILLER.SNG", "KILLER.INS" },
    { "JUNBASE.SNG", "JUNBASE.INS" },
    { "DESBASE.SNG", "DESBASE.INS" },
    { "ICEBASE.SNG", "ICEBASE.INS" },
    { "MORBASE.SNG", "MORBASE.INS" },
    { "INTBASE.SNG", "INTBASE.INS" },
    { "", "" },
    { "AFXBASE.SNG", "AFXBASE.INS" }
};

// Call back from Audio Stream to fill audio output buffer
#ifndef OPENFODDER_RP2350
void SDLCALL cSound_AudioCallback(void *userdata, SDL_AudioStream *stream, int additional_amount, int total_amount) {
	cSound_Amiga  *sound = (cSound_Amiga*) userdata;
    if (additional_amount <= 0) {
        return;
    }

    std::vector<Uint8> buffer((size_t) additional_amount);
    try {
        sound->audioBufferFill((short*)buffer.data(), (int) buffer.size());
    } catch (...) {
    }

    SDL_PutAudioStreamData(stream, buffer.data(), (int) buffer.size());
}
#endif /* OPENFODDER_RP2350 */

cSound_Amiga::cSound_Amiga() {
#ifdef OPENFODDER_RP2350
	critical_section_init(&mLock);
#else
	mAudioStream = nullptr;
	mLock = SDL_CreateMutex();
#endif

	mPlayingTrack = -1;
	mPlayingSong = -1;

	mCurrentMusic = 0;
	mCurrentSfx.resize(5);
	devicePrepare();
}

cSound_Amiga::~cSound_Amiga() {

	Stop();

#ifdef OPENFODDER_RP2350
	// No dynamic resources to free on RP2350
	(void)0;
#else
	SDL_Delay(100);
    if (mAudioStream) {
        SDL_DestroyAudioStream(mAudioStream);
        mAudioStream = nullptr;
    }
	SDL_DestroyMutex(mLock);
	SDL_Delay(100);
#endif
}

void cSound_Amiga::audioBufferFill( short *pBuffer, int pBufferSize ) {
	memset(pBuffer, 0, pBufferSize);

#ifdef OPENFODDER_RP2350
	// Snapshot pointers under the critical section and process them
	// outside it. readBuffer() does mixing work that takes longer than
	// is safe to hold a critical_section (which disables interrupts on
	// this core), and the IRQ runs from this same core so we cannot use
	// a blocking mutex either.
	Audio::Rjp1* music = nullptr;
	Audio::AudioStream* sfx[8] = {0};
	size_t sfxCount = 0;
	critical_section_enter_blocking(&mLock);
	music = mCurrentMusic;
	sfxCount = mCurrentSfx.size();
	if (sfxCount > 8) sfxCount = 8;
	for (size_t i = 0; i < sfxCount; i++)
		sfx[i] = mCurrentSfx[i];
	critical_section_exit(&mLock);

	if (music && !music->endOfData())
		music->readBuffer(pBuffer, pBufferSize / 2);

	for (size_t i = 0; i < sfxCount; i++) {
		if (sfx[i] && !sfx[i]->endOfStream())
			sfx[i]->readBuffer(pBuffer, pBufferSize / 2);
	}

	// Note: finished SFX slots are reaped lazily by Sound_Play when it
	// replaces a slot. We don't delete from the IRQ path because free()
	// on dlmalloc can take long enough to cause audio glitches.
#else
	if (mLock) {
		SDL_LockMutex(mLock);

		if (mCurrentMusic && !mCurrentMusic->endOfData())
			mCurrentMusic->readBuffer( pBuffer, pBufferSize / 2 );

		if (mCurrentSfx.size()) {
			for ( auto SfxIT : mCurrentSfx) {
				if (!SfxIT)
					continue;

				if (!SfxIT->endOfStream())
					SfxIT->readBuffer( pBuffer, pBufferSize / 2 );
			}

			for ( auto SfxIT = mCurrentSfx.begin(); SfxIT != mCurrentSfx.end();) {

				if ((*SfxIT) && (*SfxIT)->endOfStream()) {
					delete (*SfxIT);

					*SfxIT = 0;
				}

				++SfxIT;
			}
		}
		SDL_UnlockMutex(mLock);
	}
#endif /* OPENFODDER_RP2350 */
}

// Prepare the local audio device
bool cSound_Amiga::devicePrepare() {
#ifdef OPENFODDER_RP2350
	// I2S hardware already initialized in rp2350_audio_init() (fodder_rp2350.cpp).
	// Register this cSound_Amiga instance with the audio bridge so that
	// the DMA fill callback forwards to audioBufferFill().
	// Wrap audioBufferFill as a C-compatible function pointer via lambda trampoline.
	audio_bridge_set(
		this,
		[](void* self, short* buf, int size) {
			((cSound_Amiga*)self)->audioBufferFill(buf, size);
		}
	);
	// Start I2S streaming
	i2s_start();
	return true;
#else
	SDL_AudioSpec desired;
	desired.freq = 44100;
	desired.format = SDL_AUDIO_S16LE;
	desired.channels = 2;

    mAudioSpec = desired;
    mAudioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired, cSound_AudioCallback, this);

	if (!mAudioStream) {
		std::cout << "Audio Device Initialization failed: " << SDL_GetError();
		std::cout << std::endl;
		return false;
	}

	return true;
#endif /* OPENFODDER_RP2350 */
}

int16 cSound_Amiga::Track_Load( sSound* pSound, int16 pTrack, int16 pSong = -1) {
	int16 Number = 0;
    const sSoundData *Tracks = CANNON_BASED(Tracks1, Tracks2);
    const sSoundData *Track = 0;

	// Intro
	if (pTrack >= 16 && pTrack <= 20) {
		Track = &Tracks[1];
		Number = (pTrack - 16);

        if (!Number)
            Number = 1;
	}

	// Mission
	if (pTrack >= 0x32) {
		Track = &Tracks[2 + (pTrack - 0x32)];
		Number = 2;
	}

	// Jon
	if (pTrack < 16) {
		Track = &Tracks[0];
		Number = pTrack;
	}

	if (pSound->mTrack != Track) {
		if (Track) {
			pSound->mCurrentMusicSongData = g_Resource->fileGet(Track->mSongData);
			pSound->mCurrentMusicInstrumentData = g_Resource->fileGet(Track->mInstrumentData);
		}
		pSound->mTrack = Track;
	}

	if (pSong >= 0)
		Number = pSong;

	return Number;
}

void cSound_Amiga::Sound_Play( int16 pTileset, int16 pSoundEffect, int16 pVolume, int16 pIndex) {

	Track_Load( &mSound_Sfx, pTileset + 0x32 );

#ifdef OPENFODDER_RP2350
	if (!mSound_Sfx.mCurrentMusicSongData || !mSound_Sfx.mCurrentMusicInstrumentData)
		return;

	// Build the new stream OUTSIDE the critical section (allocations and
	// memcpy of ~50KB are too slow to hold IRQs off for).
	// Sample rate must match the I2S DMA rate (22050 Hz on RP2350) or
	// audio plays back at the wrong tempo.
	Audio::AudioStream* Sfx = Audio::makeRjp1Stream(
		mSound_Sfx.mCurrentMusicSongData,
		mSound_Sfx.mCurrentMusicInstrumentData,
		-pSoundEffect, 22050, true);
	if (!Sfx)
		return;
	Sfx->mVolume = pVolume;

	// Swap into the slot under the critical section, take ownership of
	// the previous slot's stream (if any), then delete it after release.
	Audio::AudioStream* old = nullptr;
	critical_section_enter_blocking(&mLock);
	old = mCurrentSfx[pIndex];
	mCurrentSfx[pIndex] = Sfx;
	critical_section_exit(&mLock);

	delete old;
#else
	if (mLock) SDL_LockMutex(mLock);
	if (mSound_Sfx.mCurrentMusicSongData && mSound_Sfx.mCurrentMusicInstrumentData) {
		Audio::AudioStream* Sfx = Audio::makeRjp1Stream( mSound_Sfx.mCurrentMusicSongData, mSound_Sfx.mCurrentMusicInstrumentData, -pSoundEffect );
		if (Sfx) {
			Sfx->mVolume = pVolume;
			if (mCurrentSfx[pIndex]) {
				delete mCurrentSfx[pIndex];
				mCurrentSfx[pIndex] = 0;
			}
			mCurrentSfx[pIndex] = Sfx;
		}
	}
	if (mLock) SDL_UnlockMutex(mLock);
	if (mAudioStream) SDL_ResumeAudioStreamDevice(mAudioStream);
#endif
}

void cSound_Amiga::Music_Play( int16 pTrack, int16 pSong) {

#ifdef OPENFODDER_RP2350
	printf("[music] req track=%d song=%d (current track=%d song=%d)\n",
		(int)pTrack, (int)pSong, (int)mPlayingTrack, (int)mPlayingSong);
#endif

	if (mPlayingTrack == pTrack && mPlayingSong == pSong)
		return;

	int16 Number = Track_Load( &mSound_Music, pTrack, pSong);

#ifdef OPENFODDER_RP2350
	printf("[music] resolved Number=%d sng=%p (size=%d) ins=%p (size=%d)\n",
		(int)Number,
		(void*)mSound_Music.mCurrentMusicSongData.get(),
		(int)(mSound_Music.mCurrentMusicSongData ? mSound_Music.mCurrentMusicSongData->size() : 0),
		(void*)mSound_Music.mCurrentMusicInstrumentData.get(),
		(int)(mSound_Music.mCurrentMusicInstrumentData ? mSound_Music.mCurrentMusicInstrumentData->size() : 0));
#endif

#ifdef OPENFODDER_RP2350
	// Build the new stream first (allocations outside the critical
	// section), then atomically swap it in and delete the old one.
	// Sample rate must match the I2S DMA rate (22050 Hz on RP2350) or
	// the music plays back at the wrong tempo.
	Audio::Rjp1* fresh = nullptr;
	if (mSound_Music.mCurrentMusicSongData && mSound_Music.mCurrentMusicInstrumentData
	    && mSound_Music.mCurrentMusicSongData->size()
	    && mSound_Music.mCurrentMusicInstrumentData->size()) {
		fresh = Audio::makeRjp1Stream(
			mSound_Music.mCurrentMusicSongData,
			mSound_Music.mCurrentMusicInstrumentData,
			Number, 22050, true);
	}

	Audio::Rjp1* old = nullptr;
	critical_section_enter_blocking(&mLock);
	old = mCurrentMusic;
	mCurrentMusic = fresh;
	critical_section_exit(&mLock);

	delete old;

	mPlayingTrack = pTrack;
	mPlayingSong = pSong;
#else
	Music_Stop();
	mPlayingTrack = pTrack;
	mPlayingSong = pSong;

    if (mSound_Music.mCurrentMusicSongData && mSound_Music.mCurrentMusicInstrumentData) {
        if (mSound_Music.mCurrentMusicSongData->size() && mSound_Music.mCurrentMusicInstrumentData->size())
            mCurrentMusic = Audio::makeRjp1Stream(mSound_Music.mCurrentMusicSongData, mSound_Music.mCurrentMusicInstrumentData, Number);
    }

	if (mAudioStream) SDL_ResumeAudioStreamDevice(mAudioStream);
#endif
}

void cSound_Amiga::Music_Stop() {
	mPlayingTrack = -1;
	mPlayingSong = -1;

#ifdef OPENFODDER_RP2350
	// Detach pointer under critical section, then delete outside.
	Audio::Rjp1* old = nullptr;
	critical_section_enter_blocking(&mLock);
	old = mCurrentMusic;
	mCurrentMusic = 0;
	critical_section_exit(&mLock);

	delete old;
#else
	if (mLock) {
		SDL_LockMutex(mLock);
		delete mCurrentMusic;
		mCurrentMusic = 0;
		SDL_UnlockMutex(mLock);
	}
#endif
}

void cSound_Amiga::Music_SetVolume(int16 pChannel, int16 pVolume) {
	if (!mCurrentMusic)
		return;

	if (pChannel == -1) {
		for (int Ch = 0; Ch < mCurrentMusic->NUM_VOICES; ++Ch) {
			mCurrentMusic->volumeMax[Ch] = pVolume;
		}
		return;
	}

	mCurrentMusic->volumeMax[pChannel] = pVolume;
}

int16 cSound_Amiga::Music_GetVolume(int16 pChannel) {
	if (!mCurrentMusic)
		return 0;

	if (pChannel == -1) {
		pChannel = 0;
	}

	return mCurrentMusic->volumeMax[pChannel];
}

void cSound_Amiga::Sound_Stop() {
#ifdef OPENFODDER_RP2350
	// Detach pointers under critical section, delete outside.
	Audio::AudioStream* old[8] = {0};
	size_t n = mCurrentSfx.size();
	if (n > 8) n = 8;

	critical_section_enter_blocking(&mLock);
	for (size_t i = 0; i < n; i++) {
		old[i] = mCurrentSfx[i];
		mCurrentSfx[i] = 0;
	}
	critical_section_exit(&mLock);

	for (size_t i = 0; i < n; i++)
		delete old[i];
#else
	if (mLock) {
		SDL_LockMutex(mLock);

		for (auto& SfxIT : mCurrentSfx) {

			delete SfxIT;
			SfxIT = 0;
		}

		//mCurrentSfx.clear();

		SDL_UnlockMutex(mLock);
	}
#endif /* OPENFODDER_RP2350 */
}
