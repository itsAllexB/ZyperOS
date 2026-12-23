/* SPDX-License-Identifier: GPL-3.0-only */
/* The joypad a port reads, a copy of it: see pkcopy.h. */
#include "pkcopy.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../src/portpad.h"

#ifdef __linux__
#include <linux/input.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#endif

/* The kernel's struct input_event as uinput reads it, written out (as
 * tools/pkvpad.c's), so the plain parts build on a computer */
typedef struct {
	struct timeval time;
	uint16_t       type, code;
	int32_t        value;
} pkcopy_event;

/* The kernel's event types a pad sends (linux/input-event-codes.h) */
enum { PK_EV_SYN = 0, PK_EV_KEY = 1, PK_EV_REL = 2, PK_EV_ABS = 3, PK_EV_MSC = 4, PK_EV_SW = 5 };
#define PK_SYN_DROPPED 3

bool pkcopy_passes(uint16_t type, uint16_t code)
{
	switch (type) {
	case PK_EV_SYN: return code != PK_SYN_DROPPED;
	case PK_EV_KEY: case PK_EV_REL: case PK_EV_ABS: case PK_EV_MSC: case PK_EV_SW: return true;
	default: return false;
	}
}

bool pkcopy_put(const pkcopy *c, uint16_t type, uint16_t code, int32_t value)
{
	pkcopy_event e;

	if (!c || c->fd < 0 || !pkcopy_passes(type, code)) return false;
	memset(&e, 0, sizeof e);
	e.type = type;
	e.code = code;
	e.value = value;
	return write(c->fd, &e, sizeof e) == (ssize_t)sizeof e;
}

bool pkcopy_line(char *out, size_t n, const char *real_event, const char *copy_event,
                 const char *real_js, const char *copy_js)
{
	int r;

	if (!n) return false;
	out[0] = '\0';
	if (!real_event || !copy_event || !real_event[0] || !copy_event[0]) return true;
	if (real_js && copy_js && real_js[0] && copy_js[0])
		r = snprintf(out, n, "%s=%s %s=%s", real_event, copy_event, real_js, copy_js);
	else
		r = snprintf(out, n, "%s=%s", real_event, copy_event);
	if (r < 0 || (size_t)r >= n) {
		out[0] = '\0';
		return false;
	}
	return true;
}

/* The jsN in a sysfs folder of an input device, into `js` as /dev/input/jsN */
static void js_in(const char *dir, char *js, size_t n)
{
	DIR *d = opendir(dir);
	struct dirent *e;

	if (n) js[0] = '\0';
	if (!d) return;
	while ((e = readdir(d)))
		if (!strncmp(e->d_name, "js", 2)) snprintf(js, n, "/dev/input/%.40s", e->d_name);
	closedir(d);
}

void pkcopy_js_of(const char *event, char *js, size_t n)
{
	const char *name = event ? strrchr(event, '/') : NULL;
	char dir[160];

	if (n) js[0] = '\0';
	if (!name) return;
	snprintf(dir, sizeof dir, "/sys/class/input/%.64s/device", name + 1);
	js_in(dir, js, n);
}

#ifdef __linux__
#define NLONGS(x) (((x) + 8 * sizeof(long) - 1) / (8 * sizeof(long)))
#define HAS(b, c) (((b)[(c) / (8 * sizeof(long))] >> ((c) % (8 * sizeof(long)))) & 1)

/* Each bit `real` reports for event type `ev`, set on the copy with `set` */
static bool bits(int real, int fd, int ev, int max, unsigned long set)
{
	unsigned long b[NLONGS(KEY_MAX + 1)];
	int k;

	memset(b, 0, sizeof b);
	if (ioctl(real, EVIOCGBIT(ev, sizeof b), b) < 0) return false;
	for (k = 0; k <= max; k++)
		if (HAS(b, k) && ioctl(fd, set, k) < 0) return false;
	return true;
}
#endif

bool pkcopy_ff_safe(const char *release, bool sign)
{
	int major = 0, minor = 0;

	if (sign) return true;
	if (!release || sscanf(release, "%d.%d", &major, &minor) != 2) return false;
	return major > 4 || (major == 4 && minor >= 14);
}

uint16_t pkcopy_share(uint16_t strength, int pct, uint16_t gain)
{
	if (pct <= 0) return 0;
	if (pct > 100) pct = 100;
	return (uint16_t)(((uint64_t)strength * (unsigned)pct * gain + 50u * 0xFFFFu) / (100u * 0xFFFFu));
}

