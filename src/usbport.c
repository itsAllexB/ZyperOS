/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB port's policy and its hold (usbport.h) */
#include "usbport.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "device/profile.h"
#include "udcpeer.h"

static const char *g_run = "/run/usbrole";
static const char *g_bus = "/sys/bus/usb/devices";
static const char *g_role = "/sys/class/usb_role";
static const char *g_udc = "/sys/class/udc";
static bool g_held;
static bool g_hand;     /* the next let-go hands the hold on (usbport_hand_over) */

void usbport_set_dirs(const char *run_dir, const char *bus_dir, const char *role_dir,
                      const char *udc_dir)
{
	if (run_dir) g_run = run_dir;
	if (bus_dir) g_bus = bus_dir;
	if (role_dir) g_role = role_dir;
	if (udc_dir) g_udc = udc_dir;
}

static unsigned mono_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

/* The first file `name` in a folder of `dir` (the first role switch's role,
 * the first gadget controller's state), its line end off: false unreadable */
static bool first_file(const char *dir, const char *name, char *out, size_t n)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	bool got = false;

	while (d && !got && (e = readdir(d))) {
		char path[400];
		ssize_t k;
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "%s/%s/%s", dir, e->d_name, name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		k = read(fd, out, n - 1);
		close(fd);
		if (k > 0) {
			out[k] = '\0';
			out[strcspn(out, "\n")] = '\0';
			got = true;
		}
	}
	if (d) closedir(d);
	return got;
}

/* The request for process `pid`, whole: written beside and renamed, root's
 * alone as usbrole wants it (a regular file, a few bytes) */
static bool request_write(pid_t pid)
{
	char path[300], tmp[310], text[24];
	int fd, n;
	bool ok;

	snprintf(path, sizeof path, "%s/device", g_run);
	snprintf(tmp, sizeof tmp, "%s.new", path);
	n = snprintf(text, sizeof text, "%ld\n", (long)pid);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0) return false;
	ok = write(fd, text, (size_t)n) == n;
	close(fd);
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	return ok;
}

/* The role switch reads "device": usbrole took the hold, and the controller's
 * driver let its 5 V go before the device role. Waited on in small steps, a
 * few milliseconds as a rule (usbrole hears the request at once). */
static bool wait_device(unsigned ms, unsigned *took)
{
	unsigned t0 = mono_ms();
	char role[16];

	for (;;) {
		if (first_file(g_role, "role", role, sizeof role) && !strncmp(role, "device", 6)) {
			*took = mono_ms() - t0;
			return true;
		}
		if (mono_ms() - t0 >= ms) break;
		usleep(10000);
	}
	*took = mono_ms() - t0;
	return false;
}

/* Wait until the role switch leaves "host" on a host_demand port. */
static bool wait_not_host(unsigned ms, unsigned *took)
{
	unsigned t0 = mono_ms();
	char role[16];

	for (;;) {
		if (!first_file(g_role, "role", role, sizeof role) || strncmp(role, "host", 4) != 0) {
			*took = mono_ms() - t0;
			return true;
		}
		if (mono_ms() - t0 >= ms) break;
		usleep(10000);
	}
	*took = mono_ms() - t0;
	return false;
}

void usbport_hold(bool on)
{
	const usb_port *p = plat_usb_port();
	char path[300];

	if (p->host_demand) {
		char role[16];

		if (!on) return;
		if (first_file(g_role, "role", role, sizeof role) && !strncmp(role, "host", 4)) {
			char tmp[310];
			int fd;
			bool ok;
			unsigned took = 0;

			snprintf(path, sizeof path, "%s/host", g_run);
			snprintf(tmp, sizeof tmp, "%s.new", path);
			fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
			ok = fd >= 0 && write(fd, "off\n", 4) == 4;
			if (fd >= 0) close(fd);
			if (ok) ok = rename(tmp, path) == 0;
			if (!ok) unlink(tmp);
			if (!ok)
				fprintf(stderr, "usb: could not write demand host off request for File Transfer\n");
			else if (wait_not_host(USBPORT_ROLE_WAIT_MS, &took))
				fprintf(stderr, "usb: left demand host mode for File Transfer in %u ms\n", took);
			else
				fprintf(stderr, "usb: demand host mode did not leave host within %u ms\n", took);
		}
		return;
	}
	if (!p->host_default || on == g_held) return;
	g_held = on;
	snprintf(path, sizeof path, "%s/device", g_run);
	if (on) {
		unsigned took = 0;

		if (!request_write(getpid())) {
			fprintf(stderr, "usb: the port held for a computer, and the request for usbrole could not be written\n");
			return;
		}
		if (wait_device(USBPORT_ROLE_WAIT_MS, &took))
			fprintf(stderr, "usb: the port held for a computer: a device in %u ms, its 5 V off first\n", took);
		else
			fprintf(stderr, "usb: the port held for a computer, but no device role in %u ms: "
			        "the link asked for anyway (its pull-up waits for the device role)\n", took);
	} else if (g_hand) {
		pid_t to = getppid();

		g_hand = false;
		if (request_write(to)) {
			fprintf(stderr, "usb: the port handed on to %ld (Flash Drive): a device still, until it lets go\n",
			        (long)to);
			return;
		}
		unlink(path);
		fprintf(stderr, "usb: the port could not be handed on: let go, a host again once no computer's "
		        "session is on it\n");
	} else {
		unlink(path);
		fprintf(stderr, "usb: the port let go: a host again, its 5 V on, once no computer's session is on it\n");
	}
}

