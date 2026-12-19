#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-portroot: a port's own root (tools/portroot.c, src/portroot.h),
# its / the image's under a tmpfs, so a game that asks / for room before it
# saves is not told the read-only squashfs's 0.
#
# 1. Its plain-text parts, on what the kernel writes (tools/portroot-check.c).
# 2. The image carries it where the handheld runs ports, and launch.sh starts
#    every port through it (check-pico8-quit runs run_port through a stand-in
#    of it; check-portkernel holds the kernel's overlayfs).
# 3. On Linux, as root (through sudo -n where it may), portroot itself around
#    a shell: / an overlay whose room is the tmpfs's (256 MB), a file written
#    in / there and gone after, every other mount there with its type and
#    options, /tmp the same folder, the working folder and the process kept
#    (an exec, so launch.sh's PORT_PID and group stay the port's). Elsewhere,
#    or without the right to mount, it says it skipped.
set -u
cd "$(dirname "$0")/.."
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# 1.
mkdir -p build-native
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o build-native/portroot-check \
	tools/portroot-check.c src/portroot.c ||
	{ echo "portroot: tools/portroot-check.c does not build"; exit 1; }
./build-native/portroot-check || fails=$((fails + 1))

# 2.
echo "the image and the card"
grep -q '^HELPER_ELF_ports := $(BUILD)/portroot$' mk/cross.mk &&
	ok "a device with ports builds it (mk/cross.mk, its helper \"ports\")" ||
	bad "mk/cross.mk does not build portroot for the helper \"ports\""
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/portroot $(TARGET_DIR)/usr/lib/zyperos/portroot' \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	grep -q '$(if $(filter ports,$(ZYDEV_HELPERS)),$(ZYPEROS_INSTALL_PORTROOT))' \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	ok "its image carries it in /usr/lib/zyperos (plastron's package/zyperos)" ||
	bad "plastron's package/zyperos does not put portroot in /usr/lib/zyperos for a device with ports"
L=sd/zyperos/launch.sh
grep -q '^PORT_ROOT=/usr/lib/zyperos/portroot$' $L &&
	grep -q '\[ -x "$PORT_ROOT" \] && root=$PORT_ROOT' $L &&
	grep -q 'exec setsid $root /bin/bash "$1"' $L &&
	ok "launch.sh starts a port through it where the image has it" ||
	bad "launch.sh's run_port does not start a port through /usr/lib/zyperos/portroot"

# 3.
echo "portroot around a shell"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o build-native/portroot \
	tools/portroot.c src/portroot.c 2> build-native/portroot.log
if [ "$(uname -s)" != Linux ]; then
	echo "  skipped: mount namespaces and overlayfs are Linux's"
elif [ ! -x build-native/portroot ]; then
	bad "tools/portroot.c does not build: $(cat build-native/portroot.log)"
elif ! grep -q '	overlay$' /proc/filesystems; then
	echo "  skipped: this kernel has no overlayfs loaded (modprobe overlay)"
