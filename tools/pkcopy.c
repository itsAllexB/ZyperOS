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

bool pkcopy_open(pkcopy *c, int real, const char *path, const char *uinput)
{
	memset(c, 0, sizeof *c);
	c->fd = c->ff = -1;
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
	if (HAS(ev, EV_FF)) {
		step = "its force feedback";
		if (ioctl(real, EVIOCGEFFECTS, &effects) < 0 || ioctl(c->fd, UI_SET_EVBIT, EV_FF) < 0 ||
		    !bits(real, c->fd, EV_FF, FF_MAX, UI_SET_FFBIT))
			goto fail;
		us.ff_effects_max = (uint32_t)(effects > PKCOPY_EFFECTS ? PKCOPY_EFFECTS : effects);
		/* Its effects go to the joypad, on a file that may write */
		c->ff = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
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
	fprintf(stderr, "portkeys: the port's pad, a copy of %s (\"%s\") at %s%s%s%s\n", path, us.name,
	        c->node[0] ? c->node : "a node not found", c->js[0] ? " and " : "", c->js,
	        us.ff_effects_max ? ", its rumble on the joypad" : "");
	return true;
fail:
	fprintf(stderr, "portkeys: no copy of the joypad for the port (%s: %s)\n", step, strerror(errno));
	pkcopy_close(c);
	return false;
#else
	(void)real;
	(void)path;
	(void)uinput;
	fprintf(stderr, "portkeys: no copy of the joypad for the port (no uinput on this system)\n");
	return false;
#endif
}

#ifdef __linux__
static int64_t now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* A play or a stop of the copy's effect `k`, on the joypad */
static void play(pkcopy *c, int k, int32_t count)
{
	struct input_event e;

	c->count[k] = count > 0 ? count : 0;
	c->until[k] = c->length[k] ? now_ms() + (int64_t)c->count[k] * c->length[k] : -1;
	memset(&e, 0, sizeof e);
	e.type = EV_FF;
	e.code = (uint16_t)c->real_id[k];
	e.value = count;
	if (write(c->ff, &e, sizeof e) != (ssize_t)sizeof e)
		fprintf(stderr, "portkeys: the port's rumble not played on the joypad: %s\n", strerror(errno));
}
#endif

void pkcopy_ff(pkcopy *c)
{
#ifdef __linux__
	struct input_event e;

	if (!c || c->fd < 0) return;
	while (read(c->fd, &e, sizeof e) == (ssize_t)sizeof e) {
		if (e.type == EV_UINPUT && e.code == UI_FF_UPLOAD) {
			struct uinput_ff_upload up;
			struct ff_effect fx;

			memset(&up, 0, sizeof up);
			up.request_id = (uint32_t)e.value;
			if (ioctl(c->fd, UI_BEGIN_FF_UPLOAD, &up) < 0) continue;
			fx = up.effect;
			if (c->ff < 0 || up.effect.id < 0 || up.effect.id >= PKCOPY_EFFECTS) {
				up.retval = -ENOSYS;
			} else {
				/* The joypad's own id for an effect uploaded before, a new
				 * one for the first */
				fx.id = c->real_id[up.effect.id];
				if (ioctl(c->ff, EVIOCSFF, &fx) < 0) {
					up.retval = -errno;
				} else {
					const int k = up.effect.id;

					c->real_id[k] = fx.id;
					up.retval = 0;
					/* Changed while it plays: played again at once. The
					 * joypad's ff-memless takes an upload over a playing
					 * effect off its list of playing ones until its next
					 * timer, and a stop in that gap never reaches the
					 * motor, which then runs on (diatom/port/
					 * rumble_evdev.c does the same) */
					c->length[k] = fx.replay.length ? fx.replay.length + fx.replay.delay : 0;
					if (c->count[k] > 0 && (c->until[k] < 0 || now_ms() < c->until[k])) play(c, k, c->count[k]);
				}
			}
			ioctl(c->fd, UI_END_FF_UPLOAD, &up);
		} else if (e.type == EV_UINPUT && e.code == UI_FF_ERASE) {
			struct uinput_ff_erase er;

			memset(&er, 0, sizeof er);
			er.request_id = (uint32_t)e.value;
			if (ioctl(c->fd, UI_BEGIN_FF_ERASE, &er) < 0) continue;
			er.retval = 0;
			if (er.effect_id < PKCOPY_EFFECTS && c->real_id[er.effect_id] >= 0) {
				if (c->ff >= 0 && ioctl(c->ff, EVIOCRMFF, c->real_id[er.effect_id]) < 0) er.retval = -errno;
				c->real_id[er.effect_id] = -1;
				c->count[er.effect_id] = 0;
			}
			ioctl(c->fd, UI_END_FF_ERASE, &er);
		} else if (e.type == EV_FF && c->ff >= 0) {
			/* A play or a stop of the copy's effect, or the gain or
			 * autocentre, which are no effect's */
			if (e.code < PKCOPY_EFFECTS) {
				if (c->real_id[e.code] >= 0) play(c, e.code, e.value);
				continue;
			}
			if (e.code != FF_GAIN && e.code != FF_AUTOCENTER) continue;
			if (write(c->ff, &e, sizeof e) != (ssize_t)sizeof e)
				fprintf(stderr, "portkeys: the port's rumble's gain not set: %s\n", strerror(errno));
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
	c->fd = c->ff = -1;
	c->node[0] = c->js[0] = '\0';
}
