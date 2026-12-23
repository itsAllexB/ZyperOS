/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/eqtune.h, which is where it is changed: MP4, the
 * menu music and Diatom tune the speaker with the same chain. Copy it back
 * here whole; tools/check-copies.py compares. */
#ifndef ZYPEROS_EQTUNE_H
#define ZYPEROS_EQTUNE_H

/* A tuning chain for one output, made to be set while it plays: a
 * parametric equalizer, then a compressor, then a limiter.
 *
 *   in -> trim -> TUNE_BANDS biquads -> compressor -> limiter -> out
 *
 * src/eqdsp.h is the player's equalizer: five fixed bands in whole steps.
 * This is what comes under it, for the hardware: a speaker's own correction
 * (a high-pass under what it can play, its resonances notched, its level
 * held), found by ear and by measurement on the handheld itself. So every
 * number here can move: each band's kind, frequency, gain and Q, and the
 * compressor's threshold, ratio, knee, attack, release, make-up, detector
 * and mix.
 *
 * Header-only and pure C (libm), as eqdsp.h is, so a plugin, a program and
 * a check on a computer all build it as it is. The samples are interleaved
 * stereo floats at a full scale the caller names (tune_init's `fs`: 1 for a
 * LADSPA plugin, 32768 for 16-bit's scale as eqdsp.h takes them); every
 * level here is in dB of that full scale.
 *
 * The filters are RBJ's cookbook biquads in direct form I, whose
 * coefficients can move under a playing signal. A change moves over
 * TUNE_RAMP_MS, a millisecond a step: frequencies along a logarithm, the
 * rest in straight lines. A peak or a shelf turned off goes to 0 dB first
 * (the identity), stays there until what it still rings with has died away
 * (tune_settle), and only then is taken out; one turned on comes from 0 dB.
 * So neither is heard as a step; the other kinds change at once. The whole chain turned off or on
 * (tune_params.on, the A/B of a tuning) is a crossfade with the sound as it
 * came, over the same time.
 *
 * The compressor is feed-forward with a soft knee (Giannoulis, Massberg and
 * Reiss, "Digital Dynamic Range Compressor Design", 2012): the level is the
 * louder channel's (stereo-linked), its peak or its RMS over about 10 ms;
 * every TUNE_BLOCK frames the gain computer takes the block's level, and
 * the gain reduction it asks for is smoothed in dB by the attack and the
 * release, the gain moving to it in a straight line over the next block. So
 * one logarithm and one power a block, none a sample. `mix` is the share of
 * the compressed sound in what goes on (1 all of it, less is parallel
 * compression).
 *
 * The limiter is eqdsp.h's: the gain comes down at once where a sample
 * would pass the ceiling and goes back over TUNE_LIM_REL_MS, both channels
 * together. No sample leaves above the ceiling.
 *
 * Off costs a look: with `on` 0 and no crossfade under way, tune_run_f
 * measures the peak for the meters and touches no sample.
 *
 * The settings come through a file (tune_share, below) that a tool writes
 * and whatever runs the chain maps and reads once a period, as a port's
 * plugin reads eqdsp.h's eq_share. The chain writes its meters back into
 * it. tools/tune has the tool, the plugin and the page that drives them. */

#include <math.h>
#include <stdint.h>
#include <string.h>

#define TUNE_BANDS      8
#define TUNE_RAMP_MS    20
#define TUNE_SEG        256          /* frames a run works through at most */
#define TUNE_BLOCK      16           /* frames between two looks of the gain computer */
#define TUNE_LIM_REL_MS 100
#define TUNE_RMS_MS     10

/* A band's kind */
enum {
	TUNE_OFF, TUNE_PEAK, TUNE_LOSHELF, TUNE_HISHELF,
	TUNE_HIPASS, TUNE_LOPASS, TUNE_NOTCH, TUNE_TYPES
};

typedef struct {
	int32_t type;
	float   freq;                    /* Hz */
	float   gain;                    /* dB: a peak's and a shelf's */
	float   q;
} tune_band;

/* Everything that can be set. Every field is four bytes, so the struct is
 * the same on every machine that writes or reads the file; TUNE_NUMS numbers
 * in this order are how a line of text carries it (tune_to_nums). */
