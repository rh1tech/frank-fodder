/*
 * frank-fodder — the start: the settings, the picture, the card, the menus,
 * then OpenFodder.
 *
 * The clocks at power-on, the flash's Quad Enable, the PSRAM and the heap are
 * frank-sdk's (its constructor, before main).
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "stdafx.hpp"

#include <unistd.h>

#include "ff.h"
#include "fw/fo_cfg.h"
#include "fw/fo_input.h"
#include "fw/fo_sound.h"
#include "fw/fo_ui.h"
#include "fw/fo_video.h"
#include "fw/fo_window.hpp"

extern "C" {
#include "diskio.h"
#include "frank/platform.h"
#include "frank/storage.h"
#include "frank/video.h"
}

extern uint32_t fo_draw_us, fo_draws;

/* ---- over a restart ---- */

static struct {
	uint32_t mark;
	char text[120];
} note __attribute__((section(".uninitialized_data.fodder_note")));
#define NOTE_ERROR 0x46455252u

extern "C" void fo_quit(const char *error) {
	if (error) {
		printf("FATAL: %s\n", error);
		snprintf(note.text, sizeof note.text, "%s", error);
		note.mark = NOTE_ERROR;
	}
	stdio_flush();
	frank_reboot_clean(false);
	for (;;) tight_loop_contents();
}

/* the engine's exit() */
extern "C" void _exit(int code) {
	static char text[48];
	snprintf(text, sizeof text, "The game stopped (exit code %d).", code);
	fo_quit(code ? text : nullptr);
}

/* new, saying what it could not have */
void* operator new(std::size_t size) {
	if (void* p = malloc(size ? size : 1)) return p;
	printf("new: no %lu bytes, for %p\n", (unsigned long)size, __builtin_return_address(0));
	throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return operator new(size); }
void operator delete(void* p) noexcept { free(p); }
void operator delete[](void* p) noexcept { free(p); }
void operator delete(void* p, std::size_t) noexcept { free(p); }
void operator delete[](void* p, std::size_t) noexcept { free(p); }

static bool card_in() { return !(disk_initialize(0) & STA_NOINIT); }

[[noreturn]] void fo_no_data() {
	fo_ui_error("No game data", "Copy the OpenFodder data pack, with your Cannon Fodder's files in it,",
		"into /fodder on the card: /fodder/Data, /fodder/Campaigns.", "Any key tries again", nullptr);
}

/* ---- for the bench: "~C perf~", "~C mission M [P]~" ---- */

/* how much of core 0's stack has never been written: painted at the start */
extern "C" uint32_t __StackLimit[], __StackTop[];
static void __attribute__((noinline)) paint_stack() {
	for (volatile uint32_t* p = __StackLimit; p < (uint32_t*)__builtin_frame_address(0) - 64; ++p) *p = 0x5AFE5AFE;
}
static uint32_t stack_free() {
	const uint32_t* p = __StackLimit;
	while (p < __StackTop && *p == 0x5AFE5AFE) ++p;
	return (uint32_t)((uintptr_t)p - (uintptr_t)__StackLimit);
}

static void cmd_perf(const char*) {
	static uint32_t t0;
	const uint32_t now = time_us_32(), ms = (now - t0) / 1000;
	t0 = now;
	printf("%lu fps, a level's picture %lu us (%lu of them in %lu ms), sound %lu us of a second, %lu bytes of stack never used\n",
		(unsigned long)fo_video_fps(), (unsigned long)(fo_draws ? fo_draw_us / fo_draws : 0), (unsigned long)fo_draws,
		(unsigned long)ms, (unsigned long)(ms ? (uint64_t)fo_sound_us * 1000 / ms : 0), (unsigned long)stack_free());
	fo_draw_us = fo_draws = fo_sound_us = fo_sound_passes = 0;
}

static struct { uint32_t mark; int mission, phase, hill; } go __attribute__((section(".uninitialized_data.fodder_go")));
#define GO_MARK 0x474f474fu
static void cmd_mission(const char* a) {
	go.phase = 1, go.hill = 0;
	if (sscanf(a, "%d %d %d", &go.mission, &go.phase, &go.hill) < 1) return;
	go.mark = GO_MARK;
	fo_quit(nullptr);
}

