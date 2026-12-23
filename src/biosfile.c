/* SPDX-License-Identifier: GPL-3.0-only */
#include "biosfile.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "atomic.h"
#include "i18n.h"
#include "md5.h"

/* A name is there when it is a file that can be read: what the launcher
 * asked before it knew sizes (access R_OK), less a folder of the name. One
 * that ends in a slash is a folder (blueMSX's Machines/), and a file of that
 * name is not it */
static bool bios_there(const char *path, struct stat *st)
{
	size_t n = strlen(path);
	const bool folder = n && path[n - 1] == '/';

	return stat(path, st) == 0 && (folder ? S_ISDIR(st->st_mode) : S_ISREG(st->st_mode)) &&
	       access(path, R_OK) == 0;
}

static bool size_good(const unsigned *want, off_t bytes)
{
	int i;

	for (i = 0; i < CFG_BIOS_SIZES && want[i]; i++)
		if ((unsigned long long)bytes == want[i]) return true;
	return false;
}

static bios_state check_names(const char *names, const unsigned (*bytes)[CFG_BIOS_SIZES],
                              const char *dir, bios_result *r)
{
	const char *p = names;
	int k;

	memset(r, 0, sizeof *r);
	if (!*p) return r->state = BIOS_OK;
	for (k = 0; *p; k++) {
		size_t n = strcspn(p, ",");
		char path[CFG_STR * 3];
		struct stat st;

		snprintf(path, sizeof path, "%s/%.*s", dir, (int)n, p);
		if (n && bios_there(path, &st)) {
			const unsigned *want = bytes && k < CFG_BIOS_NAMES ? bytes[k] : NULL;

			if (r->state == BIOS_WRONG_SIZE) {
				/* After the bad file: the first name past it that is
				 * there, which the core takes once it is deleted */
				if (want && want[0] && size_good(want, st.st_size))
					snprintf(r->good, sizeof r->good, "%.*s", (int)n, p);
				return r->state;
			}
			if (!want || !want[0] || size_good(want, st.st_size)) return r->state = BIOS_OK;
			snprintf(r->name, sizeof r->name, "%.*s", (int)n, p);
			r->have = (unsigned long long)st.st_size;
			r->want = want[0];
			r->state = BIOS_WRONG_SIZE;
		}
		p += n;
		if (*p) p++;
	}
	if (r->state == BIOS_WRONG_SIZE) return r->state;
	snprintf(r->name, sizeof r->name, "%.*s", (int)strcspn(names, ","), names);
	return r->state = BIOS_MISSING;
}

bios_state bios_check(const system_cfg *s, const char *dir, bios_result *r)
{
	return check_names(s->disc_bios, (const unsigned (*)[CFG_BIOS_SIZES])s->bios_bytes, dir, r);
}

/* `file`'s extension is one of `exts` (commas), in any case */
static bool type_of(const char *file, const char *exts)
{
	const char *dot = file ? strrchr(file, '.') : NULL, *p = exts;

	if (!dot || !dot[1] || strchr(dot, '/')) return false;
	dot++;
	while (*p) {
		size_t n = strcspn(p, ",");

		if (n == strlen(dot) && !strncasecmp(p, dot, n)) return true;
		p += n;
		if (*p) p++;
	}
	return false;
}

/* The names `file` needs, and their sizes: see bios_needs */
typedef const char (*bios_md5s)[CFG_BIOS_MD5][CFG_MD5_HEX];

static const char *names_for(const system_cfg *s, const char *file, bool disc,
                             const unsigned (**bytes)[CFG_BIOS_SIZES], bios_md5s *md5)
{
	if (s->type_bios[0] && type_of(file, s->type_exts)) {
		*bytes = (const unsigned (*)[CFG_BIOS_SIZES])s->type_bios_bytes;
		if (md5) *md5 = (bios_md5s)s->type_bios_md5;
		return s->type_bios;
	}
	if (s->disc_bios[0] && (s->bios_every || disc)) {
		*bytes = (const unsigned (*)[CFG_BIOS_SIZES])s->bios_bytes;
		if (md5) *md5 = (bios_md5s)s->bios_md5;
		return s->disc_bios;
	}
	return NULL;
}