typedef struct {
	int32_t   on;                    /* 0: the sound as it came */
	float     pre_db;                /* a trim before everything */
	int32_t   eq_on;
	int32_t   comp_on;
	float     thresh_db;             /* dB of full scale */
	float     ratio;                 /* 1 none */
	float     knee_db;               /* how wide, 0 a hard knee */
	float     attack_ms, release_ms;
	float     makeup_db;
	int32_t   rms;                   /* the detector: 0 peak, 1 RMS */
	float     mix;                   /* 0..1 of the compressed sound */
	int32_t   lim_on;
	float     ceil_db;               /* the limiter's ceiling, dB of full scale */
	tune_band band[TUNE_BANDS];
} tune_params;

#define TUNE_NUMS (14 + 4 * TUNE_BANDS)

/* Bypassed, flat, a gentle compressor ready but off, the limiter on */
static inline void tune_defaults(tune_params *p)
{
	static const float f[TUNE_BANDS] = { 80, 160, 315, 630, 1250, 2500, 5000, 10000 };
	int b;

	memset(p, 0, sizeof *p);
	p->eq_on = 1;
	p->thresh_db = -18.0f;
	p->ratio = 3.0f;
	p->knee_db = 6.0f;
	p->attack_ms = 10.0f;
	p->release_ms = 150.0f;
	p->mix = 1.0f;
	p->lim_on = 1;
	p->ceil_db = -1.0f;
	for (b = 0; b < TUNE_BANDS; b++) {
		p->band[b].type = TUNE_OFF;
		p->band[b].freq = f[b];
		p->band[b].q = 1.0f;
	}
}

/* `v` held to lo..hi; `d` for a number that is none (the file is anyone's
 * to write, and it is read on the thread that plays the sound) */
static inline float tune_hold(float v, float lo, float hi, float d)
{
	if (!(v == v)) return d;
	return v < lo ? lo : v > hi ? hi : v;
}

/* Every field held to what the chain can run, at `rate` */
static inline void tune_clean(tune_params *p, int rate)
{
	const float top = 0.45f * (float)rate < 20000.0f ? 0.45f * (float)rate : 20000.0f;
	int b;

	p->on = p->on != 0;
	p->eq_on = p->eq_on != 0;
	p->comp_on = p->comp_on != 0;
	p->rms = p->rms != 0;
	p->lim_on = p->lim_on != 0;
	p->pre_db = tune_hold(p->pre_db, -24.0f, 24.0f, 0.0f);
	p->thresh_db = tune_hold(p->thresh_db, -60.0f, 0.0f, 0.0f);
	p->ratio = tune_hold(p->ratio, 1.0f, 20.0f, 1.0f);
	p->knee_db = tune_hold(p->knee_db, 0.0f, 24.0f, 0.0f);
	p->attack_ms = tune_hold(p->attack_ms, 0.1f, 200.0f, 10.0f);
	p->release_ms = tune_hold(p->release_ms, 5.0f, 2000.0f, 150.0f);
	p->makeup_db = tune_hold(p->makeup_db, -12.0f, 24.0f, 0.0f);
	p->mix = tune_hold(p->mix, 0.0f, 1.0f, 1.0f);
	p->ceil_db = tune_hold(p->ceil_db, -12.0f, 0.0f, -1.0f);
	for (b = 0; b < TUNE_BANDS; b++) {
		tune_band *k = &p->band[b];

		if (k->type < 0 || k->type >= TUNE_TYPES) k->type = TUNE_OFF;
		k->freq = tune_hold(k->freq, 20.0f, top, 1000.0f);
		k->gain = tune_hold(k->gain, -18.0f, 18.0f, 0.0f);
		k->q = tune_hold(k->q, 0.1f, 20.0f, 1.0f);
	}
}

/* The settings as TUNE_NUMS numbers, and back (not cleaned: tune_set does) */
static inline void tune_to_nums(const tune_params *p, double n[TUNE_NUMS])
{
	int b, i = 0;

	n[i++] = p->on;        n[i++] = p->pre_db;     n[i++] = p->eq_on;
	n[i++] = p->comp_on;   n[i++] = p->thresh_db;  n[i++] = p->ratio;
	n[i++] = p->knee_db;   n[i++] = p->attack_ms;  n[i++] = p->release_ms;
	n[i++] = p->makeup_db; n[i++] = p->rms;        n[i++] = p->mix;
	n[i++] = p->lim_on;    n[i++] = p->ceil_db;
	for (b = 0; b < TUNE_BANDS; b++) {
		n[i++] = p->band[b].type;
		n[i++] = p->band[b].freq;
		n[i++] = p->band[b].gain;
		n[i++] = p->band[b].q;
	}
}

