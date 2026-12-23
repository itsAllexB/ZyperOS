/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PKMOTOR_H
#define ZYPEROS_PKMOTOR_H

/* A port's rumble on a motor that is a plain line, on or off, with no force
 * feedback of the kernel's: the TrimUI Brick's, Brick Pro's and Smart Pro's
 * (their hook in tools/pkdev.h, pkdev_motor). portkeys's copy of the joypad
 * offers the port force feedback (tools/pkcopy.h) and hands what the port
 * asks to this.
 *
 * Two parts. The effects, as the kernel's ff-memless keeps them for a pad
 * that has them: each with its strength, length and delay, played a number
 * of times, changed while it plays, the playing ones added up. And the
 * line: the sum as a duty cycle by diatom/port/brick_motor.h, the timing a
 * Diatom game's rumble has there, its stop after BM_QUIET_MS with no word
 * from the game included.
 *
 * The line is driven by a process of its own, started at the port's first
 * rumble: a duty cycle needs its edges on time, whatever portkeys draws or
 * waits for, and the motor has to stop however portkeys ends. It reads its
 * orders from a socket and does nothing on its own; the socket closed, which
 * the kernel does for a portkeys that is killed too, is its order to set the
 * line low and end.
 *
 * The effects and the line's state are plain logic on a clock handed in
 * (tools/pkmotor-check.c moves it by hand). */

#include <stdbool.h>
#include <stdint.h>

#include "../diatom/port/brick_motor.h"

#define PKM_EFFECTS 16

enum { PKM_UPLOAD = 1, PKM_PLAY, PKM_ERASE, PKM_HUSH };

/* An order: effect `slot` uploaded, played `count` times (0 stops it) or
 * erased; or every one stopped */
typedef struct {
	uint8_t  op, slot;
	uint16_t strong, weak;     /* 0 to 0xFFFF, the player's Rumble in them */
	uint16_t length, delay;    /* ms; length 0 is until stopped */
	int32_t  count;
} pkm_order;

typedef struct {
	struct {
		uint16_t strong, weak, length, delay;
		int32_t  count;        /* plays left, this one too; 0 is not started */
		unsigned from;         /* it is felt from here */
	} e[PKM_EFFECTS];
	bm_motor m;
	int      duty;             /* the sum last told to m */
} pkm;

void pkm_init(pkm *k);
void pkm_take(pkm *k, const pkm_order *o, unsigned now);
/* Whether the line is high at `now`; and then how long until that may
 * change, BM_NEVER while nothing plays or is to come */
bool pkm_pin(pkm *k, unsigned now);
unsigned pkm_wake(const pkm *k, unsigned now);

/* A handheld's motor line: opened, set up low, as a file that takes "1" and
 * "0" at its start; -1 with a line on stderr where it cannot be used */
typedef struct pkmotor_line {
	int (*open)(void);
} pkmotor_line;

typedef struct {
	const pkmotor_line *line;  /* NULL for none */
	int  pin, to;              /* the line's file and the helper's socket, -1 */
	bool none;                 /* the line could not be opened: not tried again */
} pkmotor;

void pkmotor_init(pkmotor *m, const pkmotor_line *line);
/* The helper started, where the line can be opened and none runs: true when
 * it was, and then it knows none of the effects uploaded before */
bool pkmotor_starts(pkmotor *m);
/* An order to it; nothing where none runs */
void pkmotor_order(pkmotor *m, const pkm_order *o);
/* The helper ended, the line low */
void pkmotor_end(pkmotor *m);

#endif
