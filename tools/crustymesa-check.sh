#!/bin/sh
# make check-crustymesa: plastron's crusty-mesa (package/crusty-mesa), which
# lets Westonpack's Crusty run on Mesa, built for this computer and loaded
# the way Crusty loads its libudev, and what each handheld's portmaster.txt
# names for it.
set -u
P=plastron/buildroot/package
CC=${CC:-cc}
fail=0
bad() { echo "check-crustymesa: $*" >&2; fail=1; }

T=$(mktemp -d "${TMPDIR:-/tmp}/crustymesa.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
T=$(cd "$T" && pwd -P)
mkdir -p "$T/lib/gbm"

case $(uname) in
Darwin) so() { echo "-dynamiclib -Wl,-install_name,$1"; } ; export_all= keep= ;;
*) so() { echo "-shared -fPIC -Wl,-soname,$1"; } ; export_all="-rdynamic -ldl" keep=-Wl,--no-as-needed ;;
esac

# The system's libudev, and Mesa's libraries, each saying when it loads.
# libEGL_mesa brings libgallium in, as Mesa's does.
echo 'int udev_new(void) { return 42; }' > "$T/udev.c"
cat > "$T/part.c" <<'C'
void loaded(const char *);
__attribute__((constructor)) static void start(void) { loaded(NAME); }
C
undef=$([ "$(uname)" = Darwin ] && echo "-undefined dynamic_lookup")
$CC $(so "$T/lib/libudev.so.1") -o "$T/lib/libudev.so.1" "$T/udev.c" || exit 1
for l in libgbm.so.1 libEGL.so.1 gbm/dri_gbm.so libEGL_mesa.so.0; do
	$CC $(so "$T/lib/$l") $undef "-DNAME=\"$l\"" -o "$T/lib/$l" "$T/part.c" || exit 1
done

# The package's own source, its libraries' folder this one
if ! $CC -Wall -Wextra -Werror $(so libcrusty-mesa.so) "-DLIBDIR=\"$T/lib\"" -o "$T/libcrusty-mesa.so" \
	$P/crusty-mesa/src/crusty-mesa.c $keep "$T/lib/libudev.so.1"; then
	bad "package/crusty-mesa does not build"
	exit 1
fi

# Crusty's side: its own udev_new, which must not be the one it finds, and
# its register_backend
cat > "$T/crusty.c" <<'C'
#include <dlfcn.h>
#include <stdio.h>
void loaded(const char *n) { printf("load %s\n", n); }
int udev_new(void) { return -1; }
#ifdef CRUSTY
void register_backend(const char *n) { printf("tell %s\n", n); }
#endif
int main(int c, char **v)
{
	void *h = dlopen(v[c - 1], RTLD_LAZY);
	int (*f)(void) = h ? (int (*)(void))dlsym(h, "udev_new") : 0;
	if (!f) { printf("none: %s\n", dlerror()); return 1; }
	printf("udev %d\n", f());
	return 0;
}
C
$CC -DCRUSTY -o "$T/crusty" "$T/crusty.c" $export_all || exit 1
$CC -o "$T/other" "$T/crusty.c" $export_all || exit 1

all="load libgbm.so.1
tell /libgbm.so
load libEGL.so.1
tell /libEGL.so
load libEGL_mesa.so.0
tell /libEGL_mesa.so
tell /libgallium-
load gbm/dri_gbm.so
tell /dri_gbm.so
udev 42"
got=$("$T/crusty" "$T/libcrusty-mesa.so" 2>&1)
[ "$got" = "$all" ] || bad "loaded by Crusty, it did:
$got
not:
$all"
got=$("$T/other" "$T/libcrusty-mesa.so" 2>&1)
[ "$got" = "udev 42" ] || bad "loaded by a program that is no Crusty, it did: $got"
rm "$T/lib/libEGL_mesa.so.0"
got=$("$T/crusty" "$T/libcrusty-mesa.so" 2>&1)
want=$(echo "$all" | grep -v -e EGL_mesa -e gallium)
[ "$got" = "$want" ] || bad "with no libEGL_mesa.so.0, it did:
$got"

# What each handheld that runs ports names: a file its image has
B=plastron/buildroot/board
n=0
for f in sd/*/portmaster.txt; do
	n=$((n + 1))
	lib=$(sed -n 's/^export CRUSTY_LIBUDEV=//p' "$f")
	if grep -q '^export WRAPPED_PRELOAD_MALI=/usr/lib/libgbm' "$f"; then
		want=/usr/lib/zyperos/libcrusty-mesa.so list=$B/px2/ports-libs.txt
	else
		want=/usr/lib/libudev.so.1 list=$B/zyperos/ports-libs.txt
	fi
	[ "$lib" = "$want" ] || bad "$f names '$lib' for Crusty's libudev, not $want"
	awk -v w="${want#/usr/lib/}" '$1 == w { f = 1 } END { exit !f }' "$list" ||
		bad "$list, which holds the image to what ports load, has no ${want#/usr/lib/}"
done
[ "$n" -gt 0 ] || bad "no sd/*/portmaster.txt"

# Mesa's libgbm calls its own functions, never Crusty's of the same name
grep -qs '^+.*ld_args_bsymbolic' $P/mesa3d-px2/*gbm*.patch ||
	bad "package/mesa3d-px2 has no patch that binds libgbm's calls to itself"

[ $fail = 0 ] && echo "check-crustymesa: ok ($n handhelds)"
exit $fail