static inline void tune_from_nums(tune_params *p, const double n[TUNE_NUMS])
{
	int b, i = 0;

	p->on = (int32_t)n[i++];        p->pre_db = (float)n[i++];
	p->eq_on = (int32_t)n[i++];     p->comp_on = (int32_t)n[i++];
	p->thresh_db = (float)n[i++];   p->ratio = (float)n[i++];
	p->knee_db = (float)n[i++];     p->attack_ms = (float)n[i++];
	p->release_ms = (float)n[i++];  p->makeup_db = (float)n[i++];
	p->rms = (int32_t)n[i++];       p->mix = (float)n[i++];
	p->lim_on = (int32_t)n[i++];    p->ceil_db = (float)n[i++];
	for (b = 0; b < TUNE_BANDS; b++) {
		p->band[b].type = (int32_t)n[i++];
		p->band[b].freq = (float)n[i++];
		p->band[b].gain = (float)n[i++];
		p->band[b].q = (float)n[i++];
	}
}

/* ---- the chain ------------------------------------------------------------ */

/* One filter's coefficients, divided by its a0 */
typedef struct { float b0, b1, b2, a1, a2; } tune_coef;

typedef struct {
	int         rate;
	int         tick;               /* frames a millisecond: one ramp step */
	float       fs;                 /* the samples' full scale */
	tune_params now, want;          /* as it is, and as it is going to be */
	int         steps;              /* steps left in the move, 0 at rest */
	int         until;              /* frames left in this step */
	tune_coef   c[TUNE_BANDS];
	/* Each filter's last two inputs and outputs, a channel each */
	float       x1[TUNE_BANDS][2], x2[TUNE_BANDS][2], y1[TUNE_BANDS][2], y2[TUNE_BANDS][2];
	int         settle[TUNE_BANDS]; /* frames a band turned off stays, at 0 dB, until it is taken away */
	float       pre;                /* the trim, linear */
	float       blend;              /* 0 the sound as it came, 1 the chain's */
	float       blend_step;         /* a frame of the crossfade */
	/* The compressor */
	float       ms, ms_c;           /* the mean square, and a frame's share of it */
	float       blk;                /* this block's level so far (a peak, or the mean square) */
	int         blk_n;              /* frames left until the gain computer looks again */
	float       gr;                 /* the gain reduction now, dB, 0 or more */
	float       g, g_step;          /* the gain (with the make-up), and its step a frame */
	float       att, rel;           /* how much of a rise, of a fall, a block takes */
	/* The limiter */
	float       lim_env, lim_rel, ceil;
	/* The meters since they were last taken: peaks of full scale, dB of reduction */
	float       m_in, m_out, m_gr, m_lim;
} tune_state;

static inline int tune_gainy(int type)
{
	return type == TUNE_PEAK || type == TUNE_LOSHELF || type == TUNE_HISHELF;
}

/* Band `k`'s filter at `rate` */
static inline void tune_coef_of(tune_coef *c, const tune_band *k, int rate)
{
	const float w0 = 2.0f * 3.14159265358979f * k->freq / (float)rate;
	const float cw = cosf(w0), sw = sinf(w0), alpha = sw / (2.0f * k->q);
	const float A = powf(10.0f, k->gain / 40.0f);
	float b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

	switch (k->type) {
	case TUNE_PEAK:
		b0 = 1 + alpha * A;  b1 = -2 * cw;  b2 = 1 - alpha * A;
		a0 = 1 + alpha / A;  a1 = -2 * cw;  a2 = 1 - alpha / A;
		break;
	case TUNE_LOSHELF: {
		const float sa = 2.0f * sqrtf(A) * alpha;

		b0 = A * ((A + 1) - (A - 1) * cw + sa);
		b1 = 2 * A * ((A - 1) - (A + 1) * cw);
		b2 = A * ((A + 1) - (A - 1) * cw - sa);
		a0 = (A + 1) + (A - 1) * cw + sa;
		a1 = -2 * ((A - 1) + (A + 1) * cw);
		a2 = (A + 1) + (A - 1) * cw - sa;
		break;
	}
	case TUNE_HISHELF: {
		const float sa = 2.0f * sqrtf(A) * alpha;

		b0 = A * ((A + 1) + (A - 1) * cw + sa);
		b1 = -2 * A * ((A - 1) + (A + 1) * cw);
		b2 = A * ((A + 1) + (A - 1) * cw - sa);
		a0 = (A + 1) - (A - 1) * cw + sa;
		a1 = 2 * ((A - 1) - (A + 1) * cw);
		a2 = (A + 1) - (A - 1) * cw - sa;
		break;
	}
	case TUNE_HIPASS:
		b0 = (1 + cw) / 2;  b1 = -(1 + cw);  b2 = (1 + cw) / 2;
		a0 = 1 + alpha;     a1 = -2 * cw;    a2 = 1 - alpha;
		break;
	case TUNE_LOPASS:
		b0 = (1 - cw) / 2;  b1 = 1 - cw;     b2 = (1 - cw) / 2;
		a0 = 1 + alpha;     a1 = -2 * cw;    a2 = 1 - alpha;
		break;
	case TUNE_NOTCH:
		b0 = 1;             b1 = -2 * cw;    b2 = 1;
		a0 = 1 + alpha;     a1 = -2 * cw;    a2 = 1 - alpha;
		break;
	default:
		break;
	}
	c->b0 = b0 / a0;
	c->b1 = b1 / a0;
	c->b2 = b2 / a0;
	c->a1 = a1 / a0;
	c->a2 = a2 / a0;
}

