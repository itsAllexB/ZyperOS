/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * zyperos-tune: src/eqtune.h's chain as a LADSPA plugin, for tuning a
 * handheld's sound while it plays.
 *
 * Every program here plays through ALSA's `default` (the launcher, MP4,
 * Diatom through SDL 2), so one plugin in front of the mix they share is in
 * the path of all of them: tools/tune/tune.sh stands a copy of the system's
 * /etc/asound.conf in for it whose `default` is plug -> alsa-lib's ladspa
 * PCM (this plugin) -> plug -> the mix, as sd/zyperos/eq-port.sh does for a
 * port's equalizer. Nothing of ZyperOS is built again for it, and a restart
 * of the handheld takes it away.
 *
 * It is a rig for finding a tuning, not how one ships: what is found here
 * goes into the tree as eqtune.h run by the programs themselves, as
 * eqdsp.h's five bands are.
 *
 * The settings are in /run/zyperos/eqtune (eqtune.h's tune_share), written
 * by tools/tune's zytune. The file is mapped once and read at the start of
 * every period, a few loads and no system call; the period's meters go back
 * into it. A file that is not there yet is looked for again about once a
 * second, and with none the sound passes as it came. So it does while the
 * file's `hold` is set: headphones are in the jack (zytune watch), and a
 * speaker's tuning is not for them.
 *
 * One plugin, stereo: two inputs and two outputs, the config binding the
 * program's two channels to them (policy none). Label "zyperos_tune".
 */
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "ladspa.h"
#include "eqtune.h"

/* ZyperOS's own number, one past its equalizer's; the config loads the
 * plugin by its folder and label, never by this */
#define ZTN_ID 4254

enum { IN_L, IN_R, OUT_L, OUT_R, PORTS };

typedef struct {
	LADSPA_Data *port[PORTS];
	tune_state   t;
	unsigned long rate;
	volatile tune_share *share;       /* the settings, mapped; NULL until there */
	int          meters;              /* mapped for writing too: the meters go back */
	uint32_t     seen;                /* the file's count last taken */
	uint32_t     held;                /* and its hold (2: none taken yet) */
	unsigned long look_in;            /* frames until the file is looked for again */
	float        buf[TUNE_SEG * 2];
} ztn;

static const char *share_path(void)
{
	const char *e = getenv("ZYPEROS_EQTUNE_FILE");

	return e && *e ? e : TUNE_SHARE_PATH;
}

/* The file mapped, for writing too when it lets us (the meters) */
static volatile tune_share *share_map(int *meters)
{
	int fd = open(share_path(), O_RDWR | O_CLOEXEC);
	void *m;

	*meters = fd >= 0;
	if (fd < 0) fd = open(share_path(), O_RDONLY | O_CLOEXEC);
	if (fd < 0) return NULL;
	m = mmap(NULL, sizeof(tune_share), *meters ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	return m == MAP_FAILED ? NULL : (volatile tune_share *)m;
}

/* The settings when there are new ones and they are whole: true with them
 * in `p`. The file is looked for about once a second while there is none. */
static int settings(ztn *z, unsigned long frames, tune_params *p)
{
	if (!z->share) {
		if (z->look_in > frames) {
			z->look_in -= frames;
			return 0;
		}
		z->look_in = z->rate;
		if (!(z->share = share_map(&z->meters))) return 0;
		z->seen = 1;
		z->held = 2;
	}
	return tune_share_take(z->share, &z->seen, &z->held, TUNE_HOLD_ALL, p);
}

static LADSPA_Handle instantiate(const LADSPA_Descriptor *d, unsigned long rate)
{
	ztn *z = calloc(1, sizeof *z);

	(void)d;
	if (!z) return NULL;
	z->rate = rate ? rate : 48000;
	z->seen = 1;
	z->held = 2;
	tune_init(&z->t, (int)z->rate, 1.0f);
	return z;
}

static void connect_port(LADSPA_Handle h, unsigned long port, LADSPA_Data *where)
{
	ztn *z = h;

	if (port < PORTS) z->port[port] = where;
}

/* A stream starting: at the settings as they are, with no move */
static void activate(LADSPA_Handle h)
{
	ztn *z = h;
	tune_params p;

	z->look_in = 0;
	z->seen = 1;
	z->held = 2;
	tune_init(&z->t, (int)z->rate, 1.0f);
	if (settings(z, 0, &p)) tune_jump(&z->t, &p);
}

static void run(LADSPA_Handle h, unsigned long frames)
{
	ztn *z = h;
	const LADSPA_Data *l = z->port[IN_L], *r = z->port[IN_R];
	LADSPA_Data *ol = z->port[OUT_L], *or_ = z->port[OUT_R];
	tune_params p;
	unsigned long at = 0, i;

	if (!l || !r || !ol || !or_) return;
	if (settings(z, frames, &p)) tune_set(&z->t, &p);
	if (!tune_active(&z->t) && !(z->share && z->meters)) {
		/* Off, and nobody to show a meter to: the sound as it came */
		if (ol != l) memmove(ol, l, frames * sizeof *ol);
		if (or_ != r) memmove(or_, r, frames * sizeof *or_);
		return;
	}
	/* Through the chain a run at a time, the two channels side by side */
	while (at < frames) {
		const unsigned long n = frames - at < TUNE_SEG ? frames - at : TUNE_SEG;

		for (i = 0; i < n; i++) {
			z->buf[i * 2] = l[at + i];
			z->buf[i * 2 + 1] = r[at + i];
		}
		tune_run_f(&z->t, z->buf, (int)n);
		for (i = 0; i < n; i++) {
			ol[at + i] = z->buf[i * 2];
			or_[at + i] = z->buf[i * 2 + 1];
		}
		at += n;
	}
	if (z->share && z->meters) tune_share_meter(z->share, &z->t);
}

static void deactivate(LADSPA_Handle h)
{
	ztn *z = h;

	if (z->share) munmap((void *)z->share, sizeof(tune_share));
	z->share = NULL;
}

static void cleanup(LADSPA_Handle h)
{
	deactivate(h);
	free(h);
}

static const LADSPA_PortDescriptor PORT_KIND[PORTS] = {
	LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO,
	LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO,
};
static const char *const PORT_NAME[PORTS] = { "Input L", "Input R", "Output L", "Output R" };
static const LADSPA_PortRangeHint PORT_HINT[PORTS] = { { 0, 0, 0 } };

static const LADSPA_Descriptor DESCRIPTOR = {
	.UniqueID = ZTN_ID,
	.Label = "zyperos_tune",
	.Properties = LADSPA_PROPERTY_HARD_RT_CAPABLE,
	.Name = "ZyperOS tuning chain",
	.Maker = "ZyperOS",
	.Copyright = "GPL-3.0",
	.PortCount = PORTS,
	.PortDescriptors = PORT_KIND,
	.PortNames = PORT_NAME,
	.PortRangeHints = PORT_HINT,
	.instantiate = instantiate,
	.connect_port = connect_port,
	.activate = activate,
	.run = run,
	.deactivate = deactivate,
	.cleanup = cleanup,
};

const LADSPA_Descriptor *ladspa_descriptor(unsigned long index)
{
	return index == 0 ? &DESCRIPTOR : NULL;
}
