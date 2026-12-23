/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SPKTUNE_H
#define ZYPEROS_SPKTUNE_H

/* Improved Speaker (MENU > Sound, under Equalizer): the handheld's speaker
 * tuned, a chain of filters, a compressor and a limiter (src/eqtune.h) that
 * someone made by ear and by measure for this speaker and saved as a profile,
 * res/speaker/<handheld id>.tune (src/eqtune_profile.h, docs/speaker-tuning.md).
 *
 * On for a new card, where the handheld has a profile; no profile, no row,
 * and nothing runs. It is the speaker's: headphones on the jack, a USB-C
 * adapter and a Bluetooth headset are never tuned, whatever the row says.
 * The player's own Equalizer runs first and is left as it is.
 *
 * The launcher only says what is wanted. The chain runs in the programs
 * that play - Diatom, MP4, the menu music - which follow one shared file
 * (src/eqtune_follow.h): the profile's settings with `on` as the row is, and
 * a bit a program for whose sound is not on the speaker now. */

#include <stdbool.h>

/* Once, before anything plays: the profile for handheld `id` under `root`
 * (P_ROOT) read, the row's setting read, and the shared file made. */
void spktune_init(const char *root, const char *id);

/* A profile was found and is a good one: the row is shown */
bool spktune_here(void);
/* The profile's name ("TrimUI Smart Pro"), "" with none */
const char *spktune_name(void);

/* The row: on unless the player turned it off */
bool spktune_on(void);
void spktune_set(bool on);

/* Whose sound is on the speaker now: games' (Diatom's), MP4's, and the menu
 * music's. Said every pass by the one that routes the sound (aout_route.c);
 * written only on a change. */
void spktune_route(bool games, bool mp4, bool music);

#endif