/* What `now` works out to: the filters, the trim, the times, the ceiling */
static inline void tune_derive(tune_state *t)
{
	const float r = (float)t->rate;
	int b;

	for (b = 0; b < TUNE_BANDS; b++) tune_coef_of(&t->c[b], &t->now.band[b], t->rate);
	t->pre = powf(10.0f, t->now.pre_db / 20.0f);
	t->att = 1.0f - expf(-1000.0f * (float)TUNE_BLOCK / (t->now.attack_ms * r));
	t->rel = 1.0f - expf(-1000.0f * (float)TUNE_BLOCK / (t->now.release_ms * r));
	t->ceil = t->fs * powf(10.0f, t->now.ceil_db / 20.0f);
}

/* A chain that has nothing behind it: no filter rings, nothing is held down */
static inline void tune_rest(tune_state *t)
{
	memset(t->x1, 0, sizeof t->x1);
	memset(t->x2, 0, sizeof t->x2);
	memset(t->y1, 0, sizeof t->y1);
	memset(t->y2, 0, sizeof t->y2);
	memset(t->settle, 0, sizeof t->settle);
	t->ms = t->blk = t->gr = 0.0f;
	t->blk_n = 0;
	t->g = 1.0f;
	t->g_step = 0.0f;
	t->lim_env = 0.0f;
}

/* Bypassed, at `rate`, for samples whose full scale is `fs` */
static inline void tune_init(tune_state *t, int rate, float fs)
{
	memset(t, 0, sizeof *t);
	t->rate = rate > 0 ? rate : 48000;
	t->tick = t->rate / 1000 > 0 ? t->rate / 1000 : 1;
	t->fs = fs > 0.0f ? fs : 1.0f;
	t->blend_step = 1.0f / (float)(t->tick * TUNE_RAMP_MS);
	t->ms_c = 1.0f - expf(-1000.0f / ((float)TUNE_RMS_MS * (float)t->rate));
	t->lim_rel = expf(-1000.0f / ((float)TUNE_LIM_REL_MS * (float)t->rate));
	tune_defaults(&t->now);
	tune_clean(&t->now, t->rate);
	t->want = t->now;
	tune_rest(t);
	tune_derive(t);
}

/* Whether tune_run_f would change a sample */
static inline int tune_active(const tune_state *t)
{
	return t->now.on || t->blend > 0.0f;
}

/* The settings at once, with no move: for a stream that is starting, or a
 * chain that is off and so has nothing to move from */
static inline void tune_jump(tune_state *t, const tune_params *p)
{
	t->want = *p;
	tune_clean(&t->want, t->rate);
	t->now = t->want;
	t->steps = 0;
	t->blend = t->now.on ? 1.0f : 0.0f;
	tune_rest(t);
	tune_derive(t);
}

/* The settings to go to, from where they are now, over TUNE_RAMP_MS. The
 * same again changes nothing. */