bool pkcopy_open(pkcopy *c, int real, const char *name, const char *uinput, const char *ff_node,
                 const pkmotor_line *line, int pct)
{
	memset(c, 0, sizeof *c);
	c->fd = c->ff = -1;
	c->pct = pct;
	c->gain = 0xFFFF;
	pkmotor_init(&c->line, NULL);
	for (int k = 0; k < PKCOPY_EFFECTS; k++) c->real_id[k] = -1;
#ifdef __linux__
	unsigned long ev[NLONGS(EV_MAX + 1)], props[NLONGS(INPUT_PROP_MAX + 1)];
	struct uinput_setup us;
	struct input_id id;
	char sys[64] = "", dir[160];
	const char *step = "open";
	int effects = 0, k;
	DIR *d;
	struct dirent *e;

	_Static_assert(sizeof(pkcopy_event) == sizeof(struct input_event), "pkcopy_event is input_event");
	if ((c->fd = open(uinput, O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) goto fail;
	memset(&us, 0, sizeof us);
	memset(ev, 0, sizeof ev);
	memset(props, 0, sizeof props);
	step = "the joypad's name and ids";
	if (ioctl(real, EVIOCGNAME(sizeof us.name), us.name) < 0 || ioctl(real, EVIOCGID, &id) < 0 ||
	    ioctl(real, EVIOCGBIT(0, sizeof ev), ev) < 0)
		goto fail;
	us.id = id;
	step = "its buttons and axes";
	if (HAS(ev, EV_KEY) && (ioctl(c->fd, UI_SET_EVBIT, EV_KEY) < 0 ||
	                        !bits(real, c->fd, EV_KEY, KEY_MAX, UI_SET_KEYBIT)))
		goto fail;
	if (HAS(ev, EV_REL) && (ioctl(c->fd, UI_SET_EVBIT, EV_REL) < 0 ||
	                        !bits(real, c->fd, EV_REL, REL_MAX, UI_SET_RELBIT)))
		goto fail;
	if (HAS(ev, EV_MSC) && (ioctl(c->fd, UI_SET_EVBIT, EV_MSC) < 0 ||
	                        !bits(real, c->fd, EV_MSC, MSC_MAX, UI_SET_MSCBIT)))
		goto fail;
	if (HAS(ev, EV_SW) && (ioctl(c->fd, UI_SET_EVBIT, EV_SW) < 0 ||
	                       !bits(real, c->fd, EV_SW, SW_MAX, UI_SET_SWBIT)))
		goto fail;
	/* The motor: on a file of its own, which may write, and whose effects
	 * the kernel stops and erases when it is closed, however portkeys ends */
	step = "its force feedback";
	if ((ff_node && ff_node[0]) || line) {
		struct utsname un;

		if (uname(&un) != 0) un.release[0] = '\0';
		if (!pkcopy_ff_safe(un.release, access(PKCOPY_SIGN, F_OK) == 0)) {
			fprintf(stderr, "portkeys: no rumble for the port: Linux %s cannot take such a pad away\n", un.release);
			ff_node = "";
			line = NULL;
		}
	}
	if (ff_node && ff_node[0] &&
	    ((c->ff = open(ff_node, O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0 ||
	     ioctl(c->ff, EVIOCGEFFECTS, &effects) < 0 || effects <= 0)) {
		/* A copy with no rumble, rather than no copy */
		fprintf(stderr, "portkeys: no rumble for the port (%s: %s)\n", ff_node, strerror(errno));
		if (c->ff >= 0) close(c->ff);
		c->ff = -1;
	} else if (c->ff >= 0) {
		if (ioctl(c->fd, UI_SET_EVBIT, EV_FF) < 0 || !bits(c->ff, c->fd, EV_FF, FF_MAX, UI_SET_FFBIT))
			goto fail;
		us.ff_effects_max = (uint32_t)(effects > PKCOPY_EFFECTS ? PKCOPY_EFFECTS : effects);
	} else if (line) {
		if (ioctl(c->fd, UI_SET_EVBIT, EV_FF) < 0 || ioctl(c->fd, UI_SET_FFBIT, FF_RUMBLE) < 0 ||
		    ioctl(c->fd, UI_SET_FFBIT, FF_GAIN) < 0)
			goto fail;
		us.ff_effects_max = PKCOPY_EFFECTS;
		pkmotor_init(&c->line, line);
	}
	step = "its properties";
	if (ioctl(real, EVIOCGPROP(sizeof props), props) >= 0)
		for (k = 0; k <= INPUT_PROP_MAX; k++)
			if (HAS(props, k) && ioctl(c->fd, UI_SET_PROPBIT, k) < 0) goto fail;
	step = "its phys";
	if (ioctl(c->fd, UI_SET_PHYS, PORTPAD_PHYS) < 0) goto fail;
	step = "the copy";
	if (ioctl(c->fd, UI_DEV_SETUP, &us) < 0) goto fail;
	if (HAS(ev, EV_ABS)) {
		unsigned long abs[NLONGS(ABS_MAX + 1)];

		step = "its axes";
		memset(abs, 0, sizeof abs);
		if (ioctl(c->fd, UI_SET_EVBIT, EV_ABS) < 0 || ioctl(real, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0)
			goto fail;
		for (k = 0; k <= ABS_MAX; k++) {
			struct uinput_abs_setup as;

			if (!HAS(abs, k)) continue;
			memset(&as, 0, sizeof as);
			as.code = (uint16_t)k;
			if (ioctl(real, EVIOCGABS(k), &as.absinfo) < 0 || ioctl(c->fd, UI_SET_ABSBIT, k) < 0 ||
			    ioctl(c->fd, UI_ABS_SETUP, &as) < 0)
				goto fail;
		}
	}
	step = "the copy";
	if (ioctl(c->fd, UI_DEV_CREATE) < 0) goto fail;
	/* Its nodes, by the name the kernel gave it: inputN, its eventM and jsK */
	if (ioctl(c->fd, UI_GET_SYSNAME(sizeof sys), sys) >= 0) {
		snprintf(dir, sizeof dir, "/sys/devices/virtual/input/%.60s", sys);
		if ((d = opendir(dir))) {
			while ((e = readdir(d)))
				if (!strncmp(e->d_name, "event", 5)) snprintf(c->node, sizeof c->node, "/dev/input/%.40s", e->d_name);
			closedir(d);
		}
		js_in(dir, c->js, sizeof c->js);
	}
	fprintf(stderr, "portkeys: the port's pad, a copy of %s (\"%s\") at %s%s%s%s%s\n", name, us.name,
	        c->node[0] ? c->node : "a node not found", c->js[0] ? " and " : "", c->js,
	        us.ff_effects_max ? ", its rumble on " : "", !us.ff_effects_max ? "" : c->ff >= 0 ? ff_node : "the motor's line");
	return true;
fail:
	fprintf(stderr, "portkeys: no copy of the joypad for the port (%s: %s)\n", step, strerror(errno));
	pkcopy_close(c);
	return false;
#else
	(void)real;
	(void)name;
	(void)uinput;
	(void)ff_node;
	(void)line;
	fprintf(stderr, "portkeys: no copy of the joypad for the port (no uinput on this system)\n");
	return false;
#endif
}

#ifdef __linux__
/* Effect `k` at the share and the gain that are on, to the motor: 0, or an
 * errno negated */
static int upload(pkcopy *c, int k)
{
	struct ff_effect fx = c->fx[k];

	if (fx.type == FF_RUMBLE) {
		fx.u.rumble.strong_magnitude = pkcopy_share(fx.u.rumble.strong_magnitude, c->pct, c->gain);
		fx.u.rumble.weak_magnitude = pkcopy_share(fx.u.rumble.weak_magnitude, c->pct, c->gain);
	} else if (fx.type == FF_PERIODIC) {
		const int16_t m = fx.u.periodic.magnitude;
		const uint16_t v = pkcopy_share((uint16_t)(m < 0 ? -(m + 1) : m), c->pct, c->gain);

		fx.u.periodic.magnitude = (int16_t)(m < 0 ? -(int)v : (int)v);
	}
	if (c->ff >= 0) {
		/* The motor's own id for an effect uploaded before, a new one for
		 * the first */
		fx.id = c->real_id[k];
		if (ioctl(c->ff, EVIOCSFF, &fx) < 0) return -errno;
		c->real_id[k] = fx.id;
		return 0;
	}
	if (fx.type != FF_RUMBLE) return -EINVAL;
	pkmotor_order(&c->line, &(pkm_order){ .op = PKM_UPLOAD, .slot = (uint8_t)k,
	                                      .strong = fx.u.rumble.strong_magnitude,
	                                      .weak = fx.u.rumble.weak_magnitude,
	                                      .length = fx.replay.length, .delay = fx.replay.delay });
	return 0;
}

static int64_t now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Whether effect `k` still plays: neither stopped nor at its own end */
static bool playing(const pkcopy *c, int k)
{
	return c->count[k] > 0 && (c->until[k] < 0 || now_ms() < c->until[k]);
}

/* Effect `k` played `count` times, or stopped: no play at Rumble Off */
static void play(pkcopy *c, int k, int32_t count)
{
	if (count < 0 || c->pct <= 0) count = 0;
	c->count[k] = count;
	c->until[k] = c->fx[k].replay.length
	              ? now_ms() + (int64_t)count * (c->fx[k].replay.length + c->fx[k].replay.delay) : -1;
	if (c->ff >= 0) {
		struct input_event e;

		if (c->real_id[k] < 0) return;
		memset(&e, 0, sizeof e);
		e.type = EV_FF;
		e.code = (uint16_t)c->real_id[k];
		e.value = count;
		if (write(c->ff, &e, sizeof e) != (ssize_t)sizeof e)
			fprintf(stderr, "portkeys: the port's rumble not played: %s\n", strerror(errno));
		return;
	}
	/* The first rumble starts the line's helper, which knows no effect yet */
	if (count > 0 && pkmotor_starts(&c->line))
		for (int i = 0; i < PKCOPY_EFFECTS; i++)
			if (c->have[i]) upload(c, i);
	pkmotor_order(&c->line, &(pkm_order){ .op = PKM_PLAY, .slot = (uint8_t)k, .count = count });
}

/* Effect `k` uploaded, over itself playing perhaps. ff-memless takes an
 * upload over a playing effect off its list of playing ones until its next
 * timer, and a stop in that gap never reaches the motor; played again at
 * once, as SDL and diatom/port/rumble_evdev.c do, it is on the list. */
static int renew(pkcopy *c, int k)
{
	const bool on = playing(c, k);
	const int r = upload(c, k);

	if (r == 0 && on && c->ff >= 0) play(c, k, c->count[k]);
	return r;
}

/* Every effect again, at a share or a gain that changed */
static void again(pkcopy *c)
{
	for (int k = 0; k < PKCOPY_EFFECTS; k++)
		if (c->have[k]) renew(c, k);
}
#endif

void pkcopy_hush(pkcopy *c)
{
#ifdef __linux__
	for (int k = 0; k < PKCOPY_EFFECTS; k++)
		if (c->have[k] && playing(c, k)) play(c, k, 0);
#else
	(void)c;
#endif
}

void pkcopy_rumble(pkcopy *c, int pct)
{
	if (pct == c->pct) return;
	if (pct <= 0) pkcopy_hush(c);
	c->pct = pct;
#ifdef __linux__
	again(c);
#endif
}

void pkcopy_ff(pkcopy *c)
{
#ifdef __linux__
	struct input_event e;

	if (!c || c->fd < 0) return;
	while (read(c->fd, &e, sizeof e) == (ssize_t)sizeof e) {
		if (e.type == EV_UINPUT && e.code == UI_FF_UPLOAD) {
			struct uinput_ff_upload up;

			memset(&up, 0, sizeof up);
			up.request_id = (uint32_t)e.value;
			if (ioctl(c->fd, UI_BEGIN_FF_UPLOAD, &up) < 0) continue;
			if (up.effect.id < 0 || up.effect.id >= PKCOPY_EFFECTS) {
				up.retval = -EINVAL;
			} else {
				const int k = up.effect.id;

				c->fx[k] = up.effect;
				up.retval = renew(c, k);
				c->have[k] = up.retval == 0;
			}
			ioctl(c->fd, UI_END_FF_UPLOAD, &up);
		} else if (e.type == EV_UINPUT && e.code == UI_FF_ERASE) {
			struct uinput_ff_erase er;

			memset(&er, 0, sizeof er);
			er.request_id = (uint32_t)e.value;
			if (ioctl(c->fd, UI_BEGIN_FF_ERASE, &er) < 0) continue;
			er.retval = 0;
			if (er.effect_id < PKCOPY_EFFECTS && c->have[er.effect_id]) {
				const int k = (int)er.effect_id;

				if (c->ff < 0) pkmotor_order(&c->line, &(pkm_order){ .op = PKM_ERASE, .slot = (uint8_t)k });
				else if (c->real_id[k] >= 0 && ioctl(c->ff, EVIOCRMFF, c->real_id[k]) < 0) er.retval = -errno;
				c->real_id[k] = -1;
				c->have[k] = false;
				c->count[k] = 0;
			}
			ioctl(c->fd, UI_END_FF_ERASE, &er);
		} else if (e.type == EV_FF && e.code < PKCOPY_EFFECTS) {
			if (c->have[e.code]) play(c, e.code, e.value);
		} else if (e.type == EV_FF && e.code == FF_GAIN) {
			const uint16_t g = (uint16_t)(e.value < 0 ? 0 : e.value > 0xFFFF ? 0xFFFF : e.value);

			if (g == c->gain) continue;
			c->gain = g;
			again(c);
		}
	}
#else
	(void)c;
#endif
}

void pkcopy_close(pkcopy *c)
{
	if (!c) return;
#ifdef __linux__
	if (c->fd >= 0) ioctl(c->fd, UI_DEV_DESTROY);
#endif
	if (c->fd >= 0) close(c->fd);
	if (c->ff >= 0) close(c->ff);
	pkmotor_end(&c->line);
	c->fd = c->ff = -1;
	c->node[0] = c->js[0] = '\0';
}
