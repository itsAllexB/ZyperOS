/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PKCOPY_H
#define ZYPEROS_PKCOPY_H

/* The joypad a port reads: a copy of it through the kernel's uinput, which
 * portkeys feeds every event of the joypad while it holds the joypad itself
 * (EVIOCGRAB), so MENU and its chords are portkeys's to read whatever the
 * port does with its pad.
 *
 * Why: a port may take the joypad for itself. GTA San Andreas's gtasa opens
 * every /dev/input/event* and grabs the one that is a gamepad, and the
 * kernel then gives that device's events to it alone: FN, the R36S's MENU on
 * the same device, never reached portkeys, so MENU opened nothing and MENU+
 * START did not end the port. A port grabbing the copy grabs it from nobody
 * else: portkeys reads the joypad itself.
 *
 * The copy is the joypad for the port: the same name, the same ids (bus,
 * vendor, product, version: SDL's GUID, and so the mapping
 * SDL_GAMECONTROLLERCONFIG or gamecontrollerdb gives it), the same buttons,
 * axes with their ranges, properties and force feedback, every event of the
 * joypad written to it as the joypad sent it. Its phys is PORTPAD_PHYS
 * (src/portpad.h), which ZyperOS's own readers pass over. In the port's own
 * mount namespace (tools/portroot.c) the copy's nodes are where the
 * joypad's are and the copy's own are none, so the port finds one pad, at
 * the joypad's place.
 *
 * A port's rumble on the copy is played on the handheld's motor, whatever
 * drives it, so a port rumbles where a Diatom game does: on the joypad's own
 * force feedback (the Pixel 2, the G350, an R36S with a motor), on the
 * motor's own device (the Smart Pro S's pwm-vibrator), or on a plain line
 * (the Brick, the Brick Pro, the Smart Pro: tools/pkmotor.h). The copy
 * offers force feedback where there is one of them. Each effect the port
 * uploads is kept here and goes on at MENU > Sound > Rumble's share (Off is
 * no motor at all) times the gain the port asked for; the gain of the
 * joypad itself is never written, as it would stay after the port.
 *
 * The parts that are plain logic (which events go on, the line for
 * tools/portroot.c) build anywhere; the device's parts are Linux's. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __linux__
#include <linux/input.h>
#endif

#include "pkmotor.h"

/* A port's pad: the copy's file, the joypad's to write effects to, and the
 * effects' ids on each */
#define PKCOPY_EFFECTS PKM_EFFECTS
typedef struct {
	int      fd;                      /* the copy (uinput), -1 for none */
	int      ff;                      /* the motor's force feedback, opened to write, -1 */
	pkmotor  line;                    /* or its plain line */
	int      pct;                     /* MENU > Sound > Rumble's share */
	uint16_t gain;                    /* the port's, 0xFFFF for all of it */
	int16_t  real_id[PKCOPY_EFFECTS]; /* the copy's effect k is ff's real_id[k], -1 */
	bool     have[PKCOPY_EFFECTS];
	int32_t  count[PKCOPY_EFFECTS];   /* the plays last asked of it, 0 stopped */
	int64_t  until[PKCOPY_EFFECTS];   /* when they end by themselves, ms; -1 never */
#ifdef __linux__
	struct ff_effect fx[PKCOPY_EFFECTS]; /* as the port uploaded it */
#endif
	char     node[64], js[64];        /* the copy's /dev/input nodes, "" when not found */
} pkcopy;

/* A copy of the joypad open as `real` (read for its capabilities), made
 * through `uinput`; `name` its node, for the log. Its motor: the device with
 * force feedback at `ff_node`, or with none ("") the plain line `line`, or
 * none (NULL); at `pct` percent. False, with a line on stderr, where it
 * cannot be made; `c->fd` is -1 then. */
bool pkcopy_open(pkcopy *c, int real, const char *name, const char *uinput, const char *ff_node,
                 const pkmotor_line *line, int pct);

/* Whether a pad with force feedback made through uinput may be given to a
 * port on Linux `release` (uname's). Before 4.14 uinput hangs a CPU for good
 * when such a pad goes away, portkeys killed say, while a port holds an
 * effect. That is the A133 handhelds' 4.9 alone; ZyperOS's 4.9 has the later
 * code and says so itself by PKCOPY_SIGN, which is `sign`: a new portkeys may
 * run on an older system's kernel (an update stopped half way, the other
 * slot, files copied by hand). Every later kernel needs no sign and gives
 * none. Without it the port has its pad and no rumble. */
#define PKCOPY_SIGN "/sys/module/uinput/parameters/ff_safe"
bool pkcopy_ff_safe(const char *release, bool sign);

/* A strength the port asked for, 0 to 0xFFFF, at `pct` percent and `gain` */
uint16_t pkcopy_share(uint16_t strength, int pct, uint16_t gain);

/* Rumble's share changed (the in-game menu): the effects follow it, those
 * playing too; at 0 the motor stops */
void pkcopy_rumble(pkcopy *c, int pct);

/* Every effect the port plays stopped: the launcher is up over it */
void pkcopy_hush(pkcopy *c);

/* One event of the joypad, `type` `code` `value`, to the copy as it came.
 * False when the write failed */
bool pkcopy_put(const pkcopy *c, uint16_t type, uint16_t code, int32_t value);

/* Whether an event read from the joypad goes on to the copy: what a pad
 * sends (keys, axes, switches, their reports), but SYN_DROPPED, which the
 * copy's own queue says for itself when it fills. Never what is written TO a
 * pad: the kernel shows a play of the joypad's motor (EV_FF) to every reader
 * of the joypad too, so the port's rumble, played there by pkcopy_ff, is read
 * back here; put on the copy it would be the port's play again, and round
 * and round, a motor that never stops. */
bool pkcopy_passes(uint16_t type, uint16_t code);

/* What the port asked of the copy's force feedback, read and done on the
 * motor: an effect uploaded or erased, played or stopped, the gain. */
void pkcopy_ff(pkcopy *c);

void pkcopy_close(pkcopy *c);

/* The /dev/input jsN beside the event node `event` (/dev/input/eventN), from
 * sysfs: "" when it has none */
void pkcopy_js_of(const char *event, char *js, size_t n);

/* The line tools/portroot.c reads (src/portroot.h, portroot_pad): each pair
 * "REAL=COPY", the joypad's node and the copy's, space-separated: its event
 * node, and its jsN where both have one. Into `out`, "" for none; false
 * when it does not fit. */
bool pkcopy_line(char *out, size_t n, const char *real_event, const char *copy_event,
                 const char *real_js, const char *copy_js);

#endif