static inline void tune_set(tune_state *t, const tune_params *p)
{
	tune_params w = *p;
	int b;

	tune_clean(&w, t->rate);
	if (!memcmp(&w, &t->want, sizeof w)) return;
	if (!tune_active(t)) {
		/* Off and silent: in place for when it is turned on, the crossfade
		 * from the sound as it came being the move */
		const int on = w.on;

		tune_jump(t, &w);
		t->blend = 0.0f;
		t->now.on = on;
		return;
	}
	t->want = w;
	memset(t->settle, 0, sizeof t->settle);
	/* What has no way between two values is taken at once */
	t->now.on = w.on;
	t->now.eq_on = w.eq_on;
	t->now.comp_on = w.comp_on;
	t->now.rms = w.rms;
	t->now.lim_on = w.lim_on;
	t->now.attack_ms = w.attack_ms;
	t->now.release_ms = w.release_ms;
	for (b = 0; b < TUNE_BANDS; b++) {
		tune_band *n = &t->now.band[b];
		const tune_band *k = &w.band[b];

		if (n->type == k->type) continue;
		if (tune_gainy(n->type) && k->type == TUNE_OFF) continue;   /* to 0 dB first: tune_step */
		if (n->type == TUNE_OFF) {
			t->x1[b][0] = t->x1[b][1] = t->x2[b][0] = t->x2[b][1] = 0.0f;
			t->y1[b][0] = t->y1[b][1] = t->y2[b][0] = t->y2[b][1] = 0.0f;
		}
		*n = *k;
		if (tune_gainy(k->type)) n->gain = 0.0f;                    /* from 0 dB: the same */
	}
	t->steps = TUNE_RAMP_MS;
	t->until = 0;
	tune_derive(t);
}

/* How long a band at 0 dB is kept before it is taken away, in frames. At
 * 0 dB its filter is the identity only once its last outputs are its last
 * inputs, and after a move they are not yet: the difference dies away as
 * the filter rings, e times smaller every Q / (pi f) seconds. Eight of
 * those (a 3000th of it left), half a second at most. */
static inline int tune_settle(const tune_band *k, int rate)
{
	const float s = 8.0f * k->q / (3.14159265358979f * k->freq);

	return (int)((s < 0.5f ? s : 0.5f) * (float)rate) + 1;
}

/* The next step of a move */
static inline void tune_step(tune_state *t)
{
	const float k = (float)t->steps;
	tune_params *n = &t->now;
	const tune_params *w = &t->want;
	int b;

	t->steps--;
	if (!t->steps) {
		tune_band was[TUNE_BANDS];

		memcpy(was, n->band, sizeof was);
		*n = *w;
		for (b = 0; b < TUNE_BANDS; b++) {
			if (!tune_gainy(was[b].type) || w->band[b].type != TUNE_OFF) continue;
			/* Turned off: at 0 dB now, and taken away once it has settled */
			n->band[b] = was[b];
			n->band[b].gain = 0.0f;
			t->settle[b] = tune_settle(&was[b], t->rate);
		}
		tune_derive(t);
		return;
	}
	n->pre_db += (w->pre_db - n->pre_db) / k;
	n->thresh_db += (w->thresh_db - n->thresh_db) / k;
	n->ratio += (w->ratio - n->ratio) / k;
	n->knee_db += (w->knee_db - n->knee_db) / k;
	n->makeup_db += (w->makeup_db - n->makeup_db) / k;
	n->mix += (w->mix - n->mix) / k;
	n->ceil_db += (w->ceil_db - n->ceil_db) / k;
	for (b = 0; b < TUNE_BANDS; b++) {
		tune_band *nb = &n->band[b];
		const tune_band *wb = &w->band[b];

		if (nb->type == TUNE_OFF) continue;
		if (wb->type == TUNE_OFF) {
			/* At 0 dB a step before the end, so the filter that is taken
			 * away then is the identity */
			nb->gain += (0.0f - nb->gain) / (k > 1.0f ? k - 1.0f : 1.0f);
			continue;
		}
		nb->freq *= powf(wb->freq / nb->freq, 1.0f / k);
		nb->gain += (wb->gain - nb->gain) / k;
		nb->q += (wb->q - nb->q) / k;
	}
	tune_derive(t);
}

/* One band over `n` frames of `f`, in place, its coefficients fixed (as
 * eqdsp.h's eq_band_run) */