/* the bench: a folder's files, and a file of its own removed again */
static void cmd_ls(const char* path) {
	FFDIR dir;
	static FILINFO info;
	if (f_opendir(&dir, path && *path ? path : "/") != FR_OK) {
		printf("no such folder\n");
		return;
	}
	while (f_readdir(&dir, &info) == FR_OK && info.fname[0])
		printf("%10lu %s%s\n", (unsigned long)info.fsize, info.fname, info.fattrib & AM_DIR ? "/" : "");
	f_closedir(&dir);
}
static void cmd_rm(const char* path) { printf("rm %s: %d\n", path, (int)f_unlink(path)); }

int main() {
	paint_stack();
	frank_init("FRANK Fodder", FRANK_VERSION);
	const uint32_t mark = note.mark;
	note.mark = 0;
	note.text[sizeof note.text - 1] = 0;
	const bool straight = go.mark == GO_MARK;
	go.mark = 0;

	/* the card first: the settings may change the clocks, which has to
	 * happen before the picture and the sound start */
	FRESULT fr = card_in() ? frank_sd_mount() : FR_NOT_READY;
	if (fr == FR_OK && fo_cfg_boot()) {
		f_unmount("");
		fr = frank_sd_mount();
	}
	if (!frank_psram_size()) {
		printf("no PSRAM answered: the game needs it\n");
		for (;;) {
			frank_watchdog_feed();
			frank_console_poll(nullptr, nullptr);
			sleep_ms(10);
		}
	}
	fo_video_init();
	/* HDMI only when the sound goes to it: the menus are plain DVI too, or a
	 * DVI monitor that refuses the data islands shows nothing before the game */
	frank_video_set_dvi(fo_cfg.audio != FO_AUDIO_HDMI);
	fo_ui_init();
	fo_input_init();
	frank_console_add("perf", cmd_perf, "the picture's and the sound's time since the last one");
	frank_console_add("mission", cmd_mission, "M [P [1]]: restart into this mission and phase (1: from the recruits' hill)");
	frank_console_add("ls", cmd_ls, "PATH: a folder's files");
	frank_console_add("rm", cmd_rm, "PATH: remove a file");
	if (fr != FR_OK)
		fo_ui_error("No SD card", "The SD card did not mount.", "Put in a FAT32 or exFAT card with the game's data in /fodder.",
			"Goes on by itself once the card is in", card_in);
	if (mark == NOTE_ERROR) fo_ui_error("The game stopped", note.text, nullptr, "Any key restarts the board", nullptr);
	fo_cfg_apply();
	fo_sound_open();
	fo_ui_start(fo_clocks_reverted ? "Clocks reset: the last start failed" : nullptr, !straight);

	if (chdir("/fodder")) fo_no_data();
	try {
		g_Debugger = std::make_shared<cDebugger>();
		g_Window = std::make_shared<cWindow_Frank>();
		g_ResourceMan = std::make_shared<cResourceMan>();
		g_Fodder = std::make_shared<cFodder>(g_Window);

		auto params = std::make_shared<sFodderParameters>();
		params->mSkipIntro = !fo_cfg.intro || straight;
		params->mSkipBriefing = !fo_cfg.briefing || straight;
		params->mSkipRecruit = straight && !go.hill;
		params->mSkipService = straight;
		params->mCheatsEnabled = fo_cfg.cheats;
		params->mMouseLocked = true;
		params->mMouseSpeed = 1.0f;
		params->mDefaultPlatform = fo_cfg.platform ? ePlatform::PC : ePlatform::Amiga;
		params->mDefaultGame = eGame::CF1;
		params->mDisableIntroVideo = true;
		if (straight) {
			params->mCampaignName = "Cannon Fodder";
			params->mMissionNumber = go.mission;
			params->mPhaseNumber = go.phase;
		}
		g_Fodder->Prepare(params);
		g_Fodder->Start();
	} catch (const std::exception& e) {
		fo_quit(e.what());
	}
	fo_quit(nullptr);
}
