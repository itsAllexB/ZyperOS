/* SPDX-License-Identifier: GPL-3.0-only */
/* A port's own root: its plain-text parts (src/portroot.h says why) */
#include "portroot.h"

#include <stdlib.h>
#include <string.h>

/* The next word of a line, its length in *len; NULL at the line's end */
static const char *word(const char *p, size_t *len)
{
	while (*p == ' ' || *p == '\t') p++;
	if (*p == '\0' || *p == '\n') return NULL;
	*len = strcspn(p, " \t\n");
	return p;
}

/* A mount point's word with the kernel's escapes turned back (fs's
 * show_mountinfo: mangle() writes a space, tab, new line and backslash as
 * three octal digits after a backslash) */
static bool unescape(const char *s, size_t len, char *out, size_t cap)
{
	size_t i = 0, o = 0;

	while (i < len) {
		char c = s[i];

		if (c == '\\' && i + 3 < len &&
		    s[i + 1] >= '0' && s[i + 1] <= '3' &&
		    s[i + 2] >= '0' && s[i + 2] <= '7' &&
		    s[i + 3] >= '0' && s[i + 3] <= '7') {
			c = (char)((s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0'));
			i += 4;
		} else {
			i++;
		}
		if (o + 1 >= cap) return false;
		out[o++] = c;
	}
	out[o] = '\0';
	return o > 0;
}

bool portroot_line(const char *line, int *id, int *parent, char *point, size_t cap)
{
	const char *w[5];
	size_t len[5];
	const char *p = line;
	char *end;
	int i;

	/* id, parent, major:minor, the root of the mount in its filesystem, the
	 * mount point */
	for (i = 0; i < 5; i++) {
		if (!(w[i] = word(p, &len[i]))) return false;
		p = w[i] + len[i];
	}
	*id = (int)strtol(w[0], &end, 10);
	if (end != w[0] + len[0] || end == w[0]) return false;
	*parent = (int)strtol(w[1], &end, 10);
	if (end != w[1] + len[1] || end == w[1]) return false;
	return w[4][0] == '/' && unescape(w[4], len[4], point, cap);
}

/* Each line of text in turn, to fn; stops at fn's non-zero answer */
static int each_line(const char *text, int (*fn)(const char *line, void *ctx), void *ctx)
{
	const char *p = text;

	while (p && *p) {
		int r;

		if (*p != '\n' && (r = fn(p, ctx)) != 0) return r;
		p = strchr(p, '\n');
		if (p) p++;
	}
	return 0;
}

struct find {
	const char *point;
	int id;
	char buf[4096];
};

static int find_one(const char *line, void *ctx)
{
	struct find *f = ctx;
	int id, parent;

	if (!portroot_line(line, &id, &parent, f->buf, sizeof f->buf)) return PORTROOT_BADLINE;
	if (strcmp(f->buf, f->point) == 0) f->id = id;
	return 0;
}

int portroot_id(const char *mountinfo, const char *point)
{
	struct find f;

	f.point = point;
	f.id = -1;
	if (each_line(mountinfo, find_one, &f) != 0) return -1;
	return f.id;
}

struct kids {
	int parent;
	int n;
	int (*fn)(const char *point, void *ctx);
	void *ctx;
	char buf[4096];
};

static int kid_one(const char *line, void *ctx)
{
	struct kids *k = ctx;
	int id, parent, r;

	if (!portroot_line(line, &id, &parent, k->buf, sizeof k->buf)) return PORTROOT_BADLINE;
	/* The parent's own line names itself as its parent only where it is a
	 * namespace's first mount; it is never its own child */
	if (parent != k->parent || id == k->parent) return 0;
	k->n++;
	if ((r = k->fn(k->buf, k->ctx)) != 0) return PORTROOT_STOPPED;
	return 0;
}

int portroot_children(const char *mountinfo, int parent,
                      int (*fn)(const char *point, void *ctx), void *ctx)
{
	struct kids k;
	int r;

	k.parent = parent;
	k.n = 0;
	k.fn = fn;
	k.ctx = ctx;
	if ((r = each_line(mountinfo, kid_one, &k)) != 0) return r;
	return k.n;
}

bool portroot_has_overlay(const char *filesystems)
{
	const char *p = filesystems;

	/* Each line: "nodev" or nothing, a tab, the filesystem's name */
	while (p && *p) {
		const char *tab = strchr(p, '\t');
		const char *nl = strchr(p, '\n');

		if (tab && (!nl || tab < nl)) {
			size_t len = nl ? (size_t)(nl - tab - 1) : strlen(tab + 1);

			if (len == 7 && strncmp(tab + 1, "overlay", 7) == 0) return true;
		}
		p = nl ? nl + 1 : NULL;
	}
	return false;
}

/* A node's path in a pair: /dev/input/ and a name of letters and digits */
static bool pad_node(const char *p, size_t len)
{
	const size_t dir = strlen(PORTROOT_PAD_DIR);

	if (len <= dir || strncmp(p, PORTROOT_PAD_DIR, dir) != 0) return false;
	for (size_t i = dir; i < len; i++)
		if (!((p[i] >= 'a' && p[i] <= 'z') || (p[i] >= '0' && p[i] <= '9'))) return false;
	return true;
}

int portroot_pad(const char *spec, int (*fn)(const char *real, const char *copy, void *ctx), void *ctx)
{
	char real[PORTROOT_PAD_MAX][64], copy[PORTROOT_PAD_MAX][64];
	const char *p = spec;
	int n = 0;

	/* Every pair read and found good first: none bound from text that is
	 * wrong further on */
	while (p && *p) {
		const char *end, *eq;
		size_t a, b;

		while (*p == ' ') p++;
		if (!*p) break;
		end = strchr(p, ' ');
		if (!end) end = p + strlen(p);
		eq = memchr(p, '=', (size_t)(end - p));
		if (!eq || n == PORTROOT_PAD_MAX) return PORTROOT_BADLINE;
		a = (size_t)(eq - p);
		b = (size_t)(end - eq - 1);
		if (!pad_node(p, a) || !pad_node(eq + 1, b) || a >= sizeof real[0] || b >= sizeof copy[0] ||
		    (a == b && !strncmp(p, eq + 1, a)))
			return PORTROOT_BADLINE;
		memcpy(real[n], p, a);
		real[n][a] = '\0';
		memcpy(copy[n], eq + 1, b);
		copy[n][b] = '\0';
		n++;
		p = end;
	}
	for (int i = 0; i < n; i++)
		if (fn(real[i], copy[i], ctx) != 0) return PORTROOT_STOPPED;
	return n;
}