static inline void tune_band_run(tune_state *t, int b, float *f, int n)
{
	const tune_coef c = t->c[b];
	float lx1 = t->x1[b][0], lx2 = t->x2[b][0], ly1 = t->y1[b][0], ly2 = t->y2[b][0];
	float rx1 = t->x1[b][1], rx2 = t->x2[b][1], ry1 = t->y1[b][1], ry2 = t->y2[b][1];
	int i;

	for (i = 0; i < n; i++) {
		const float l = f[i * 2], r = f[i * 2 + 1];
		const float yl = c.b0 * l + c.b1 * lx1 + c.b2 * lx2 - c.a1 * ly1 - c.a2 * ly2;
		const float yr = c.b0 * r + c.b1 * rx1 + c.b2 * rx2 - c.a1 * ry1 - c.a2 * ry2;

		lx2 = lx1; lx1 = l; ly2 = ly1; ly1 = yl;
		rx2 = rx1; rx1 = r; ry2 = ry1; ry1 = yr;
		f[i * 2] = yl;
		f[i * 2 + 1] = yr;
	}
	/* Denormals: a filter ringing down to nothing */
	if (fabsf(ly1) < 1e-15f) ly1 = 0.0f;
	if (fabsf(ly2) < 1e-15f) ly2 = 0.0f;
	if (fabsf(ry1) < 1e-15f) ry1 = 0.0f;
	if (fabsf(ry2) < 1e-15f) ry2 = 0.0f;
	t->x1[b][0] = lx1; t->x2[b][0] = lx2; t->y1[b][0] = ly1; t->y2[b][0] = ly2;
	t->x1[b][1] = rx1; t->x2[b][1] = rx2; t->y1[b][1] = ry1; t->y2[b][1] = ry2;
}

/* The gain reduction, dB (0 or more), the static curve asks for at a level
 * of `x` dB of full scale */
static inline float tune_curve(float x, float thresh, float ratio, float knee)
{
	const float over = x - thresh, slope = 1.0f - 1.0f / ratio;

	if (2.0f * over >= knee) return over > 0.0f ? slope * over : 0.0f;
	if (2.0f * over > -knee) {
		const float k = over + knee / 2.0f;

		return slope * k * k / (2.0f * knee);
	}
	return 0.0f;
}

/* The gain computer, every TUNE_BLOCK frames */
static inline void tune_comp_block(tune_state *t)
{
	const tune_params *p = &t->now;
	const float level = p->rms ? sqrtf(t->blk) : t->blk;
	const float x = level > 1e-6f ? 20.0f * log10f(level) : -120.0f;
	const float want = p->comp_on ? tune_curve(x, p->thresh_db, p->ratio, p->knee_db) : 0.0f;
	float to;

	t->gr += (want > t->gr ? t->att : t->rel) * (want - t->gr);
	if (t->gr < 1e-3f && want == 0.0f) t->gr = 0.0f;
	if (t->gr > t->m_gr) t->m_gr = t->gr;
	to = powf(10.0f, ((p->comp_on ? p->makeup_db : 0.0f) - t->gr) / 20.0f);
	t->g_step = (to - t->g) / (float)TUNE_BLOCK;
	if (!p->rms) t->blk = 0.0f;
	t->blk_n = TUNE_BLOCK;
}

/* Whether the compressor has anything to do: on, or letting go */
static inline int tune_comp_busy(const tune_state *t)
{
	return t->now.comp_on || t->gr > 0.0f || fabsf(t->g - 1.0f) > 1e-4f;
}

static inline void tune_comp_run(tune_state *t, float *f, int n)
{
	const float inv = 1.0f / t->fs, mix = t->now.mix;
	const int rms = t->now.rms;
	int i;

	for (i = 0; i < n; i++) {
		const float l = f[i * 2], r = f[i * 2 + 1];
		const float p = (fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r)) * inv;
		float k;

		t->ms += t->ms_c * (p * p - t->ms);
		if (rms) t->blk = t->ms;
		else if (p > t->blk) t->blk = p;
		if (t->blk_n <= 0) tune_comp_block(t);
		t->blk_n--;
		t->g += t->g_step;
		k = 1.0f + mix * (t->g - 1.0f);
		f[i * 2] = l * k;
		f[i * 2 + 1] = r * k;
	}
	if (t->ms < 1e-15f) t->ms = 0.0f;
	if (!t->now.comp_on && t->gr == 0.0f && fabsf(t->g - 1.0f) <= 1e-4f) {
		t->g = 1.0f;
		t->g_step = 0.0f;
	}
}

static inline void tune_lim_run(tune_state *t, float *f, int n)
{
	const float rel = t->lim_rel, ceil = t->ceil;
	float env = t->lim_env, most = 1.0f;
	int i;

	for (i = 0; i < n; i++) {
		const float l = f[i * 2], r = f[i * 2 + 1];
		const float p = fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r);

		env *= rel;                 /* never under the sample: |out| <= ceil */
		if (p > env) env = p;
		if (env > ceil) {
			const float k = ceil / env;

			f[i * 2] = l * k;
			f[i * 2 + 1] = r * k;
			if (env / ceil > most) most = env / ceil;
		}
	}
	t->lim_env = env < 1e-9f * t->fs ? 0.0f : env;
	if (most > 1.0f) {
		const float db = 20.0f * log10f(most);

		if (db > t->m_lim) t->m_lim = db;
	}
}