bool bios_needs(const system_cfg *s, const char *file, bool disc)
{
	const unsigned (*bytes)[CFG_BIOS_SIZES];

	return names_for(s, file, disc, &bytes, NULL) != NULL;
}

/* The files the shelf's core reads when they are there: names in groups, a
 * comma between groups and a plus inside one. In a group of one, a file of the
 * wrong size is one to delete. In a bigger one each needs the others, so a
 * wrong size is said as any is, and a file without its other as missing. */
static bios_state check_reads(const system_cfg *s, const char *dir, bios_result *r)
{
	const char *p = s->reads;
	int k = 0;

	memset(r, 0, sizeof *r);
	if (!*p || strcmp(s->core, s->reads_core)) return r->state = BIOS_OK;
	while (*p) {
		const char *end = p + strcspn(p, ",");
		const bool alone = !memchr(p, '+', (size_t)(end - p));
		char lacks[CFG_STR] = "";
		int have = 0;

		while (p < end) {
			size_t n = strcspn(p, ",+");
			char path[CFG_STR * 3];
			struct stat st;

			snprintf(path, sizeof path, "%s/%.*s", dir, (int)n, p);
			if (n && !bios_there(path, &st)) {
				if (!lacks[0]) snprintf(lacks, sizeof lacks, "%.*s", (int)n, p);
			} else if (n) {
				const unsigned *want = k < CFG_BIOS_NAMES ? s->reads_bytes[k] : NULL;

				have++;
				if (want && want[0] && !size_good(want, st.st_size)) {
					snprintf(r->name, sizeof r->name, "%.*s", (int)n, p);
					r->have = (unsigned long long)st.st_size;
					r->want = want[0];
					r->spare = alone;
					return r->state = BIOS_WRONG_SIZE;
				}
			}
			k++;
			p += n;
			if (*p == '+') p++;
		}
		if (have && lacks[0]) {
			snprintf(r->name, sizeof r->name, "%s", lacks);
			return r->state = BIOS_MISSING;
		}
		if (*p) p++;
	}
	return r->state = BIOS_OK;
}

bool bios_set_missing(const system_cfg *s, const char *dir, bios_result *r)
{
	if (!s->set_bios[0] || strcmp(s->core, s->set_core)) {
		memset(r, 0, sizeof *r);
		return false;
	}
	return check_names(s->set_bios, NULL, dir, r) == BIOS_MISSING;
}

bios_state bios_check_file(const system_cfg *s, const char *file, bool disc, const char *dir,
                           bios_result *r)
{
	const unsigned (*bytes)[CFG_BIOS_SIZES] = NULL;
	const char *names = names_for(s, file, disc, &bytes, NULL);

	if (names && check_names(names, bytes, dir, r) != BIOS_OK) return r->state;
	return check_reads(s, dir, r);
}

static void size_bytes(unsigned long long bytes, char *out, size_t n)
{
	snprintf(out, n, TN(S_LAUNCH_BIOS_BYTES, (long)bytes), bytes);
}

void bios_size_text(unsigned long long bytes, char *out, size_t n)
{
	if (bytes < 1024)
		size_bytes(bytes, out, n);
	else if (bytes % (1024ull * 1024) == 0)
		snprintf(out, n, T(S_SYSMENU_SIZE_MB), bytes / (1024ull * 1024));
	else
		snprintf(out, n, T(S_SYSMENU_SIZE_KB), bytes / 1024);
}

void bios_message(const bios_result *r, char *out, size_t n)
{
	char have[48], want[48];

	out[0] = '\0';
	if (r->state == BIOS_MISSING) {
		snprintf(out, n, T(S_LAUNCH_NEEDS_BIOS), (int)strlen(r->name), r->name);
		return;
	}
	if (r->state != BIOS_WRONG_SIZE) return;
	bios_size_text(r->have, have, sizeof have);
	bios_size_text(r->want, want, sizeof want);
	/* 524289 bytes is "512 KB" too: then both in bytes, which differ */
	if (!strcmp(have, want)) {
		size_bytes(r->have, have, sizeof have);
		size_bytes(r->want, want, sizeof want);
	}
	if (r->good[0])
		snprintf(out, n, T(S_LAUNCH_BIOS_HIDES), r->name, have, r->good);
	else if (r->spare)
		snprintf(out, n, T(S_LAUNCH_BIOS_SPARE), r->name, have);
	else
		snprintf(out, n, T(S_LAUNCH_BIOS_SIZE), r->name, have, want);
}

