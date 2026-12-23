/* SPDX-License-Identifier: GPL-3.0-only */
/* The tuning chain's arithmetic (src/eqtune.h), measured on test tones:
 *
 *     cc -O2 -Wall -Wextra -o eqtune-check tools/eqtune-check.c -lm && ./eqtune-check
 *
 * Off touches nothing. Each kind of band does to a tone what its curve
 * says: a peak lifts its own tone by its gain and leaves one two octaves
 * away, a high-pass takes two octaves under it down 24 dB, a notch takes its
 * tone away. The compressor holds a steady tone where its threshold and
 * ratio put it, by its peak and by its RMS, and the knee joins the two
 * lines. The limiter lets no sample past its ceiling. A band turned on
 * under a playing tone, and the whole chain turned on and off, move with no
 * jump bigger than the tone's own, and a band turned off again leaves the
 * samples as they came, to the bit. The file reads back what was put, takes
 * nothing half written and nothing twice; numbers that are none are held.
 * And what it costs: a second of 48 kHz stereo through eight bands, the
 * compressor and the limiter, against the second it lasts.
 *
 * Then a program that plays (src/eqtune_follow.h), on a file of the check's
 * own: with no file nothing is followed, a file just made is bypassed, the
 * settings put are heard, a hold of another program's leaves them, its own
 * hold gives the sound back as it came to the sample, and letting go brings
 * the tuning back. Not on Windows, which has no mmap.
 *
 * And each profile named on the command line (make check-eqtune names
 * res/speaker's) is one the launcher would take.
 *
 * Plain C and libm, so any compiler builds it (eqtune.h's atomics have a
 * stand-in for one that has none). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/eqtune.h"
#include "../src/eqtune_profile.h"
#ifndef _WIN32
#include "../src/eqtune_follow.h"
#endif

#define RATE 48000
#define SEC  (RATE * 2)

static int fails;
static float in[SEC], out[SEC];

static void report(int ok, const char *name, double got)
{
	printf("  %s %s (%.3f)\n", ok ? "PASS" : "FAIL", name, got);
	if (!ok) fails++;
}

static double db(double v) { return v > 1e-9 ? 20.0 * log10(v) : -180.0; }

/* A second of a sine at `hz`, its peak at `level` dB of full scale */
static void tone(double hz, double level)
{
	const double a = pow(10.0, level / 20.0);
	int i;

	for (i = 0; i < RATE; i++) in[i * 2] = in[i * 2 + 1] = (float)(a * sin(2.0 * 3.14159265358979 * hz * i / RATE));
}

/* `in` through `t` into `out`, a period of 512 frames at a time, from frame
 * `from` to `to` */
static void play(tune_state *t, int from, int to)
{
	int at;

	memcpy(out + from * 2, in + from * 2, (size_t)(to - from) * 2 * sizeof *in);
	for (at = from; at < to; at += 512) tune_run_f(t, out + at * 2, to - at < 512 ? to - at : 512);
}

static double peak(const float *f, int from, int to)
{
	double m = 0;
	int i;

	for (i = from * 2; i < to * 2; i++)
		if (fabs(f[i]) > m) m = fabs(f[i]);
	return m;
}

/* The left channel's RMS: a level that does not depend on where a tone's
 * few samples a wave happen to fall, as a peak near half the rate does */
static double rms(const float *f, int from, int to)
{
	double m = 0;
	int i;

	for (i = from; i < to; i++) m += (double)f[i * 2] * f[i * 2];
	return sqrt(m / (to - from));
}

/* The biggest step between two samples of the left channel */
static double jump(const float *f, int from, int to)
{
	double m = 0;
	int i;

	for (i = from + 1; i < to; i++)
		if (fabs(f[i * 2] - f[(i - 1) * 2]) > m) m = fabs(f[i * 2] - f[(i - 1) * 2]);
	return m;
}

/* On, flat, nothing but what a check turns on */
static void plain(tune_params *p)
{
	tune_defaults(p);
	p->on = 1;
	p->lim_on = 0;
}

/* What one band does to a tone at `hz`, dB, once it has settled */
static double band_gain(int type, float freq, float gain, float q, double hz)
{
	tune_state t;
	tune_params p;

	plain(&p);
	p.band[0].type = type;
	p.band[0].freq = freq;
	p.band[0].gain = gain;
	p.band[0].q = q;
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(hz, -12.0);
	play(&t, 0, RATE);
	return db(rms(out, RATE / 2, RATE)) - db(rms(in, RATE / 2, RATE));
}

