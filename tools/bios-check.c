/* A shelf's firmware, judged as its core will judge it (src/biosfile.h).
 *
 * The Saturn's report on 1.0.5: games started to a black screen with no
 * sound. YabaSanshiro looks for nothing but a name, the first of three that
 * is there, and starts whatever that file holds; a 0-byte saturn_bios.bin
 * does it, and wins over a good mpr-17933.bin beside it. The launcher asked
 * the same question (is a name there) and so let it through.
 *
 * This holds: every disc bios name in config/systems.cfg has a size; a
 * 0-byte, a short, a long and a right-size file, and none, in a scratch
 * Bios/; the core's order (a bad first name said beside a good later one,
 * with the one delete that fixes it, a later name used when the first is not
 * there); a folder of the name not
 * taken for the file; two sizes for one name (a System Card's header); and
 * what the shelf says, in English and in each language's own words for a
 * size.
 *
 *
 * And the fix (src/biosfile.h): a System Card with a copier's header and 128 KB
 * of overdump, as the owner had it, cut back to the good dump and the original
 * kept beside it as NAME.orig; a header alone, an overdump alone; and nothing
 * written when no cut matches a known MD5 (a size that fits is not proof), when
 * the name has no MD5 at all, when a .orig is already there (never overwritten),
 * or when the card cannot be written (an error, and no file half-written).
 *
 * Links src/biosfile.c, src/config.c and the strings, and NOT SDL. Writes
 * under a scratch directory of its own.
 */
#include "../src/biosfile.h"
#include "../src/i18n.h"
#include "../src/md5.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static const system_cfg *find(const systems_cfg *c, const char *name)
{
	int i;

	for (i = 0; i < c->count; i++)
		if (!strcmp(c->systems[i].name, name)) return &c->systems[i];
	return NULL;
}

static char dir[] = "/tmp/zyperos-bios-XXXXXX";

/* Bios/<name> with `bytes` bytes, or none at all for -1 */
static void put(const char *name, long bytes)
{
	char path[512];
	FILE *f;
	long i;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	unlink(path);
	if (bytes < 0) return;
	if (!(f = fopen(path, "wb"))) { perror(path); exit(1); }
	for (i = 0; i < bytes; i++) fputc(0x5a, f);
	fclose(f);
}

static void expect(const system_cfg *s, bios_state state, const char *name, unsigned long long have,
                   const char *what)
{
	bios_result r;
	char why[512];

	bios_check(s, dir, &r);
	snprintf(why, sizeof why, "%s (state %d, %s, %llu bytes)", what, (int)r.state, r.name, r.have);
	ck(r.state == state && !strcmp(r.name, name) && (state != BIOS_WRONG_SIZE || r.have == have), why);
}

static void said(const system_cfg *s, const char *want, const char *what)
{
	bios_result r;
	char msg[512], why[1100];

	bios_check(s, dir, &r);
	bios_message(&r, msg, sizeof msg);
	snprintf(why, sizeof why, "%s: \"%s\", not \"%s\"", what, msg, want);
	ck(!strcmp(msg, want), why);
}

/* Every name a shelf's disc bios field or bios line lists has its size */
static void every_name_sized(const systems_cfg *c)
{
	int i, k, named = 0;

	for (i = 0; i < c->count; i++) {
		const system_cfg *s = &c->systems[i];
		int t;

		/* The disc bios, then the names a type of file needs */
		for (t = 0; t < 2; t++) {
			const char *p = t ? s->type_bios : s->disc_bios;

			for (k = 0; *p; k++) {
				size_t n = strcspn(p, ",");
				char what[CFG_STR + 64];

				snprintf(what, sizeof what, "%s: Bios/%.*s has a firmware line (a size)", s->name,
				         (int)n, p);
				/* but a folder's (a slash at its end) */
				ck(k < CFG_BIOS_NAMES && (n && p[n - 1] == '/') ==
				   !(t ? s->type_bios_bytes : s->bios_bytes)[k][0], what);
				named++;
				p += n;
				if (*p) p++;
			}
		}
		/* and the ones a core reads when they are there */
		{
			const char *p = s->reads;

			for (k = 0; *p; k++) {
				size_t n = strcspn(p, ",+");
				char what[CFG_STR + 64];

				snprintf(what, sizeof what, "%s: Bios/%.*s has a firmware line (a size)", s->name,
				         (int)n, p);
				ck(k < CFG_BIOS_NAMES && s->reads_bytes[k][0] > 0, what);
				p += n;
				if (*p) p++;
			}
		}
	}
	ck(named >= 12, "the shipped shelves name their firmware");
}


