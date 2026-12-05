/*
 * fonts.h -- the fonts on the card (u-avoidant-0017), with feckless-libs'
 * CONFIG_FECKLESS_GFX_FONT_FILES. Defeatist's (its 8149).
 *
 * The firmware draws Latin from a small table built in, and the screen's
 * own words -- Avoidant's and its apps' -- from another (uifont); every
 * other character of Cyrillic, Greek, kana, CJK, Hangul or Arabic is in
 * PSF2 files in FONTS_SUBDIR on the SD card (feckless's gfx_fontfiles.h
 * lists them). This loads them when the card is there, and when a
 * character outside the built-in table is drawn while one is missing,
 * with the internet up, asks whether to fetch them from the feckless
 * release this build was made against.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Shared by any feckless app, so one download serves them all. */
#define FONTS_SUBDIR "/.feckless/fonts"

/*
 * Call from the menu's wait every pass; it does its work once a second. On
 * the card going in it checks the files there against this build's
 * sizes and sha256s, removes stale ones, and loads the rest; on it
 * coming out it forgets them. True, with a heading and a body (English
 * keys, for _()), when a download has ended and the reader should be
 * told how it went.
 */
bool fonts_poll(const char **head, const char **body);

/* Should the prompt be up: a character was drawn that no loaded file
 * has, some file is missing, the internet is up, the card is in, no
 * download is running and the reader has not said "Not now" this
 * boot. */
bool fonts_should_ask(void);

/* The prompt's answers. Download fetches every file that is missing or
 * stale, one at a time, then loads them; "Not now" stops asking until
 * the next boot. */
void fonts_download(void);
void fonts_not_now(void);

/* What the files not loaded weigh, in KB rounded up, for the prompt. */
unsigned fonts_missing_kb(void);

/* A download of the fonts is running. */
bool fonts_busy(void);