/* A steady tone's level out of the compressor, dB of full scale */
static double comp_out(int rms, double level)
{
	tune_state t;
	tune_params p;

	plain(&p);
	p.comp_on = 1;
	p.thresh_db = -18.0f;
	p.ratio = 3.0f;
	p.knee_db = 0.0f;
	p.rms = rms;
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(1000.0, level);
	play(&t, 0, RATE);
	return db(peak(out, RATE / 2, RATE));
}

#ifndef _WIN32
/* A program that plays: 100 ms chunks of a 440 Hz tone, 16 bits */
#define FOLLOW_N 4800
static int16_t f_was[FOLLOW_N * 2], f_pcm[FOLLOW_N * 2];

static double peak16(const int16_t *s, int from, int to)
{
	int i, m = 0;

	for (i = from * 2; i < to * 2; i++) {
		const int v = s[i] < 0 ? -s[i] : s[i];

		if (v > m) m = v;
	}
	return (double)m;
}

/* A chunk of the tone through the follow, as a program's loop does it */
static void follow_chunk(tune_follow *f)
{
	memcpy(f_pcm, f_was, sizeof f_pcm);
	if (tune_follow_ready(f)) tune_follow_s16(f, f_pcm, FOLLOW_N);
}

static double follow_gain(void)
{
	return db(peak16(f_pcm, FOLLOW_N / 2, FOLLOW_N) / peak16(f_was, FOLLOW_N / 2, FOLLOW_N));
}

static void follow_checks(void)
{
	static tune_follow f;
	char path[64];
	volatile tune_share *s;
	tune_params p;
	int i, rw = 0;

	/* A name of the check's own, and no file there yet */
	snprintf(path, sizeof path, "/tmp/eqtune-check-%ld", (long)getpid());
	remove(path);
	setenv("ZYPEROS_EQTUNE_FILE", path, 1);
	for (i = 0; i < FOLLOW_N; i++)
		f_was[i * 2] = f_was[i * 2 + 1] = (int16_t)lrint(8000.0 * sin(2.0 * 3.14159265358979323846 * 440.0 * i / RATE));

	tune_follow_open(&f, RATE, TUNE_HOLD_GAMES);
	report(!tune_follow_ready(&f), "no file: nothing is followed", 0);
	s = tune_share_map(1, &rw);
	report(s != NULL && rw, "the one that writes the settings makes the file", 0);
	if (!s) return;
	tune_follow_open(&f, RATE, TUNE_HOLD_GAMES);
	report(!tune_follow_ready(&f), "a file just made is bypassed", 0);

	plain(&p);
	p.eq_on = 0;
	p.comp_on = 0;
	p.pre_db = -6.0f;
	tune_share_put(s, &p);
	report(tune_follow_ready(&f), "settings put are taken at the next chunk", 0);
	follow_chunk(&f);
	report(fabs(follow_gain() + 6.0) < 0.05, "and heard: a -6 dB trim is 6 dB down, 16 bits in and out", follow_gain());
	report(s->out_db < -10.0f && s->out_db > -14.0f, "and the meters are left in the file", s->out_db);

	TUNE_STORE(&s->hold, TUNE_HOLD_MP4);
	follow_chunk(&f);
	report(fabs(follow_gain() + 6.0) < 0.05, "another program's hold leaves it", follow_gain());

	TUNE_STORE(&s->hold, TUNE_HOLD_GAMES | TUNE_HOLD_MP4);
	follow_chunk(&f);    /* the 20 ms out */
	follow_chunk(&f);
	report(!memcmp(f_pcm, f_was, sizeof f_pcm), "its own hold gives the sound back as it came, to the sample", 0);

	TUNE_STORE(&s->hold, TUNE_HOLD_MP4);
	follow_chunk(&f);    /* the 20 ms in */
	follow_chunk(&f);
	report(fabs(follow_gain() + 6.0) < 0.05, "and letting go brings the tuning back", follow_gain());

	p.on = 0;
	tune_share_put(s, &p);
	follow_chunk(&f);
	follow_chunk(&f);
	report(!memcmp(f_pcm, f_was, sizeof f_pcm), "turned off, the sound is as it came, to the sample", 0);

	tune_follow_close(&f);
	munmap((void *)s, sizeof(tune_share));
	remove(path);
}
#endif

/* A profile file: one the launcher would take (src/spktune.c reads it the
 * same way) */