/* ---- fixing an overdumped file ------------------------------------------- */

/* `n` bytes that differ at every offset, so no two cuts of them are alike */
static unsigned char *noise(size_t n, unsigned seed)
{
	unsigned char *p = malloc(n);
	unsigned x = seed * 2654435761u + 1;
	size_t i;

	if (!p) exit(1);
	for (i = 0; i < n; i++) {
		x ^= x << 13; x ^= x >> 17; x ^= x << 5;
		p[i] = (unsigned char)(x >> 11);
	}
	return p;
}

static void put_bytes(const char *name, const unsigned char *p, size_t n)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	unlink(path);
	if (!(f = fopen(path, "wb")) || fwrite(p, 1, n, f) != n) { perror(path); exit(1); }
	fclose(f);
}

/* The file's bytes, or NULL; its size in *n */
static unsigned char *slurp(const char *name, size_t *n)
{
	char path[512];
	FILE *f;
	unsigned char *p;
	long len;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "rb"))) return NULL;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	p = malloc((size_t)len + 1);
	if (!p || fread(p, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(p); return NULL; }
	fclose(f);
	*n = (size_t)len;
	return p;
}

static bool same(const char *name, const unsigned char *want, size_t n)
{
	size_t got = 0;
	unsigned char *p = slurp(name, &got);
	bool ok = p && got == n && !memcmp(p, want, n);

	free(p);
	return ok;
}

static bool there(const char *name)
{
	char path[512];

	snprintf(path, sizeof path, "%s/%s", dir, name);
	return access(path, F_OK) == 0;
}

/* Bios/ holding nothing of what the fix makes */
static void clear(const char *name)
{
	char n[200];

	put(name, -1);
	snprintf(n, sizeof n, "%s.orig", name);
	put(n, -1);
	snprintf(n, sizeof n, "%s.new", name);
	put(n, -1);
}

/* Tell the shelf that `good` is a known dump of its first name: the proof the
 * fix asks for, from a dump of the test's own, since the real System Card is
 * not ours to keep in the repo */
static void know(system_cfg *s, const unsigned char *good, size_t n)
{
	md5_hex_of(good, n, s->bios_md5[0][0]);
	s->bios_md5[0][1][0] = '\0';
}