static inline float tune_peak(const float *f, int n)
{
	float m = 0.0f;
	int i;

	for (i = 0; i < n * 2; i++) {
		const float a = fabsf(f[i]);

		if (a > m) m = a;
	}
	return m;
}

/* `n` frames (TUNE_SEG at most), the settings holding still */
static inline void tune_seg(tune_state *t, float *f, int n)
{
	float dry[TUNE_SEG * 2];
	const float to = t->now.on ? 1.0f : 0.0f;
	float m;
	int i, b;

	m = tune_peak(f, n) / t->fs;
	if (m > t->m_in) t->m_in = m;
	memcpy(dry, f, (size_t)n * 2 * sizeof *f);
	if (t->pre != 1.0f)
		for (i = 0; i < n * 2; i++) f[i] *= t->pre;
	if (t->now.eq_on)
		for (b = 0; b < TUNE_BANDS; b++)
			if (t->now.band[b].type != TUNE_OFF) tune_band_run(t, b, f, n);
	if (tune_comp_busy(t)) tune_comp_run(t, f, n);
	if (t->now.lim_on) tune_lim_run(t, f, n);
	if (t->blend != to) {
		/* Turned on or off: a crossfade with the sound as it came */
		for (i = 0; i < n; i++) {
			if (t->blend < to) {
				t->blend += t->blend_step;
				if (t->blend > to) t->blend = to;
			} else if (t->blend > to) {
				t->blend -= t->blend_step;
				if (t->blend < to) t->blend = to;
			}
			f[i * 2] = dry[i * 2] + t->blend * (f[i * 2] - dry[i * 2]);
			f[i * 2 + 1] = dry[i * 2 + 1] + t->blend * (f[i * 2 + 1] - dry[i * 2 + 1]);
		}
	}
	m = tune_peak(f, n) / t->fs;
	if (m > t->m_out) t->m_out = m;
}

/* `frames` interleaved stereo frames of `f`, in place */
static inline void tune_run_f(tune_state *t, float *f, int frames)
{
	int at = 0;

	if (!tune_active(t)) {
		const float m = tune_peak(f, frames) / t->fs;

		if (m > t->m_in) t->m_in = m;
		if (m > t->m_out) t->m_out = m;
		return;
	}
	while (at < frames) {
		int n = frames - at < TUNE_SEG ? frames - at : TUNE_SEG;

		if (t->steps > 0) {
			if (t->until <= 0) {
				tune_step(t);
				t->until = t->tick;
			}
			if (n > t->until) n = t->until;
			t->until -= n;
		}
		tune_seg(t, f + at * 2, n);
		at += n;
		if (!t->steps) {
			int b;

			for (b = 0; b < TUNE_BANDS; b++) {
				if (t->settle[b] <= 0 || (t->settle[b] -= n) > 0) continue;
				t->now.band[b] = t->want.band[b];
			}
		}
	}
	if (!t->now.on && t->blend <= 0.0f) tune_rest(t);
}

/* ---- the file the settings come through ----------------------------------- */

/* A tool on the handheld (tools/tune's zytune) keeps the settings here, and
 * whatever runs the chain maps the file and reads it once a period. Fixed
 * size, written in place: `seq` is odd while it is written and even after,
 * so a reader that sees it odd, or sees it change, reads again the next
 * period. $ZYPEROS_EQTUNE_FILE stands for the path.
 *
 * The meters go the other way: each chain leaves its peaks here when they
 * are over what is there, and the tool, which reads them, lets them fall.
 * `beat` counts the periods played, so the tool can say whether anything is
 * running the chain at all. They are plain stores of whole words: a meter
 * that is a period late is still a meter.
 *
 * `hold` is not a setting: it is a fact about where the sound is going. A
 * speaker's tuning is for the speaker, and the codec's one device is the
 * speaker and the headphone jack both, so whoever knows where each program's
 * sound goes says here whose is not on the speaker, a bit a program
 * (TUNE_HOLD_*), and a chain whose bit is set passes the sound as it came,
 * whatever `p.on` says. The launcher keeps the bits (src/spktune.c); the
 * rig's zytune watch, which only knows the jack, sets them all. One word,
 * stored whole. */