static void profile_file(const char *path)
{
	static char text[TUNE_PROFILE_MAX];
	char name[TUNE_PROFILE_NAME], why[96], said[256];
	tune_params p;
	FILE *f = fopen(path, "rb");
	size_t n;
	int line;

	if (!f) {
		snprintf(said, sizeof said, "%s can be read", path);
		report(0, said, 0);
		return;
	}
	n = fread(text, 1, sizeof text, f);
	fclose(f);
	snprintf(said, sizeof said, "%s is no longer than a profile is", path);
	report(n < sizeof text, said, (double)n);
	if (n >= sizeof text) return;
	text[n] = '\0';
	why[0] = '\0';
	name[0] = '\0';
	line = tune_profile_parse(text, &p, name, why, sizeof why);
	snprintf(said, sizeof said, "%s is a profile%s%s", path, line ? ": " : "", line ? why : "");
	report(line == 0, said, line);
	snprintf(said, sizeof said, "%s has a name (%s)", path, name);
	report(line == 0 && name[0] != '\0', said, 0);
}

int main(int argc, char **argv)
{
	tune_state t;
	tune_params p, q;
	double g, own;
	clock_t c0;
	int i;

	printf("eqtune-check\n");

	/* Off */
	tune_init(&t, RATE, 1.0f);
	tone(440.0, -3.0);
	play(&t, 0, RATE);
	report(!memcmp(in, out, sizeof in), "off touches nothing", 0);
	tune_defaults(&p);
	p.band[0].type = TUNE_PEAK;
	p.band[0].gain = 12.0f;
	p.comp_on = 1;
	tune_set(&t, &p);
	play(&t, 0, RATE);
	report(!memcmp(in, out, sizeof in), "off with settings waiting touches nothing", 0);

	/* The bands */
	g = band_gain(TUNE_PEAK, 1000, 6, 1, 1000);
	report(fabs(g - 6.0) < 0.2, "a +6 dB peak lifts its own tone 6 dB", g);
	g = band_gain(TUNE_PEAK, 1000, 6, 1, 4000);
	report(fabs(g) < 1.0, "and leaves a tone two octaves over within 1 dB", g);
	g = band_gain(TUNE_PEAK, 1000, -12, 4, 1000);
	report(fabs(g + 12.0) < 0.2, "a -12 dB peak takes its own tone down 12 dB", g);
	g = band_gain(TUNE_LOSHELF, 200, 6, 0.707f, 40);
	report(fabs(g - 6.0) < 0.5, "a +6 dB low shelf lifts a tone well under it 6 dB", g);
	g = band_gain(TUNE_HISHELF, 4000, -6, 0.707f, 16000);
	report(fabs(g + 6.0) < 0.5, "a -6 dB high shelf takes a tone well over it down 6 dB", g);
	g = band_gain(TUNE_HIPASS, 200, 0, 0.707f, 50);
	report(fabs(g + 24.0) < 1.0, "a high-pass takes two octaves under it down 24 dB", g);
	g = band_gain(TUNE_HIPASS, 200, 0, 0.707f, 2000);
	report(fabs(g) < 0.3, "and leaves a tone a decade over it", g);
	/* 24.5, not 24: this near half the rate the filter's own frequencies
	 * are closer together than a ruler's (the bilinear transform's warp) */
	g = band_gain(TUNE_LOPASS, 1000, 0, 0.707f, 4000);
	report(fabs(g + 24.5) < 0.5, "a low-pass takes two octaves over it down 24 dB", g);
	g = band_gain(TUNE_NOTCH, 1000, 0, 5, 1000);
	report(g < -40.0, "a notch takes its tone away", g);

	/* The compressor: -6 dB in, threshold -18, 3:1, so 8 dB of reduction by
	 * the peak (-14 out) and, the RMS of a sine 3 dB under its peak, 6 by
	 * the RMS (-12 out) */
	g = comp_out(0, -6.0);
	report(fabs(g + 14.0) < 1.0, "3:1 over -18 holds a -6 dB tone at -14 by its peak", g);
	g = comp_out(1, -6.0);
	report(fabs(g + 12.0) < 0.7, "and at -12 by its RMS", g);
	g = comp_out(0, -24.0);
	report(fabs(g + 24.0) < 0.1, "a tone under the threshold is left", g);
	g = tune_curve(-18.0f - 3.0f, -18.0f, 3.0f, 6.0f);
	report(fabs(g) < 1e-6, "the knee starts at no reduction", g);
	g = tune_curve(-18.0f + 3.0f, -18.0f, 3.0f, 6.0f);
	report(fabs(g - 2.0) < 1e-5, "and ends on the ratio's line", g);
	plain(&p);
	p.comp_on = 1;
	p.thresh_db = -30.0f;
	p.ratio = 4.0f;
	p.makeup_db = 9.0f;
	p.mix = 0.0f;
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(1000.0, -6.0);
	play(&t, 0, RATE);
	report(fabs(db(peak(out, RATE / 2, RATE)) + 6.0) < 0.01, "at mix 0 the compressor is not heard", db(peak(out, RATE / 2, RATE)));

	/* The limiter */
	plain(&p);
	p.lim_on = 1;
	p.pre_db = 12.0f;
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(220.0, 0.0);
	play(&t, 0, RATE);
	g = db(peak(out, 0, RATE));
	report(g <= -1.0 + 1e-4, "no sample passes the ceiling, 12 dB over it going in", g);
	report(t.m_lim > 12.0f && t.m_in > 0.99f, "and the meters say so", t.m_lim);

	/* A band turned on under a tone, and off again */
	plain(&p);
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(100.0, -18.0);
	play(&t, 0, RATE / 4);
	q = p;
	q.band[2].type = TUNE_PEAK;
	q.band[2].freq = 100.0f;
	q.band[2].gain = 12.0f;
	tune_set(&t, &q);
	play(&t, RATE / 4, RATE / 2);
	own = jump(out, RATE / 2 - 4800, RATE / 2);
	g = jump(out, RATE / 4 - 8, RATE / 4 + 4800);
	report(g <= own * 1.05, "a +12 dB band turned on moves with no jump over the tone's own", g / own);
	report(fabs(db(peak(out, RATE / 2 - 4800, RATE / 2)) + 6.0) < 0.3, "and is there, 12 dB up", db(peak(out, RATE / 2 - 4800, RATE / 2)));
	tune_set(&t, &p);
	play(&t, RATE / 2, RATE);
	g = jump(out, RATE / 2 - 8, RATE / 2 + 4800);
	report(g <= own * 1.05, "turned off again, the same", g / own);
	report(!memcmp(in + (RATE - 4800) * 2, out + (RATE - 4800) * 2, 4800 * 2 * sizeof *in),
	       "and then the samples are as they came, to the bit", 0);

	/* The whole chain turned on and off: a crossfade */
	q.on = 0;
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &q);
	play(&t, 0, RATE / 4);
	q.on = 1;
	tune_set(&t, &q);
	play(&t, RATE / 4, RATE / 2);
	g = jump(out, RATE / 4 - 8, RATE / 4 + 4800);
	report(g <= own * 1.05, "the chain turned on is a crossfade, no jump", g / own);
	q.on = 0;
	tune_set(&t, &q);
	play(&t, RATE / 2, RATE);
	g = jump(out, RATE / 2 - 8, RATE / 2 + 4800);
	report(g <= own * 1.05, "and turned off", g / own);
	report(!memcmp(in + (RATE - 4800) * 2, out + (RATE - 4800) * 2, 4800 * 2 * sizeof *in),
	       "after which nothing is touched", 0);

	/* The file */
	{
		static tune_share s;
		uint32_t seen = 1;
		double n[TUNE_NUMS];

		s.magic = TUNE_SHARE_MAGIC;
		plain(&p);
		p.band[5].type = TUNE_NOTCH;
		p.band[5].freq = 3150.0f;
		p.thresh_db = -22.5f;
		tune_share_put(&s, &p);
		memset(&q, 0, sizeof q);
		report(tune_share_read(&s, &seen, &q) && !memcmp(&p, &q, sizeof p), "the file reads back what was put", 0);
		report(!tune_share_read(&s, &seen, &q), "and gives nothing twice", 0);
		s.seq |= 1;
		seen = 1;
		report(!tune_share_read(&s, &seen, &q), "nor anything half written", 0);
		s.magic = 0;
		s.seq = 2;
		report(!tune_share_read(&s, &seen, &q), "nor a file that is not one", 0);
		tune_to_nums(&p, n);
		memset(&q, 0, sizeof q);
		tune_from_nums(&q, n);
		report(!memcmp(&p, &q, sizeof p), "the settings go through their numbers whole", 0);
		p.ratio = (float)sqrt(-1.0);
		p.band[1].freq = 1e9f;
		p.band[1].type = 99;
		p.ceil_db = 40.0f;
		tune_clean(&p, RATE);
		report(p.ratio == 1.0f && p.band[1].freq <= 20000.0f && p.band[1].type == TUNE_OFF && p.ceil_db == 0.0f,
		       "numbers that are none, or out of range, are held", p.band[1].freq);
	}

	/* A profile's text: out and back the same, and a wrong file named by its
	 * line and never half taken */
	{
		static const char good[] =
			"# a speaker\n"
			"profile 1\n"
			"name A Handheld  \n"
			"trim -11   # headroom for the boosts\n"
			"band loshelf 91 -18 1\n"
			"band peak 218 12.5 0.63\n"
			"comp on\n"
			"threshold -27.5\n"
			"detector rms\n"
			"ceiling -0.5\n";
		char text[TUNE_PROFILE_MAX], why[160], name[TUNE_PROFILE_NAME];
		tune_params a, b;
		int line;

		line = tune_profile_parse(good, &a, name, why, sizeof why);
		report(line == 0 && a.on == 1 && a.pre_db == -11.0f && a.band[0].type == TUNE_LOSHELF &&
		       a.band[1].type == TUNE_PEAK && a.band[1].q == 0.63f && a.band[2].type == TUNE_OFF &&
		       a.comp_on == 1 && a.rms == 1 && a.thresh_db == -27.5f && a.ceil_db == -0.5f &&
		       a.ratio == 3.0f && a.lim_on == 1 && !strcmp(name, "A Handheld"),
		       "a profile's text is its settings, the rest the defaults'", line);
		report(tune_profile_print(&a, name, text, sizeof text) > 0 &&
		       tune_profile_parse(text, &b, name, why, sizeof why) == 0 && !memcmp(&a, &b, sizeof a),
		       "a profile printed and read again is the same settings", 0);
		b = a;
		b.pre_db = 3.0f;
		line = tune_profile_parse("profile 1\ntrim 2\nratio 40\n", &b, name, why, sizeof why);
		report(line == 3 && b.pre_db == 3.0f, "a number out of range is its line's error, nothing taken", line);
		line = tune_profile_parse("profile 1\nloudness 3\n", &b, name, why, sizeof why);
		report(line == 2, "a word that is no setting is an error", line);
		line = tune_profile_parse("trim 2\n", &b, name, why, sizeof why);
		report(line == 1, "a file that does not start as a profile is none", line);
		line = tune_profile_parse("profile 1\nband peak 100 1 1\nband peak 100 1 1\nband peak 100 1 1\n"
		                          "band peak 100 1 1\nband peak 100 1 1\nband peak 100 1 1\nband peak 100 1 1\n"
		                          "band peak 100 1 1\nband peak 100 1 1\n", &b, name, why, sizeof why);
		report(line == 10, "a ninth band is an error", line);
		report(tune_profile_print(&a, "x", text, 40) == 0, "a profile that does not fit is not half written", 0);
	}

	/* The hold: headphones in, the sound as it came whatever the settings
	 * say, and the tuning back when they are out, with nothing written */
	{
		static tune_share sh;
		uint32_t seen = 1, held = 2;

		memset(&sh, 0, sizeof sh);
		plain(&p);
		p.pre_db = -6.0f;
		tune_share_put(&sh, &p);
		sh.magic = TUNE_SHARE_MAGIC;
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 1 && q.on == 1 && held == 0,
		       "the settings are taken as they are with no hold", q.on);
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 0, "and not taken twice", 0);
		sh.hold = TUNE_HOLD_GAMES;
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 1 && q.on == 0 && q.pre_db == -6.0f && held == 1,
		       "a hold turns the chain off and leaves the settings", q.on);
		sh.hold = 0;
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 1 && q.on == 1,
		       "letting go brings the tuning back", q.on);
		sh.hold = TUNE_HOLD_MP4;
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 0,
		       "another program's hold is not this one's", 0);
		sh.hold = TUNE_HOLD_ALL;
		report(tune_share_take(&sh, &seen, &held, TUNE_HOLD_GAMES, &q) == 1 && q.on == 0,
		       "everyone's hold is", q.on);
	}

	/* What it costs: eight bands, the compressor and the limiter */
	plain(&p);
	p.lim_on = 1;
	p.comp_on = 1;
	for (i = 0; i < TUNE_BANDS; i++) {
		p.band[i].type = TUNE_PEAK;
		p.band[i].gain = i & 1 ? 3.0f : -3.0f;
	}
	tune_init(&t, RATE, 1.0f);
	tune_jump(&t, &p);
	tone(440.0, -6.0);
	c0 = clock();
	for (i = 0; i < 50; i++) play(&t, 0, RATE);
	g = (double)(clock() - c0) / CLOCKS_PER_SEC / 50.0 * 1000.0;
	printf("  cost: %.3f ms for a second of sound, %.3f%% of one core here\n", g, g / 10.0);
	report(g < 50.0, "under a twentieth of the time it plays", g);

#ifndef _WIN32
	follow_checks();
#endif
	for (i = 1; i < argc; i++) profile_file(argv[i]);

	printf(fails ? "eqtune-check: %d FAILED\n" : "eqtune-check: all passed\n", fails);
	return fails ? 1 : 0;
}