static void autofix(systems_cfg *c)
{
	static const size_t GOOD = 262144, HEAD = 512, TAIL = 131072;
	system_cfg *pce = (system_cfg *)find(c, "TurboGrafx-16");
	system_cfg *sat = (system_cfg *)find(c, "Saturn");
	char said_buf[256];
	unsigned char *good, *tail, *img, *keep;
	bios_fixed fx;
	bios_result r;
	int i;
	char shipped[CFG_MD5_HEX];

	if (!pce || !sat) { printf("  FAIL a shelf is gone from systems.cfg\n"); fails++; return; }
	i18n_set(LANG_EN);

	/* MD5 itself, and the sums systems.cfg ships */
	md5_hex_of("abc", 3, shipped);
	ck(!strcmp(shipped, "900150983cd24fb0d6963f7d28e17f72"), "md5 of \"abc\"");
	ck(!strcmp(pce->bios_md5[0][0], "38179df8f4ac870017db21ebcbf53114"),
	   "the System Card's shipped sum is the one libretro lists");
	ck(!strcmp(sat->bios_md5[0][0], "af5828fdff51384f99b3c4926be27762") && !sat->bios_md5[1][0][0] &&
	   !sat->bios_md5[2][0][0], "the Saturn's first name has a sum, its other two names none");
	for (i = 0; i < c->count; i++) {
		const system_cfg *s = &c->systems[i];
		int k, j;

		for (k = 0; k < CFG_BIOS_NAMES; k++)
			for (j = 0; j < CFG_BIOS_MD5 && s->bios_md5[k][j][0]; j++)
				ck(strlen(s->bios_md5[k][j]) == 32 && strspn(s->bios_md5[k][j], "0123456789abcdef") == 32,
				   "a shipped sum is 32 lowercase hex digits");
	}

	good = noise(GOOD, 1);
	tail = noise(TAIL, 2);
	img = malloc(HEAD + GOOD + TAIL);
	if (!img) exit(1);
	know(pce, good, GOOD);

	/* the owner's file: a 512-byte header, the good dump, 128 KB of overdump */
	memset(img, 0xff, HEAD);
	memcpy(img + HEAD, good, GOOD);
	memcpy(img + HEAD + GOOD, tail, TAIL);
	put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL);
	ck(bios_check(pce, dir, &r) == BIOS_WRONG_SIZE && r.have == 393728, "the 393,728-byte file is refused as it was");
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_DONE && !strcmp(fx.name, "syscard3.pce"),
	   "header + good dump + overdump: fixed");
	ck(same("syscard3.pce", good, GOOD), "and the file is the good dump, byte for byte");
	ck(same("syscard3.pce.orig", img, HEAD + GOOD + TAIL), "and the original is kept beside it as syscard3.pce.orig");
	ck(!there("syscard3.pce.new"), "and no temporary is left");
	ck(bios_check(pce, dir, &r) == BIOS_OK, "and the shelf starts");
	bios_fixed_message(&fx, said_buf, sizeof said_buf);
	ck(!strcmp(said_buf, "Bios/syscard3.pce fixed, the original is kept"), "the notice says it");
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_NO, "a fixed file is left alone");
	/* the second time with a bad file again: the .orig is not overwritten */
	put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL - 1);
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_NO, "an existing .orig stops a second fix");
	ck(same("syscard3.pce.orig", img, HEAD + GOOD + TAIL), "and it is not overwritten");
	ck(same("syscard3.pce", img, HEAD + GOOD + TAIL - 1), "and the file is as it was");
	clear("syscard3.pce");

	/* the same, as a game asks for it (the launch's call) */
	put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL);
	ck(bios_fix_file(pce, "Ys.cue", true, dir, &fx) == BIOS_FIX_DONE, "fixed as a disc needs it");
	ck(bios_fix_file(pce, "Bonk.pce", false, dir, &fx) == BIOS_FIX_NO, "a game that needs none fixes nothing");
	clear("syscard3.pce");

	/* an overdump alone, a header alone */
	put_bytes("syscard3.pce", img + HEAD, GOOD + TAIL);
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_DONE && same("syscard3.pce", good, GOOD), "an overdump alone: fixed");
	clear("syscard3.pce");
	put_bytes("syscard3.pce", img, HEAD + GOOD);
	ck(bios_check(pce, dir, &r) == BIOS_OK && bios_fix(pce, dir, &fx) == BIOS_FIX_NO &&
	   !there("syscard3.pce.orig"), "a header alone is a declared size: a file that starts is not touched");
	clear("syscard3.pce");
	{
		unsigned char *sg = noise(524288, 3), *sh = malloc(512 + 524288);

		know(sat, sg, 524288);
		memset(sh, 0, 512);
		memcpy(sh + 512, sg, 524288);
		put_bytes("saturn_bios.bin", sh, 512 + 524288);
		ck(bios_fix(sat, dir, &fx) == BIOS_FIX_DONE && same("saturn_bios.bin", sg, 524288) &&
		   same("saturn_bios.bin.orig", sh, 512 + 524288), "a header alone on a file that needs it dropped: fixed");
		clear("saturn_bios.bin");
		free(sg);
		free(sh);
		strcpy(sat->bios_md5[0][0], "af5828fdff51384f99b3c4926be27762");
	}

	/* an overdump whose cut is not a known dump: not touched, said as before */
	keep = noise(HEAD + GOOD + TAIL, 9);
	put_bytes("syscard3.pce", keep, HEAD + GOOD + TAIL);
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_NO, "an overdump whose cut matches no known sum: not fixed");
	ck(same("syscard3.pce", keep, HEAD + GOOD + TAIL) && !there("syscard3.pce.orig") && !there("syscard3.pce.new"),
	   "and not touched, no .orig");
	bios_check(pce, dir, &r);
	bios_message(&r, said_buf, sizeof said_buf);
	ck(!strcmp(said_buf, "Bios/syscard3.pce is 384 KB; it should be 256 KB"),
	   "and the message gives the size and the one it should be");
	/* a size that fits is not proof: a file of a declared size with other bytes */
	put_bytes("syscard3.pce", keep, GOOD + HEAD);
	ck(bios_fix(pce, dir, &fx) == BIOS_FIX_NO && same("syscard3.pce", keep, GOOD + HEAD), "a size that fits is never touched");
	clear("syscard3.pce");

	/* a name with no sum is never fixed, whatever it holds */
	{
		unsigned char *sg = noise(524288 + 4096, 4);

		put_bytes("saturn_bios.bin", sg, 524288 + 4096);
		sat->bios_md5[0][0][0] = '\0';
		ck(bios_fix(sat, dir, &fx) == BIOS_FIX_NO && same("saturn_bios.bin", sg, 524288 + 4096),
		   "a name with no sum is not fixed");
		strcpy(sat->bios_md5[0][0], "af5828fdff51384f99b3c4926be27762");
		clear("saturn_bios.bin");
		free(sg);
	}

	/* the card cannot be written: an error, and nothing half-written */
	put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL);
	if (chmod(dir, 0555) == 0 && access(dir, W_OK) != 0) {
		ck(bios_fix(pce, dir, &fx) == BIOS_FIX_FAILED, "a read-only card is an error");
		ck(same("syscard3.pce", img, HEAD + GOOD + TAIL), "the file is as it was");
		ck(!there("syscard3.pce.orig") && !there("syscard3.pce.new"), "and nothing is left beside it");
		chmod(dir, 0755);
	} else {
		printf("  (running with rights that ignore a read-only folder: that case skipped)\n");
		chmod(dir, 0755);
	}
	/* the .orig can be written but the name cannot: no .orig is left behind */
	{
		char path[512];

		snprintf(path, sizeof path, "%s/syscard3.pce.new", dir);
		ck(mkdir(path, 0755) == 0, "a folder where the new file would go");
		ck(bios_fix(pce, dir, &fx) == BIOS_FIX_FAILED && !there("syscard3.pce.orig") &&
		   same("syscard3.pce", img, HEAD + GOOD + TAIL), "an .orig written and then no fix: the .orig is taken back");
		rmdir(path);
	}
	clear("syscard3.pce");

	/* the library read's call: every shelf, one notice */
	put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL);
	ck(bios_fix_all(c, dir, said_buf, sizeof said_buf) == 1 && !strcmp(said_buf, "Bios/syscard3.pce fixed, the original is kept"),
	   "the read fixes it and says it once");
	ck(bios_fix_all(c, dir, said_buf, sizeof said_buf) == 0 && !said_buf[0], "and the next read says nothing");
	clear("syscard3.pce");
	{
		unsigned char *sg = noise(524288 + 100, 5);

		know(sat, sg, 524288);
		put_bytes("saturn_bios.bin", sg, 524288 + 100);
		put_bytes("syscard3.pce", img, HEAD + GOOD + TAIL);
		ck(bios_fix_all(c, dir, said_buf, sizeof said_buf) == 2 &&
		   !strcmp(said_buf, "2 firmware files fixed, the originals are kept"), "two at once: one notice, counted");
		clear("syscard3.pce");
		clear("saturn_bios.bin");
		free(sg);
		strcpy(sat->bios_md5[0][0], "af5828fdff51384f99b3c4926be27762");
	}

	/* the notice in each language, with the file's name in it */
	for (i = 0; i < LANG_COUNT; i++) {
		i18n_set((lang)i);
		snprintf(fx.name, sizeof fx.name, "syscard3.pce");
		bios_fixed_message(&fx, said_buf, sizeof said_buf);
		ck(strstr(said_buf, "Bios/syscard3.pce") && !strstr(said_buf, "%"), "the notice is said in each language");
	}
	i18n_set(LANG_EN);
	free(good);
	free(tail);
	free(img);
	free(keep);
}