#define TUNE_HOLD_GAMES 1u           /* Diatom's sound */
#define TUNE_HOLD_MP4   2u           /* MP4's */
#define TUNE_HOLD_MUSIC 4u           /* the launcher's menu music */
#define TUNE_HOLD_ALL   0xffffffffu  /* everyone's: headphones are in the jack */
#define TUNE_SHARE_PATH  "/run/zyperos/eqtune"
#define TUNE_SHARE_MAGIC 0x324e545aU    /* "ZTN2" */

typedef struct {
	uint32_t    magic;
	uint32_t    seq;
	tune_params p;
	uint32_t    beat;
	uint32_t    rate;
	float       in_db, out_db;       /* peaks, dB of full scale */
	float       gr_db, lim_db;       /* the compressor's and the limiter's reduction, dB */
	uint32_t    hold;                /* TUNE_HOLD_ bits: whose sound is not the speaker's */
} tune_share;

#if defined(__GNUC__) || defined(__clang__)
#define TUNE_LOAD(p)     __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define TUNE_STORE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define TUNE_FENCE()     __atomic_thread_fence(__ATOMIC_SEQ_CST)
#else
/* A compiler without them builds the checks alone, one thread */
#define TUNE_LOAD(p)     (*(p))
#define TUNE_STORE(p, v) (*(p) = (v))
#define TUNE_FENCE()     ((void)0)
#endif

/* Written as a reader expects (seq odd, the settings, seq even): for a
 * mapped file of one writer at a time */
static inline void tune_share_put(volatile tune_share *s, const tune_params *p)
{
	const uint32_t seq = TUNE_LOAD(&s->seq) & ~1u;

	TUNE_STORE(&s->seq, seq + 1);
	TUNE_FENCE();
	memcpy((void *)&s->p, p, sizeof *p);
	TUNE_FENCE();
	TUNE_STORE(&s->seq, seq + 2);
}

/* The settings into `p` when they are whole and not the ones `*seen` names:
 * 1 then, with `*seen` the count taken; else 0 and `p` untouched. A reader
 * starts with `*seen` odd (1), which no whole file has. */
static inline int tune_share_read(const volatile tune_share *s, uint32_t *seen, tune_params *p)
{
	tune_params got;
	uint32_t a, z;

	if (!s || s->magic != TUNE_SHARE_MAGIC) return 0;
	a = TUNE_LOAD(&s->seq);
	if ((a & 1) || a == *seen) return 0;
	memcpy(&got, (const void *)&s->p, sizeof got);
	TUNE_FENCE();
	z = TUNE_LOAD(&s->seq);
	if (z != a) return 0;
	*seen = a;
	*p = got;
	return 1;
}

/* tune_share_read with the hold applied: the settings when they or the hold
 * are new, `on` cleared while a bit of `mask` (the reader's TUNE_HOLD_) is
 * held. A reader starts with `*seen` odd and `*held` neither 0 nor 1 (2). A
 * hold that changes has the settings read again, so letting go brings the
 * tuning back without anything being written. */
static inline int tune_share_take(const volatile tune_share *s, uint32_t *seen, uint32_t *held,
                                  uint32_t mask, tune_params *p)
{
	uint32_t h;

	if (!s || s->magic != TUNE_SHARE_MAGIC) return 0;
	h = (TUNE_LOAD(&s->hold) & mask) != 0;
	if (h != *held) *seen = 1;
	if (!tune_share_read(s, seen, p)) return 0;
	*held = h;
	if (h) p->on = 0;
	return 1;
}

static inline float tune_db(float lin)
{
	return lin > 1e-6f ? 20.0f * log10f(lin) : -120.0f;
}

/* A period's meters left in the file, and the chain's own cleared */
static inline void tune_share_meter(volatile tune_share *s, tune_state *t)
{
	const float in = tune_db(t->m_in), out = tune_db(t->m_out);

	if (in > s->in_db) s->in_db = in;
	if (out > s->out_db) s->out_db = out;
	if (t->m_gr > s->gr_db) s->gr_db = t->m_gr;
	if (t->m_lim > s->lim_db) s->lim_db = t->m_lim;
	s->rate = (uint32_t)t->rate;
	s->beat = s->beat + 1;
	t->m_in = t->m_out = t->m_gr = t->m_lim = 0.0f;
}

#endif
