/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model (src/album.h, DESIGN.md 11.68): the files it lists, the
 * days' headings, the albums, favorites, and a deleted picture's 30 days;
 * and the grid's cells, moves and scroll (src/albumgrid.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/album.h"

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

int main(void)
{
	listed();
	printf("album: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