int main(void)
{
	static systems_cfg c;
	static system_cfg other;
	const system_cfg *sat, *pce, *ncd, *col, *nes, *nds, *aw, *naomi, *msx;
	char sub[600], out[64];

	ck(cfg_load_systems("config/systems.cfg", &c), "config/systems.cfg loads");
	every_name_sized(&c);
	sat = find(&c, "Saturn");
	pce = find(&c, "TurboGrafx-16");
	ncd = find(&c, "Neo Geo CD");
	col = find(&c, "ColecoVision");
	nes = find(&c, "NES");
	nds = find(&c, "Nintendo DS");
	aw = find(&c, "Atomiswave");
	naomi = find(&c, "NAOMI");
	msx = find(&c, "MSX2");
	if (!sat || !pce || !ncd || !col || !nes || !nds || !aw || !naomi || !msx) { printf("  FAIL a shelf is gone from systems.cfg\n"); return 1; }
	ck(sat->bios_bytes[0][0] == 524288 && sat->bios_bytes[1][0] == 524288 && sat->bios_bytes[2][0] == 524288,
	   "the Saturn's three names are 512 KB");
	ck(pce->bios_bytes[0][0] == 262144 && pce->bios_bytes[0][1] == 262656,
	   "a System Card is 256 KB, or 512 bytes more with a header");
	ck(col->bios_every && col->bios_bytes[0][0] == 8192, "the ColecoVision's bios line has its size too");
	ck(!strcmp(nes->type_bios, "disksys.rom") && !strcmp(nes->type_exts, "fds") &&
	   nes->type_bios_bytes[0][0] == 8192 && !nes->disc_bios[0] && !nes->bios_every,
	   "the NES's bios line is for .fds images alone, 8 KB");
	ck(bios_needs(nes, "Zelda no Densetsu (Japan).fds", false), "an .fds image needs firmware");
	ck(bios_needs(nes, "ZELDA.FDS", false), "in any case");
	ck(!bios_needs(nes, "Super Mario Bros. (World).nes", false), "a cartridge does not");
	ck(!bios_needs(nes, "fds", false) && !bios_needs(nes, "fds.d/x.nes", false) &&
	   !bios_needs(nes, "x.fdsx", false), "nor a name that only has the letters");
	ck(bios_needs(col, "Zaxxon.col", false) && !bios_needs(pce, "Bonk.pce", false) &&
	   bios_needs(pce, "Ys.cue", true), "the shelves before it keep their rules");

	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	i18n_set(LANG_EN);

	/* none: as before, the first name asked for */
	expect(sat, BIOS_MISSING, "saturn_bios.bin", 0, "no file is missing, the first name");
	said(sat, "Needs saturn_bios.bin in Bios", "the missing message names the file and the folder");

	/* the report: a 0-byte first name, good or not later */
	put("saturn_bios.bin", 0);
	expect(sat, BIOS_WRONG_SIZE, "saturn_bios.bin", 0, "a 0-byte file is the wrong size");
	said(sat, "Bios/saturn_bios.bin is 0 bytes; it should be 512 KB", "a 0-byte file is said");
	put("mpr-17933.bin", 524288);
	expect(sat, BIOS_WRONG_SIZE, "saturn_bios.bin", 0,
	       "a bad first name is said beside a good later one (the core uses the first)");
	said(sat, "Bios/saturn_bios.bin is 0 bytes; delete it to use mpr-17933.bin",
	     "and the one delete that fixes it");
	put("sega_101.bin", 100);
	said(sat, "Bios/saturn_bios.bin is 0 bytes; it should be 512 KB",
	     "not when the core would reach a bad second name first");
	put("sega_101.bin", 524288);
	said(sat, "Bios/saturn_bios.bin is 0 bytes; delete it to use sega_101.bin",
	     "a good second name is the one the delete brings");
	put("sega_101.bin", -1);
	put("saturn_bios.bin", 524289);
	said(sat, "Bios/saturn_bios.bin is 524289 bytes; delete it to use mpr-17933.bin",
	     "a size that reads as a good copy's is said in bytes there too");
	put("mpr-17933.bin", -1);
	put("saturn_bios.bin", 10);
	expect(sat, BIOS_WRONG_SIZE, "saturn_bios.bin", 10, "a short file is the wrong size");
	said(sat, "Bios/saturn_bios.bin is 10 bytes; it should be 512 KB", "a short file is said in bytes");
	put("saturn_bios.bin", 262144);
	said(sat, "Bios/saturn_bios.bin is 256 KB; it should be 512 KB", "half a BIOS is said in KB");
	put("saturn_bios.bin", 524289);
	said(sat, "Bios/saturn_bios.bin is 524289 bytes; it should be 524288 bytes",
	     "a size that reads as 512 KB too is said in bytes");
	put("saturn_bios.bin", 524288);
	expect(sat, BIOS_OK, "", 0, "a right-size file starts");
	said(sat, "", "a right-size file says nothing");

	/* a later name, when the first is not there */
	put("saturn_bios.bin", -1);
	put("mpr-17933.bin", 524288);
	expect(sat, BIOS_OK, "", 0, "a later name is used when the first is not there");
	put("mpr-17933.bin", 5000);
	expect(sat, BIOS_WRONG_SIZE, "mpr-17933.bin", 5000, "and is judged as the first would be");
	said(sat, "Bios/mpr-17933.bin is 4 KB; it should be 512 KB", "under 1 MB and not whole KB, round down");
	put("sega_101.bin", 524288);
	expect(sat, BIOS_OK, "", 0, "a good second name is what the core reaches first then");
	put("sega_101.bin", -1);
	put("mpr-17933.bin", -1);

	/* an .fds image, by its own line; a cartridge on its shelf by none */
	{
		bios_result r;

		ck(bios_check_file(nes, "Metroid.fds", false, dir, &r) == BIOS_MISSING &&
		   !strcmp(r.name, "disksys.rom"), "an .fds image with no disksys.rom is refused");
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Needs disksys.rom in Bios"), "and the shelf says \"Needs disksys.rom in Bios\"");
		ck(bios_check_file(nes, "Metroid.nes", false, dir, &r) == BIOS_OK, "a cartridge starts with none");
		put("disksys.rom", 8208);
		ck(bios_check_file(nes, "Metroid.fds", false, dir, &r) == BIOS_WRONG_SIZE,
		   "a disksys.rom with a 16-byte header is the wrong size");
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Bios/disksys.rom is 8208 bytes; it should be 8192 bytes"),
		   "said in bytes, since 8 KB would read as a good copy's");
		put("disksys.rom", 8192);
		ck(bios_check_file(nes, "Metroid.fds", false, dir, &r) == BIOS_OK, "an 8 KB disksys.rom starts it");
		put("disksys.rom", -1);
	}

	/* a DS's dumps: every game starts with none of them, and DSperate
	 * refuses every game for one that is no dump (the report: a 0-byte
	 * firmware.bin) or one half of the BIOS without the other */
	{
		bios_result r;
		const char *g = "Advance Wars.nds";

		ck(!bios_needs(nds, g, false) && bios_check_file(nds, g, false, dir, &r) == BIOS_OK,
		   "a DS game starts with no dumps");
		put("firmware.bin", 0);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_WRONG_SIZE && r.spare &&
		   !strcmp(r.name, "firmware.bin") && r.have == 0, "a 0-byte firmware.bin is refused");
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Bios/firmware.bin is 0 bytes; delete it, games start without it"),
		   "and the shelf says to delete it");
		ck(!bios_needs(nds, g, false), "it is not firmware the games need");
		put("firmware.bin", 131072);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_OK, "a DSi's 128 KB firmware starts");
		put("firmware.bin", 262144);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_OK, "a DS's 256 KB");
		put("firmware.bin", 524288);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_OK, "a DS Lite's 512 KB");
		put("firmware.bin", -1);
		put("bios7.bin", 16384);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_MISSING && !strcmp(r.name, "bios9.bin"),
		   "bios7.bin alone: bios9.bin is asked for");
		put("bios9.bin", 4096);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_OK, "the two together start");
		put("bios9.bin", 10);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_WRONG_SIZE && !r.spare &&
		   !strcmp(r.name, "bios9.bin"), "a short bios9.bin is the wrong size, and not one to delete alone");
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Bios/bios9.bin is 10 bytes; it should be 4 KB"), "and is said as any is");
		put("bios7.bin", -1);
		put("bios9.bin", 4096);
		ck(bios_check_file(nds, g, false, dir, &r) == BIOS_MISSING && !strcmp(r.name, "bios7.bin"),
		   "bios9.bin alone: bios7.bin is asked for");
		put("bios9.bin", -1);
		put("firmware.bin", 0);
		other = *nds;
		snprintf(other.core, sizeof other.core, "melonds");
		ck(bios_check_file(&other, g, false, dir, &r) == BIOS_OK, "another core's games are left to it");
		put("firmware.bin", -1);
	}

	/* the BIOS set a game's own zip may have: named after a refusal, and
	 * never asked for before one */
	{
		bios_result r;

		snprintf(sub, sizeof sub, "%s/dc", dir);
		ck(mkdir(sub, 0755) == 0, "a scratch dc folder");
		ck(!bios_needs(aw, "mslug6.zip", false) &&
		   bios_check_file(aw, "mslug6.zip", false, dir, &r) == BIOS_OK,
		   "an Atomiswave game is tried with no awbios.zip in Bios/dc");
		ck(bios_set_missing(aw, dir, &r), "and once refused, the set is the reason");
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Needs dc/awbios.zip in Bios"), "said with its folder");
		put("awbios.zip", 100);
		ck(bios_set_missing(aw, dir, &r), "loose in Bios/ is not where the core looks");
		put("awbios.zip", -1);
		put("dc/awbios.zip", 100);
		ck(!bios_set_missing(aw, dir, &r), "there: not the reason");
		put("dc/awbios.zip", -1);
		put("dc/awbios.7z", 100);
		ck(!bios_set_missing(aw, dir, &r), "nor as a .7z");
		put("dc/awbios.7z", -1);
		ck(bios_set_missing(naomi, dir, &r) && !strcmp(r.name, "dc/naomi.zip"), "NAOMI's own set");
		ck(!bios_set_missing(sat, dir, &r) && !bios_set_missing(nds, dir, &r), "a shelf with none has none");
		snprintf(sub, sizeof sub, "%s/dc", dir);
		rmdir(sub);
	}

	/* a folder a core needs, for every game of its shelf */
	{
		const char *games[] = { "Aleste.rom", "Zanac.mx1", "Vampire Killer.mx2", "Snatcher.dsk", "Knight Lore.cas" };
		bios_result r;
		int i;

		for (i = 0; i < 5; i++)
			ck(bios_check_file(msx, games[i], false, dir, &r) == BIOS_MISSING, games[i]);
		bios_check_file(msx, games[0], false, dir, &r);
		bios_message(&r, sub, sizeof sub);
		ck(!strcmp(sub, "Needs Machines/ in Bios"), "blueMSX's Machines folder is asked for");
		ck(bios_check_file(msx, "Snatcher.dsk", false, dir, &r) == BIOS_MISSING && !strcmp(r.name, "Machines/MSX2+/"),
		   "a disk asks for a real machine");
		put("Machines", 100);
		ck(bios_check_file(msx, games[0], false, dir, &r) == BIOS_MISSING, "a file of that name is not the folder");
		put("Machines", -1);
		snprintf(sub, sizeof sub, "%s/Machines", dir);
		ck(mkdir(sub, 0755) == 0 && bios_check_file(msx, games[0], false, dir, &r) == BIOS_OK, "with it, the core is tried");
		snprintf(sub, sizeof sub, "%s/Machines/MSX2 - C-BIOS", dir);
		ck(mkdir(sub, 0755) == 0 && bios_check_file(msx, games[0], false, dir, &r) == BIOS_OK &&
		   bios_check_file(msx, games[3], false, dir, &r) == BIOS_MISSING, "C-BIOS is for cartridges, not disks");
		ck(bios_check_file(msx, games[4], false, dir, &r) == BIOS_MISSING, "nor tapes");
		rmdir(sub);
		snprintf(sub, sizeof sub, "%s/Machines/MSX2", dir);
		ck(mkdir(sub, 0755) == 0 && bios_check_file(msx, games[3], false, dir, &r) == BIOS_OK, "a real MSX2 is one for a disk");
		rmdir(sub);
		snprintf(sub, sizeof sub, "%s/Machines", dir);
		rmdir(sub);
	}

	/* a folder of the name is not the file */
	snprintf(sub, sizeof sub, "%s/saturn_bios.bin", dir);
	ck(mkdir(sub, 0755) == 0, "a scratch folder");
	expect(sat, BIOS_MISSING, "saturn_bios.bin", 0, "a folder of the name is not the file");
	rmdir(sub);

	/* two sizes for one name */
	put("syscard3.pce", 262144);
	expect(pce, BIOS_OK, "", 0, "a System Card of 256 KB");
	put("syscard3.pce", 262656);
	expect(pce, BIOS_OK, "", 0, "and with its 512-byte header");
	put("syscard3.pce", 131072);
	said(pce, "Bios/syscard3.pce is 128 KB; it should be 256 KB", "the first size is the one said");
	put("syscard3.pce", -1);

	/* a name in a folder of Bios/ */
	snprintf(sub, sizeof sub, "%s/neocd", dir);
	ck(mkdir(sub, 0755) == 0, "a scratch neocd folder");
	expect(ncd, BIOS_MISSING, "neocd/neocd.bin", 0, "a name in a folder, missing");
	put("neocd/neocd.bin", 0);
	said(ncd, "Bios/neocd/neocd.bin is 0 bytes; it should be 512 KB", "a name in a folder, said whole");
	put("neocd/neocd.bin", -1);
	rmdir(sub);

	/* sizes as the player reads them */
	bios_size_text(1, out, sizeof out);
	ck(!strcmp(out, "1 byte"), "1 byte");
	bios_size_text(8192, out, sizeof out);
	ck(!strcmp(out, "8 KB"), "8 KB");
	bios_size_text(1048576, out, sizeof out);
	ck(!strcmp(out, "1 MB"), "1 MB, not 1024 KB");
	bios_size_text(2097152, out, sizeof out);
	ck(!strcmp(out, "2 MB"), "2 MB");
	bios_size_text(1572864, out, sizeof out);
	ck(!strcmp(out, "1536 KB"), "not whole MB stays in KB");
	i18n_set(LANG_FR);
	bios_size_text(0, out, sizeof out);
	ck(!strcmp(out, "0 octet"), "French: 0 octet (its one form is 0 and 1)");
	bios_size_text(524288, out, sizeof out);
	ck(!strcmp(out, "512 Ko"), "French: 512 Ko");
	put("saturn_bios.bin", 0);
	said(sat, "Bios/saturn_bios.bin fait 0 octet au lieu de 512 Ko", "the French message");
	i18n_set(LANG_DE);
	said(sat, "Bios/saturn_bios.bin ist 0 Bytes groß, sollte 512 KB sein", "the German message");
	put("os7.u2", 8192);
	put("coleco.rom", 0);
	said(col, "Bios/coleco.rom hat 0 Bytes; lösche sie, um os7.u2 zu nutzen",
	     "the German delete message, on the ColecoVision's third name");
	put("coleco.rom", -1);
	put("os7.u2", -1);
	put("saturn_bios.bin", -1);

	autofix(&c);

	rmdir(dir);
	if (fails) {
		printf("bios-check: %d failed\n", fails);
		return 1;
	}
	printf("bios-check: ok\n");
	return 0;
}
