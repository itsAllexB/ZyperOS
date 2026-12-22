/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model (src/album.h, DESIGN.md 11.68): the files it lists, the
 * days' headings, the albums, favorites, and a deleted picture's 30 days;
 * and the grid's cells, moves and scroll (src/albumgrid.h). */
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/album.h"
#include "../src/shotname.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static void listed(void)
{
	ck(alb_listed("a.png") && alb_listed("A.PNG") && alb_listed("b.jpg") && alb_listed("c.JPEG"),
	   "a PNG and a JPEG are listed, in capitals too");
	ck(!alb_listed(".DS_Store") && !alb_listed("._a.png") && !alb_listed(".hidden.png"),
	   "a file that starts with a dot is never listed: a Mac leaves ._name.png beside a picture");
	ck(!alb_listed("a.png.part") && !alb_listed("a.bmp") && !alb_listed("a.mp4"),
	   "nor a file of another kind, or one still being copied");
	ck(!alb_listed("png") && !alb_listed("") && !alb_listed(".png"),
	   "nor a name that is only the ending, or no name");
}

static alb_head head(int y, int mo, int d, int h, int mi, int s, long now)
{
	alb_head o;

	alb_head_of(shot_secs(y, mo, d, h, mi, s), now, &o);
	return o;
}

static void days(void)
{
	long now = shot_secs(2026, 12, 22, 22, 0, 0);   /* a Tuesday */
	alb_head a, b;

	a = head(2026, 12, 22, 0, 0, 1, now);
	b = head(2026, 12, 23, 9, 0, 0, now);
	ck(a.kind == ALB_H_TODAY, "a picture of this day is under Today");
	ck(b.kind == ALB_H_TODAY && b.key == a.key, "and one from the future too: a clock that was wrong");
	a = head(2026, 12, 21, 23, 59, 59, now);
	ck(a.kind == ALB_H_YESTERDAY, "the last second of the day before is Yesterday");
	a = head(2026, 12, 19, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 6, "three days ago is its weekday, a Saturday");
	a = head(2026, 12, 16, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 3, "six days ago still is");
	a = head(2026, 12, 15, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 15, "seven days ago is its day, December 15");
	b = head(2026, 12, 15, 1, 0, 0, now);
	ck(b.key == a.key && head(2026, 12, 14, 1, 0, 0, now).key != a.key, "one heading a day");
	a = head(2026, 11, 23, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY, "29 days ago is the last with a day of its own");
	a = head(2026, 11, 22, 12, 0, 0, now);
	b = head(2026, 11, 1, 0, 0, 0, now);
	ck(a.kind == ALB_H_MONTH && a.mon == 11 && a.year == 2026, "30 days ago is under its month");
	ck(b.kind == ALB_H_MONTH && b.key == a.key && head(2026, 10, 31, 0, 0, 0, now).key != a.key,
	   "one heading a month of this year");
	a = head(2025, 12, 30, 12, 0, 0, now);
	b = head(2025, 1, 2, 0, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2025 && b.key == a.key, "and one a year before that");

	now = shot_secs(2027, 1, 5, 12, 0, 0);
	a = head(2026, 12, 20, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 20, "across a new year, a day of the last 30 keeps its day");
	a = head(2026, 11, 30, 12, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2026, "and an older one of last year is under its year");
}

/* ---- a card the check makes ------------------------------------------------ */

static char g_card[512];

static int rm_one(const char *path, const struct stat *st, int flag, struct FTW *f)
{
	(void)st; (void)flag; (void)f;
	return remove(path);
}

static void card_rm(void)
{
	if (g_card[0]) {
		chmod(g_card, 0755);
		nftw(g_card, rm_one, 16, FTW_DEPTH | FTW_PHYS);
	}
}

static void mkdirs(const char *path)
{
	char b[1024];

	snprintf(b, sizeof b, "%s", path);
	for (char *s = b + 1; *s; s++)
		if (*s == '/') { *s = 0; mkdir(b, 0755); *s = '/'; }
}

/* A file on the card, its folders made; its own time when y is not 0 */
static void put(const char *rel, int y, int mo, int d)
{
	char p[1024];
	int fd;

	snprintf(p, sizeof p, "%s/%s", g_card, rel);
	mkdirs(p);
	fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) { perror(p); exit(2); }
	if (write(fd, "x", 1) != 1) { perror(p); exit(2); }
	close(fd);
	if (y) {
		struct tm tm = { .tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = 12, .tm_isdst = -1 };
		struct timespec ts[2] = { { mktime(&tm), 0 }, { mktime(&tm), 0 } };

		utimensat(AT_FDCWD, p, ts, 0);
	}
}

static bool on_card(const char *rel)
{
	char p[1024];

	snprintf(p, sizeof p, "%s/%s", g_card, rel);
	return access(p, F_OK) == 0;
}

static const alb_item *item(const alb_item *it, int n, const char *path)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(it[i].path, path)) return &it[i];
	return NULL;
}

#define SM1 "Screenshots/SNES/Super Metroid 2026-12-22 21.40.05.png"
#define SM2 "Screenshots/SNES/Super Metroid 2026-12-21 10.00.00.png"
#define MF  "Screenshots/GBA/Metroid Fusion 2026-12-22 21.50.00.png"
#define ZY  "Screenshots/ZyperOS/ZyperOS 2026-12-20 08.00.00.png"
#define BOR "Saves/openbor/ScreenShots/He-Man - 0000.png"

static const alb_sys SYS[] = { { "SNES" }, { "GBA" }, { "OPENBOR" } };

