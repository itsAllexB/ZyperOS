/* SPDX-License-Identifier: GPL-3.0-only */
/* A shelf's firmware in Bios/, looked at the way its core will look at it.
 *
 * config/systems.cfg gives a shelf its disc bios names, with commas when the
 * core takes more than one, and the size a good copy of each name is
 * (firmware|name|bytes). The cores look for nothing but the name and take the
 * FIRST name that is there: a 0-byte saturn_bios.bin starts every Saturn game
 * to a black screen with no sound, and is used over a good mpr-17933.bin
 * beside it. So bios_check takes the names in that order and judges the
 * first one there, as the core will: a game is refused, with the file named,
 * when that file is not a size a good copy is.
 *
 * A file is there when it is a file and can be read; a folder of the name is
 * not (the launcher's check before sizes, kept). A name that ends in a slash
 * is a folder, there when it is one. A name with no firmware line
 * is judged by being there alone. A file is judged by its size, never by a
 * checksum: other good dumps of one chip have other sums (systems.cfg says
 * why). A checksum is used for one thing only, to fix a file (bios_fix). */
#ifndef ZYPEROS_BIOSFILE_H
#define ZYPEROS_BIOSFILE_H

#include <stddef.h>

#include "config.h"

typedef enum {
	BIOS_OK,          /* the first name there is a size a good copy is */
	BIOS_MISSING,     /* none of the names is there */
	BIOS_WRONG_SIZE,  /* the first name there is not */
} bios_state;

typedef struct {
	bios_state state;
	/* The name a refusal names, as systems.cfg spells it: the first of
	 * the shelf's when none is there, the file's own when it is the wrong
	 * size. Empty for BIOS_OK. */
	char name[CFG_STR];
	unsigned long long have;  /* BIOS_WRONG_SIZE: the file's bytes */
	unsigned want;            /* BIOS_WRONG_SIZE: a good copy's (the first size given) */
	/* BIOS_WRONG_SIZE: a later name that is there and the right size, which
	 * the core would use once the bad file is gone; empty when none is */
	char good[CFG_STR];
	/* BIOS_WRONG_SIZE: the core starts every game without this file, so
	 * deleting it is the whole fix */
	bool spare;
} bios_result;

/* The shelf's disc bios in `dir` (the card's Bios/), as above. A shelf with
 * no disc bios is BIOS_OK. */
bios_state bios_check(const system_cfg *s, const char *dir, bios_result *r);

/* Whether `file`, a game on shelf `s`, needs firmware: a file of a type a
 * `bios|tag|names|extensions` line names needs that line's (an .fds image
 * on the NES shelf, disksys.rom), and a disc (`disc`, lib_is_disc's
 * answer, which this file does not decide) or any game on a shelf whose
 * whole library needs it (bios_every) the disc bios */
bool bios_needs(const system_cfg *s, const char *file, bool disc);

/* bios_check for the firmware `file` needs, as bios_needs picks it, then
 * for the firmware the shelf's core reads when it is there (a `reads` line of
 * systems.cfg: a DS's dumps). DSperate starts every game without those and
 * refuses every game for a file of the name that is no dump: a 0-byte
 * firmware.bin sent each DS game straight back to the shelf with nothing
 * said (Board #310, 2026-12-22). So one that is there and the wrong size is
 * BIOS_WRONG_SIZE, and one of a pair without the other BIOS_MISSING, the
 * other named. A file that needs none is BIOS_OK. */
bios_state bios_check_file(const system_cfg *s, const char *file, bool disc, const char *dir,
                           bios_result *r);

/* Whether the shelf's core looks for a BIOS set in Bios/ (a `set` line of
 * systems.cfg: Flycast's awbios.zip) and none is there, `r` naming it
 * (BIOS_MISSING). For a game the core has just refused: a game's own zip may
 * have the set in it and start with none in Bios/, so it is not asked for
 * before. */
bool bios_set_missing(const system_cfg *s, const char *dir, bios_result *r);

/* A file's size for a player, in the language that is on: "0 bytes",
 * "10 bytes", "8 KB", "512 KB", "2 MB" (1024s, as firmware sizes are said).
 * KB and MB round down. */
void bios_size_text(unsigned long long bytes, char *out, size_t n);

/* What the shelf says under the game when it is refused: "needs
 * Bios/saturn_bios.bin", "Bios/saturn_bios.bin is 0 bytes; it should be
 * 512 KB", or, when a good later name is there, the one delete that fixes it:
 * "Bios/saturn_bios.bin is 0 bytes; delete it to use mpr-17933.bin", or, for
 * one the core starts without, "Bios/firmware.bin is 0 bytes; delete it, games
 * start without it". A size that would read as a good copy's is said in bytes.
 * Empty for BIOS_OK. */
void bios_message(const bios_result *r, char *out, size_t n);

/* Fixing an overdumped file by itself.
 *
 * A common bad dump is a good one with a 512-byte copier header, with bytes
 * after it, or both (a System Card 3.0 with a header and 128 KB of overdump).
 * When the file the core would take (the first name there, as bios_check)
 * is not a declared size, bios_fix tries those three cuts, to each declared
 * size, and writes the file only if one cut is a dump the shelf's
 * `firmware-md5` line for that name lists. A size that fits is never proof.
 *
 * It then keeps the original as NAME.orig (never over one already there; a
 * file with an .orig is left as it is), writes the fixed file to a new file,
 * syncs it and renames it into place, and logs it. A card that cannot be
 * written gives BIOS_FIX_FAILED with the card as it was. Nothing is touched
 * when no cut proves out: BIOS_FIX_NO, and bios_check says what it said. */
typedef enum {
	BIOS_FIX_NO,      /* nothing to fix, or no cut proved out: nothing was written */
	BIOS_FIX_DONE,    /* fixed, the original kept */
	BIOS_FIX_FAILED,  /* a cut proved out but the card could not be written */
} bios_fix_state;

typedef struct {
	char name[CFG_STR];  /* BIOS_FIX_DONE: the file fixed, as systems.cfg spells it */
} bios_fixed;

/* The shelf's disc bios in `dir`, as bios_check looks at it */
bios_fix_state bios_fix(const system_cfg *s, const char *dir, bios_fixed *fx);

/* The firmware `file` needs, as bios_check_file looks at it: for the moment
 * a game needs it */
bios_fix_state bios_fix_file(const system_cfg *s, const char *file, bool disc, const char *dir,
                             bios_fixed *fx);

/* "Bios/syscard3.pce fixed, the original is kept", in the language that is on */
void bios_fixed_message(const bios_fixed *fx, char *out, size_t n);

/* Every shelf's firmware in `dir`, for when the library is read: how many
 * files were fixed, and in `said` (when not NULL) the one notice for the
 * player, empty when none was */
int bios_fix_all(const systems_cfg *c, const char *dir, char *said, size_t n);

#endif