void usbport_hand_over(void)
{
	if (plat_usb_port()->host_default && g_held) g_hand = true;
}

const usb_port *usbport_of(const struct device_profile *p)
{
	static usb_port port;

	port.host_default = p && p->usb_port.host_default;
	port.host_demand = p && p->usb_port.host_demand;
	port.peer = p && p->usb_port.udc_peer ? usbport_udc_peer : NULL;
	port.cable_hint = p ? (str_id)p->usb_port.cable_hint : (str_id)0;
	return &port;
}

/* Whether no computer can be seen on the port before File Transfer binds the
 * link: a host by default, or a host on demand whose far end the gadget
 * controller alone tells (udc_peer). Flash Drive is then File Transfer's
 * question, not the plug's or MENU's row's. */
static bool blind_till_bound(void)
{
	const usb_port *p = plat_usb_port();

	return p->host_default || (p->host_demand && p->peer);
}

bool usbport_xfer_ask(bool drive, bool cable, bool met, bool configured)
{
	return blind_till_bound() && drive && cable && !met && configured;
}

bool usbport_drive_ask(bool drive, bool computer, bool xfer_on)
{
	return !blind_till_bound() && drive && computer && !xfer_on;
}

bool usbport_cable_first(bool cable, bool wifi_net)
{
	return cable && (!plat_usb_port()->host_default || g_held || !wifi_net);
}

bool usbport_held(void)
{
	return g_held;
}

bool usbport_reset(void)
{
	char path[300], tmp[310];
	bool was;

	g_held = g_hand = false;
	if (!plat_usb_port()->host_default) return false;
	snprintf(path, sizeof path, "%s/device", g_run);
	snprintf(tmp, sizeof tmp, "%s.new", path);
	unlink(tmp);
	was = unlink(path) == 0;
	if (was) fprintf(stderr, "usb: the last launcher's hold on the port dropped\n");
	return was;
}

usb_peer usbport_peer(void)
{
	const usb_port *p = plat_usb_port();

	if (p->host_default && !g_held) return USB_PEER_UNKNOWN;
	return p->peer ? p->peer() : USB_PEER_UNKNOWN;
}

usb_peer usbport_udc_peer(void)
{
	static udc_peer p;
	char st[64];
	const char *why = NULL, *got = first_file(g_udc, "state", st, sizeof st) ? st : NULL;
	usb_peer peer = udc_peer_step(&p, got, mono_ms(), &why);

	/* with the kernel's clock, to read beside its lines in the log */
	if (why) {
		struct timespec ts;

		clock_gettime(CLOCK_MONOTONIC, &ts);
		fprintf(stderr, "usb: [%5ld.%03ld] the gadget controller says \"%s\": %s\n",
		        (long)ts.tv_sec, ts.tv_nsec / 1000000L, got ? got : "unreadable", why);
	}
	return peer;
}

/* Read a one-line sysfs attribute and strip trailing whitespace/newlines */
static bool read_attr(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t k;

	if (fd < 0) return false;
	k = read(fd, out, n - 1);
	close(fd);
	if (k <= 0) return false;
	while (k > 0 && (out[k - 1] == '\n' || out[k - 1] == '\r' ||
	                 out[k - 1] == ' ' || out[k - 1] == '\t'))
		k--;
	out[k] = '\0';
	return k > 0;
}

/* A Mac whose USB-C port resolved to UFP (05ac, "Mac" / "MacBook Pro" / "iMac"
 * etc.) is a computer waiting for USB File Transfer, not a USB accessory
 * occupying the port; never hide USB File Transfer because of it. */
static bool is_computer_dev(const char *bus, const char *name)
{
	char path[400], v[32], p[64];
	size_t n;

	snprintf(path, sizeof path, "%s/%s/idVendor", bus, name);
	if (!read_attr(path, v, sizeof v) || strcmp(v, "05ac")) return false;
	snprintf(path, sizeof path, "%s/%s/product", bus, name);
	if (!read_attr(path, p, sizeof p)) return false;
	n = strlen(p);
	return (n >= 3 && !strncmp(p, "Mac", 3)) ||
	       (n >= 4 && !strncmp(p, "iMac", 4));
}

bool usbport_free(void)
{
	DIR *d = opendir(g_bus);
	struct dirent *e;
	bool free = true;

	if (!d) return true;
	while (free && (e = readdir(d))) {
		/* "usb1" is a root hub, "1-0:1.0" an interface; "1-1" a device */
		if (e->d_name[0] == '.' || !strncmp(e->d_name, "usb", 3) || strchr(e->d_name, ':'))
			continue;
		if (is_computer_dev(g_bus, e->d_name))
			continue;
		free = false;
	}
	closedir(d);
	return free;
}