static void scan(void)
{
	alb_item *it = (alb_item *)1;
	alb_album al[16];
	const alb_item *x;
	int n, na;

	ck(alb_scan(g_card, SYS, 3, 2, &it) == 0 && it == NULL, "a card with no Screenshots and no Pictures has none");

	put(SM1, 0, 0, 0); put(SM2, 0, 0, 0); put(MF, 0, 0, 0); put(ZY, 0, 0, 0);
	put("Screenshots/SNES/._Super Metroid 2026-12-22 21.40.05.png", 0, 0, 0);
	put("Screenshots/SNES/notes.txt", 0, 0, 0);
	put("Screenshots/Other/X 2026-12-22 10.00.00.png", 0, 0, 0);
	put("Pictures/map.jpg", 2026, 12, 2);
	put("Pictures/trip/day 1.PNG", 2026, 12, 1);
	put("Pictures/.thumbs/x.png", 2026, 12, 3);
	put(BOR, 2026, 11, 30);

	n = alb_scan(g_card, SYS, 3, 2, &it);
	ck(n == 7, "seven pictures: not the Mac's ._ file, the text file, a folder no system has, or a hidden folder");
	if (n != 7) { free(it); return; }
	ck(!strcmp(it[0].path, MF) && !strcmp(it[1].path, SM1) && !strcmp(it[2].path, SM2) && !strcmp(it[3].path, ZY),
	   "the newest first, by the time in the name");
	ck(!strcmp(it[4].path, "Pictures/map.jpg") && !strcmp(it[5].path, "Pictures/trip/day 1.PNG") && !strcmp(it[6].path, BOR),
	   "and by the file's own time where the name has none");
	ck(it[0].owner == 1 && it[0].kind == ALB_SHOT && it[0].glen == 14, "a shot has its system and its game's part");
	ck(it[1].owner == 0 && it[1].glen == 13, "of each system");
	x = item(it, n, ZY);
	ck(x && x->owner == -1 && x->kind == ALB_SHOT && x->glen == 7, "the launcher's own screens are no system's");
	x = item(it, n, "Pictures/trip/day 1.PNG");
	ck(x && x->kind == ALB_PIC && x->owner == -1 && x->glen == 0, "one of Pictures has no game, in a folder of its own too");
	x = item(it, n, BOR);
	ck(x && x->owner == 2 && x->kind == ALB_SHOT && x->glen == 6, "OpenBOR's own are OpenBOR's, by the module");

	ck(on_card("Screenshots/SNES/notes.txt") && on_card("Screenshots/Other/X 2026-12-22 10.00.00.png"),
	   "a file that is not listed is left where it is");
	na = alb_albums(it, n, NULL, 0, al, 16);
	ck(na == 7, "seven albums");
	if (na == 7) {
		ck(al[0].kind == ALB_A_FAV && al[0].count == 0 && al[0].first == -1, "Favorites first, empty");
		ck(al[1].kind == ALB_A_PICS && al[1].count == 2 && al[1].first == 4, "then Pictures, on its newest");
		ck(al[2].kind == ALB_A_GAME && !strcmp(al[2].game, "Metroid Fusion") && al[2].count == 1 && al[2].owner == 1 &&
		   !strcmp(al[3].game, "Super Metroid") && al[3].count == 2 && al[3].first == 1 &&
		   !strcmp(al[4].game, "ZyperOS") && al[4].owner == -1 && !strcmp(al[5].game, "He-Man"),
		   "then a game each, the one with the newest picture first");
		ck(al[6].kind == ALB_A_DELETED && al[6].count == 0 && al[6].first == -1, "Recently Deleted last, always");
		ck(alb_in_album(&al[3], &it[1]) && alb_in_album(&al[3], &it[2]) && !alb_in_album(&al[3], &it[0]) &&
		   alb_in_album(&al[1], &it[4]) && !alb_in_album(&al[1], &it[1]), "and each picture in its album");
	}
	free(it);

	/* Two games of one name on two systems are two albums */
	put("Screenshots/GBA/Super Metroid 2026-12-19 10.00.00.png", 0, 0, 0);
	n = alb_scan(g_card, SYS, 3, 2, &it);
	na = alb_albums(it, n, NULL, 0, al, 16);
	ck(n == 8 && na == 8, "a game of the same name on another system has an album of its own");
	free(it);
	ck(alb_albums(NULL, 0, NULL, 0, al, 16) == 3, "with no picture: Favorites, Pictures and Recently Deleted");
}

static void many(void)
{
	char rel[256];
	struct timespec t0, t1;
	alb_item *it = NULL;
	int n, ok = 1;

	for (int i = 0; i < 10000; i++) {
		snprintf(rel, sizeof rel, "Screenshots/GBA/Game %03d 20%02d-%02d-%02d %02d.%02d.%02d.png",
		         i % 250, 20 + i / 2000, 1 + (i / 200) % 10, 1 + (i / 10) % 20, i % 10, i % 60, (i * 7) % 60);
		put(rel, 0, 0, 0);
	}
	clock_gettime(CLOCK_MONOTONIC, &t0);
	n = alb_scan(g_card, SYS, 3, 2, &it);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	for (int i = 1; i < n; i++)
		if (it[i - 1].when < it[i].when) ok = 0;
	ck(n >= 10000 && ok, "10,000 pictures in one folder: all of them, in order");
	fprintf(stderr, "album: %d pictures read in %.0f ms\n", n,
	        (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
	ck((t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6 < 2000, "in under two seconds here");
	free(it);
}

int main(void)
{
	snprintf(g_card, sizeof g_card, "%s/album-check-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(g_card)) { perror("mkdtemp"); return 2; }
	atexit(card_rm);
	listed();
	days();
	scan();
	many();
	printf("album: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