/* ---- fixing an overdumped file by itself ---------------------------------- */

/* No firmware is bigger than a Dreamcast's 2 MB; a file far past that is not
 * a dump with a tail, and is not read whole */
#define FIX_MAX (16u * 1024 * 1024)
#define COPIER_HEADER 512u

static bool md5_known(const char (*known)[CFG_MD5_HEX], const char *hex)
{
	int i;

	for (i = 0; i < CFG_BIOS_MD5 && known[i][0]; i++)
		if (!strcmp(known[i], hex)) return true;
	return false;
}

static bool write_all(FILE *f, const unsigned char *p, size_t n)
{
	return fwrite(p, 1, n, f) == n;
}

/* `path`'s bytes put in place of it by an atomic rename, or nothing changed */
static bool put_file(const char *path, const unsigned char *p, size_t n)
{
	FILE *f = atomic_open(path, 0644);

	if (!f) return false;
	if (!write_all(f, p, n)) {
		atomic_abort(f, path);
		return false;
	}
	return atomic_commit(f, path);
}

/* The file at `path` (`size` bytes, not a size it is declared to be) when one
 * cut of it, a copier's header dropped, an overdump's tail dropped to a
 * declared size, or both, is a dump `known` names by MD5; nothing else is ever
 * written. The original goes to path.orig first, never over one already
 * there; the fixed file replaces the name by an atomic rename. Either step
 * failing leaves the card as it was found. */
static bios_fix_state fix_one(const char *path, off_t size, const unsigned *want,
                              const char (*known)[CFG_MD5_HEX])
{
	static const unsigned heads[] = { 0, COPIER_HEADER };
	char orig[CFG_STR * 3 + 8], hex[CFG_MD5_HEX];
	unsigned char *buf;
	struct stat st;
	size_t cut_at = 0, cut_len = 0;
	bool found = false;
	FILE *f;
	size_t i, w;

	if (!known[0][0] || size <= 0 || (unsigned long long)size > FIX_MAX) return BIOS_FIX_NO;
	snprintf(orig, sizeof orig, "%s.orig", path);
	if (lstat(orig, &st) == 0) {
		fprintf(stderr, "bios: %s not fixed, %s is already there\n", path, orig);
		return BIOS_FIX_NO;
	}
	if (!(buf = malloc((size_t)size))) return BIOS_FIX_NO;
	f = fopen(path, "rb");
	if (!f || fread(buf, 1, (size_t)size, f) != (size_t)size) {
		if (f) fclose(f);
		free(buf);
		return BIOS_FIX_NO;
	}
	fclose(f);

	for (i = 0; i < sizeof heads / sizeof heads[0] && !found; i++) {
		for (w = 0; w < CFG_BIOS_SIZES && want[w] && !found; w++) {
			unsigned long long end = (unsigned long long)heads[i] + want[w];

			/* A cut that is the whole file is no cut (the file is not a
			 * declared size, so it cannot be one) */
			if (end > (unsigned long long)size || (!heads[i] && want[w] == (unsigned long long)size))
				continue;
			md5_hex_of(buf + heads[i], want[w], hex);
			if (md5_known(known, hex)) {
				cut_at = heads[i];
				cut_len = want[w];
				found = true;
			}
		}
	}
	if (!found) {
		free(buf);
		return BIOS_FIX_NO;
	}
	if (!put_file(orig, buf, (size_t)size)) {
		fprintf(stderr, "bios: %s not fixed, %s cannot be written (%s)\n", path, orig, strerror(errno));
		free(buf);
		return BIOS_FIX_FAILED;
	}
	if (!put_file(path, buf + cut_at, cut_len)) {
		fprintf(stderr, "bios: %s not fixed, it cannot be written (%s)\n", path, strerror(errno));
		unlink(orig);
		free(buf);
		return BIOS_FIX_FAILED;
	}
	free(buf);
	fprintf(stderr, "bios: %s fixed, %u bytes of header and %llu of tail cut, the original is kept as %s\n",
	        path, (unsigned)cut_at, (unsigned long long)size - cut_at - cut_len, orig);
	return BIOS_FIX_DONE;
}