else
	AS=
	if [ "$(id -u)" != 0 ]; then
		if sudo -n true 2> /dev/null; then AS="sudo -n"; else AS=none; fi
	fi
	if [ "$AS" = none ]; then
		echo "  skipped: not root, and no sudo -n"
	else
		# Its files in a folder on a mount of its own, which is moved into
		# the port's root as it is (on a handheld /tmp is one; on a
		# computer whose /tmp is a folder of / it would be the overlay's)
		mounted() { awk -v p="$1" '$5 == p { f = 1 } END { exit !f }' /proc/self/mountinfo; }
		base=
		for d in /tmp /dev/shm /run; do mounted $d && [ -d $d ] && { base=$d; break; }; done
		T=$($AS mktemp -d "${base:-/tmp}/portroot-check.XXXXXX")
		$AS chmod 777 "$T"
		$AS mkdir "$T/port folder"
		mark=/portroot-check.$$
		# Outside first, as the port would be started: mounts but /, each
		# "point type options"
		# shellcheck disable=SC2016 # the shells' own $$, $1 and $5
		inner='echo $$ > "$1/pid.in"; pwd > "$1/pwd"; stat -f -c "%T %b %S %a" / > "$1/statfs"
			echo kept > '"$mark"' && cat '"$mark"' > "$1/wrote"
			echo seen > /tmp/'"${T##*/}"'.tmp
			awk '"'"'{ for (i = 7; $i != "-"; i++); print $5, $(i + 1), $6 }'"'"' /proc/self/mountinfo | sort > "$1/in"'
		# shellcheck disable=SC2016
		$AS sh -c 'awk '"'"'{ for (i = 7; $i != "-"; i++); print $5, $(i + 1), $6 }'"'"' /proc/self/mountinfo | sort > "$1/out"
			cd "$1/port folder" && echo $$ > "$1/pid.out" && exec "$2" sh -c "$3" portroot-shell "$1"' \
			check "$T" "$PWD/build-native/portroot" "$inner" > "$T/run.log" 2>&1
		rc=$?
		[ "$rc" = 0 ] && ok "it ran the shell" || bad "it did not run the shell ($rc): $(cat "$T/run.log")"
		read -r fstype blocks bsize avail < "$T/statfs" 2> /dev/null || fstype=
		total=$(( ${blocks:-0} * ${bsize:-0} ))
		case $fstype in overlayfs | overlay) ;; *) fstype= ;; esac
		[ -n "$fstype" ] && [ "$total" = 268435456 ] && [ "${avail:-0}" -gt 0 ] &&
			ok "/ is an overlay with the tmpfs's room: 256 MB, $(( ${avail:-0} * ${bsize:-0} / 1048576 )) MB free" ||
			bad "/ is not an overlay with 256 MB: $(cat "$T/statfs" 2> /dev/null)"
		[ "$(cat "$T/wrote" 2> /dev/null)" = kept ] && ok "a file written in / reads back there" ||
			bad "a file could not be written in / there"
		if [ -e "$mark" ]; then
			bad "the file written in / is in this computer's / too"
			$AS rm -f "$mark"
		else
			ok "and it is not in this computer's /: it went with the namespace"
		fi
		if ! mounted /tmp; then
			echo "  skipped: /tmp is no mount of its own here, as it is on a handheld"
		elif [ "$(cat "/tmp/${T##*/}.tmp" 2> /dev/null)" = seen ]; then
			ok "/tmp is the same folder in there"
		else
			bad "a file written in /tmp in there is not in /tmp here"
		fi
		$AS rm -f "/tmp/${T##*/}.tmp"
		[ "$(cat "$T/pwd" 2> /dev/null)" = "$T/port folder" ] && ok "the working folder is kept" ||
			bad "the working folder in there is '$(cat "$T/pwd" 2> /dev/null)', not '$T/port folder'"
		[ -s "$T/pid.in" ] && [ "$(cat "$T/pid.in")" = "$(cat "$T/pid.out" 2> /dev/null)" ] &&
			ok "the same process (an exec): the port keeps its pid and group" ||
			bad "the shell in there is another process ($(cat "$T/pid.in" 2> /dev/null), not $(cat "$T/pid.out" 2> /dev/null))"
		grep -v '^/ ' "$T/out" > "$T/out.rest" 2> /dev/null
		grep -v '^/ ' "$T/in" > "$T/in.rest" 2> /dev/null
		missing=$(comm -23 "$T/out.rest" "$T/in.rest")
		if [ -s "$T/out.rest" ] && [ -z "$missing" ]; then
			ok "every other mount ($(wc -l < "$T/out.rest" | tr -d ' ')) is there, its type and options as they were"
		else
			bad "mounts not there as they were:"
			printf '%s\n' "$missing" | sed 's/^/       /'
		fi
		grep -q '^/ overlay ' "$T/in" && ok "and / is the overlay alone" || bad "/ in there is not the overlay"
		# The port's pad: two stand-in nodes, the joypad's and portkeys's
		# copy (numbers no handheld uses, so no real device is touched);
		# in there the copy's is at the joypad's place and the copy's own
		# is /dev/null; out here both are as they were
		$AS mkdir -p /dev/input
		R=/dev/input/event90 C=/dev/input/event91
		if $AS mknod $R c 13 250 2> /dev/null && $AS mknod $C c 13 251 2> /dev/null; then
			null=$(stat -c %t:%T /dev/null)
			# shellcheck disable=SC2016
			$AS env ZYPEROS_PORT_PAD="$R=$C" sh -c 'cd "$1" && exec "$2" sh -c "stat -c %t:%T $3 $4 > \"\$0/pad\"; echo \"\${ZYPEROS_PORT_PAD-unset}\" > \"\$0/padenv\"" "$1"' \
				check "$T" "$PWD/build-native/portroot" $R $C > "$T/pad.log" 2>&1
			set -- $(cat "$T/pad" 2> /dev/null)
			[ "${1:-}" = d:fb ] && ok "the port reads the copy at the joypad's node" ||
				bad "the joypad's node in there is ${1:-none}, not the copy's (d:fb): $(cat "$T/pad.log")"
			[ "${2:-}" = "$null" ] && ok "and the copy's own node is /dev/null there: one pad, not two" ||
				bad "the copy's own node in there is ${2:-none}, not /dev/null's $null"
			[ "$(stat -c %t:%T $R)" = d:fa ] && [ "$(stat -c %t:%T $C)" = d:fb ] &&
				ok "out here the two nodes are as they were" ||
				bad "the nodes changed out here: $(stat -c %t:%T $R $C | tr '\n' ' ')"
			[ "$(cat "$T/padenv" 2> /dev/null)" = unset ] && ok "the port is not given the variable" ||
				bad "the port has ZYPEROS_PORT_PAD: $(cat "$T/padenv" 2> /dev/null)"
			$AS env ZYPEROS_PORT_PAD="$R=/dev/null" "$PWD/build-native/portroot" true > "$T/padbad.log" 2>&1 &&
				bad "a pair that is not two nodes of /dev/input started the port" ||
				ok "a pair that is not two nodes of /dev/input does not start the port"
		else
			echo "  skipped: no nodes can be made in /dev/input here"
		fi
		$AS rm -f $R $C
		$AS rm -rf "$T"
	fi
fi

echo "portroot: $fails failed"
[ "$fails" = 0 ]
