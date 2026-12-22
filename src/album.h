/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_H
#define ZYPEROS_ALBUM_H

/* Album's model (DESIGN.md 11.68): the pictures of the card as the page
 * shows them. The Screenshot hotkey's (src/shotname.h names the files),
 * OpenBOR's own, and the player's in Pictures/. Pure C, no SDL: the page is
 * src/album_screen.c, the viewer src/album_view.c, and tools/album-check.c
 * holds this (make check-album). */
#include <stdbool.h>
#include <stddef.h>

/* The player's own pictures, under P_CARD, to any depth */
#define ALB_PICTURES_DIR "Pictures"

typedef enum { ALB_SHOT, ALB_PIC } alb_kind;

/* One picture */
typedef struct {
	char path[256];        /* from the card's root */
	long when;             /* shot_secs' seconds; a Pictures file's from its own time */
	short owner;           /* its system's place in the list given to alb_scan, -1 for none */
	unsigned short glen;   /* how much of the file's name is the game's part, 0 for none */
	unsigned char kind, fav;
	short days;            /* in Recently Deleted: the days it has left; else 0 */
} alb_item;

/* A file Album lists, by its name alone: a PNG or a JPEG whose name does
 * not start with a dot (a Mac leaves ._name.png beside each picture it
 * copies, and .DS_Store in each folder). */
bool alb_listed(const char *name);

/* The heading a picture is under on the Library (DESIGN.md 11.68): a day
 * each for the last 30 (Today, Yesterday, the weekday for the five before,
 * then "December 12"), then a month each of this year, then a year each.
 * By the calendar's days alone, as src/shotname.h keeps a time: never
 * through a time zone. A picture later than now is under Today. */
typedef enum { ALB_H_TODAY, ALB_H_YESTERDAY, ALB_H_WEEKDAY, ALB_H_DAY, ALB_H_MONTH, ALB_H_YEAR } alb_head_kind;
typedef struct {
	alb_head_kind kind;
	int year, mon, day;
	int wday;          /* 0 Sunday */
	long key;          /* the same for two pictures under one heading; a later heading's is larger */
} alb_head;
/* `when` and `now` as shot_secs keeps them */
void alb_head_of(long when, long now, alb_head *out);
/* The days a heading of its own goes back */
#define ALB_HEAD_DAYS 30

#endif