/* check_names' walk, for the first name there, which is the one the core
 * would take: fixed when it is a bad size and a cut proves out */
static bios_fix_state fix_names(const char *names, const unsigned (*bytes)[CFG_BIOS_SIZES],
                                const char (*md5)[CFG_BIOS_MD5][CFG_MD5_HEX], const char *dir,
                                bios_fixed *fx)
{
	const char *p = names;
	int k;

	memset(fx, 0, sizeof *fx);
	for (k = 0; *p; k++) {
		size_t n = strcspn(p, ",");
		char path[CFG_STR * 3];
		struct stat st;

		snprintf(path, sizeof path, "%s/%.*s", dir, (int)n, p);
		if (n && bios_there(path, &st)) {
			const unsigned *want = k < CFG_BIOS_NAMES ? bytes[k] : NULL;
			bios_fix_state r;

			if (!want || !want[0] || size_good(want, st.st_size)) return BIOS_FIX_NO;
			r = fix_one(path, st.st_size, want, md5[k]);
			if (r == BIOS_FIX_DONE) snprintf(fx->name, sizeof fx->name, "%.*s", (int)n, p);
			return r;
		}
		p += n;
		if (*p) p++;
	}
	return BIOS_FIX_NO;
}

bios_fix_state bios_fix(const system_cfg *s, const char *dir, bios_fixed *fx)
{
	return fix_names(s->disc_bios, (const unsigned (*)[CFG_BIOS_SIZES])s->bios_bytes,
	                 (const char (*)[CFG_BIOS_MD5][CFG_MD5_HEX])s->bios_md5, dir, fx);
}

bios_fix_state bios_fix_file(const system_cfg *s, const char *file, bool disc, const char *dir,
                             bios_fixed *fx)
{
	const unsigned (*bytes)[CFG_BIOS_SIZES] = NULL;
	bios_md5s md5 = NULL;
	const char *names = names_for(s, file, disc, &bytes, &md5);

	if (!names) {
		memset(fx, 0, sizeof *fx);
		return BIOS_FIX_NO;
	}
	return fix_names(names, bytes, md5, dir, fx);
}

void bios_fixed_message(const bios_fixed *fx, char *out, size_t n)
{
	snprintf(out, n, T(S_LAUNCH_BIOS_FIXED), fx->name);
}

int bios_fix_all(const systems_cfg *c, const char *dir, char *said, size_t n)
{
	int i, fixed = 0;
	bios_fixed first = { "" };

	for (i = 0; i < c->count; i++) {
		const system_cfg *s = &c->systems[i];
		bios_fixed fx;
		int t;

		for (t = 0; t < 2; t++) {
			if (t ? !s->type_bios[0] : !s->disc_bios[0]) continue;
			if (fix_names(t ? s->type_bios : s->disc_bios,
			              (const unsigned (*)[CFG_BIOS_SIZES])(t ? s->type_bios_bytes : s->bios_bytes),
			              (const char (*)[CFG_BIOS_MD5][CFG_MD5_HEX])(t ? s->type_bios_md5 : s->bios_md5),
			              dir, &fx) == BIOS_FIX_DONE) {
				if (!fixed) first = fx;
				fixed++;
			}
		}
	}
	if (said && n) {
		said[0] = '\0';
		if (fixed == 1)
			bios_fixed_message(&first, said, n);
		else if (fixed > 1)
			snprintf(said, n, TN(S_LAUNCH_BIOS_FIXED_MANY, fixed), fixed);
	}
	return fixed;
}
