#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# tune.sh: the tuning rig on the handheld (tools/tune/README.md). It lives on
# the card beside zytune and zyperos_tune.so, in Developer/tune, and is run
# over Developer Mode's SSH:
#
#   tune.sh on [--force]    every program's sound through the tuning chain
#   tune.sh off [--force]   the system's own sound path again
#   tune.sh status          whether it is on, and the settings
#   tune.sh serve           zytune serve (what the computer's bridge runs)
#   tune.sh boot            the chain on with speaker.tune's tuning, nothing
#                           started again: for the handheld's start
#   tune.sh install         `boot` at every start of the handheld
#   tune.sh uninstall       and not any more
#
# `on` stands a copy of the system's /etc/asound.conf in for it, bound over
# it in init's mount namespace as tools/px2-deploy.sh's --system does: the
# copy is the system's own file with one block more, whose `default` is
# plug -> alsa-lib's ladspa PCM (zyperos_tune.so) -> plug -> the mix the
# system's default went to, the chain sd/zyperos/eq-port.sh gives a port's
# equalizer. The first plug makes whatever a program asks the mix's 48 kHz
# stereo, so the plugin always runs at the mix's rate.
#
# alsa-lib reads its config once, as a program opens its first sound, so
# what already plays (Diatom, MP4, the launcher) starts again: the way
# tools/px2-deploy.sh restarts them for a new /etc/asound.conf, Diatom and
# MP4 stopped first, then the launcher by /tmp/zyperos_restart and TERM,
# which launch.sh starts again at once. Developer Mode's SSH is the
# launcher's child, so the session drops for a few seconds.
#
# Nothing on the card or in the image changes: the copy, the plugin and
# zytune are in /tmp, and the bind is a mount. `off`, or a restart of the
# handheld, takes it all away.
#
# A port's sound has a config of its own (eq-port.sh) that goes straight to
# the mix, so the chain is not in a port's path. Bluetooth and a USB DAC are
# PCMs of their own and are not touched either: the chain is the codec's,
# which is the speaker and the jack, and `zytune watch` holds it off while
# headphones are in the jack, so what is tuned is the speaker alone.
#
# `install` is for living with a tuning before ZyperOS runs the chain itself.
# speaker.tune beside this script is the tuning (a profile,
# src/eqtune_profile.h). launch.sh sources the card's ZyperOS/device.sh
# before it starts anything, and alsa-lib reads its config as a program opens
# its first sound, so one line at that file's end, `tune.sh boot`, has the
# chain in place before any program plays: nothing is started again, and no
# sound is ever heard without it. The line is between two marks, and
# `uninstall` takes out what is between them. device.sh is ZyperOS's own
# file: an update of ZyperOS writes a new one, without the line, and
# `install` puts it back. With no speaker.tune, or one that is not a
# profile, `boot` changes nothing and the sound is the system's.
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
RUN=/tmp/zytune
CONF=/etc/asound.conf
Z=$RUN/zytune
PROFILE=$HERE/speaker.tune
# The card's ZyperOS/device.sh: the card is two folders up from Developer/tune
DEVICE_SH=${ZYPEROS_DEVICE_SH:-$HERE/../../ZyperOS/device.sh}
MARK_IN='# >>> zytune speaker >>>'
MARK_OUT='# <<< zytune speaker <<<'

fail() {
	echo "tune.sh: $1" >&2
	exit "${2:-1}"
}

# The programs in /tmp: the card's own files need not be executable there
stage() {
	[ -f "$HERE/zytune" ] && [ -f "$HERE/zyperos_tune.so" ] ||
		fail "zytune and zyperos_tune.so are not beside this script ($HERE)"
	mkdir -p "$RUN" || fail "could not make $RUN"
	# A new one under another name, then renamed over: a program that plays
	# has the plugin mapped, and a copy written into that same file would
	# change the code under it
	for f in zytune zyperos_tune.so; do
		cmp -s "$HERE/$f" "$RUN/$f" 2> /dev/null && continue
		cp "$HERE/$f" "$RUN/$f.new" && chmod 755 "$RUN/$f.new" && mv "$RUN/$f.new" "$RUN/$f" ||
			fail "could not copy $f"
	done
}

# In init's mount namespace: where the launcher and what it starts see it
in_init() { "$Z" initns "$@"; }

bound() { in_init grep -q zyperos_tune "$CONF" 2> /dev/null; }

# The system's config with the chain's block after it, in $RUN/asound.conf
write_conf() {
	in_init test -f "$CONF" || fail "this system has no $CONF"
	# The PCM the system's default goes to: the mix
	slave=$(in_init sed -n 's/^pcm\.!default.*slave\.pcm[[:space:]]*"\([^"]*\)".*/\1/p' "$CONF" | head -n 1)
	[ -n "$slave" ] || fail "$CONF's default is not a plug over a mix, as this script knows it: nothing was changed"
	{
		in_init cat "$CONF" || exit 1
		cat <<CONF

# The tuning rig (tools/tune/tune.sh): every program's sound through
# src/eqtune.h's chain, the program's rate and channels made the mix's first
pcm.!default {
	type plug
	slave {
		pcm "zytune"
		rate 48000
		channels 2
	}
}

pcm.zytune {
	type ladspa
	slave.pcm "plug:$slave"
	path "$RUN"
	plugins [ {
		label zyperos_tune
		policy none
		input { bindings { 0 "Input L" 1 "Input R" } }
		output { bindings { 0 "Output L" 1 "Output R" } }
	} ]
}
CONF
	} > "$RUN/asound.conf" || fail "could not write $RUN/asound.conf"
}

# zytune watch, once: the chain held while headphones are in the jack
watching() {
	[ -f "$RUN/watch.pid" ] && read -r p < "$RUN/watch.pid" && [ -n "$p" ] &&
		[ "$(cat "/proc/$p/comm" 2> /dev/null)" = zytune ]
}
watch_start() {
	watching && return 0
	"$Z" watch < /dev/null > /dev/null 2>&1 &
	echo $! > "$RUN/watch.pid"
}
watch_stop() {
	watching && kill "$p" 2> /dev/null
	rm -f "$RUN/watch.pid"
}

# Whether speaker.tune is a profile: read into a file of its own, so the
# settings that play are not touched
profile_good() {
	ZYPEROS_EQTUNE_FILE=$RUN/check.share "$Z" load "$PROFILE" > /dev/null
}

hooked() { grep -qF "$MARK_IN" "$DEVICE_SH" 2> /dev/null; }

# For the kernel's log, which is where a start's lines are read
say_boot() { echo "zytune: $1" 2> /dev/null > /dev/kmsg; }

# What a restart of the sound would cut short, a line each
busy() {
	[ -n "$(pidof usbdrive 2> /dev/null)" ] && echo "the card is lent to a computer"
	[ -n "$(pidof portkeys 2> /dev/null)" ] && echo "a port is running"
	if [ -f /tmp/diatom-now ]; then
		p=$(sed -n 's/^pid=//p' /tmp/diatom-now)
		[ -n "$p" ] && [ -d "/proc/$p" ] && echo "a game is open"
	fi
	[ -n "$(pidof zyperos.elf 2> /dev/null)" ] || echo "the launcher is not running"
	return 0
}

check_busy() {
	[ "${1:-}" = --force ] && return 0
	b=$(busy)
	[ -z "$b" ] || fail "$(echo "$b" | head -n 1): close it first, or say --force" 3
}

# Diatom, MP4 and the launcher again, detached: the launcher's end is this
# session's end
restart_sound() {
	cat > "$RUN/restart.sh" <<'STEPS'
stop_wait() {
	for p in $*; do kill -TERM "$p" 2> /dev/null; done
	i=0
	while [ $i -lt 50 ]; do
		left=
		for p in $*; do [ -d "/proc/$p" ] && left=1; done
		[ -z "$left" ] && return 0
		sleep 0.1
		i=$((i + 1))
	done
	for p in $*; do kill -KILL "$p" 2> /dev/null; done
}
p=$(cat /tmp/diatom.pid 2> /dev/null)
[ -n "$p" ] && [ "$(cat "/proc/$p/comm" 2> /dev/null)" = diatom ] && stop_wait "$p"
stop_wait $(pidof mp4d 2> /dev/null)
: > /tmp/zyperos_restart
for p in $(pidof zyperos.elf 2> /dev/null); do kill -TERM "$p"; done
STEPS
	if command -v setsid > /dev/null 2>&1; then
		setsid sh "$RUN/restart.sh" < /dev/null > /dev/null 2>&1 &
	else
		(sh "$RUN/restart.sh" < /dev/null > /dev/null 2>&1 &)
	fi
}

case "${1:-}" in
on)
	stage
	if bound; then
		echo "tune.sh: already on"
		exit 0
	fi
	check_busy "${2:-}"
	write_conf
	"$Z" init > /dev/null || fail "could not make the settings' file"
	in_init mount -o bind "$RUN/asound.conf" "$CONF" || fail "could not bind over $CONF"
	watch_start
	restart_sound
	echo "tune.sh: on, over \"$slave\". The launcher starts again now; SSH is back in a few seconds."
	;;
off)
	stage
	if ! bound; then
		echo "tune.sh: not on"
		exit 0
	fi
	check_busy "${2:-}"
	in_init umount "$CONF" || fail "could not take the bind off $CONF"
	watch_stop
	restart_sound
	echo "tune.sh: off. The launcher starts again now; SSH is back in a few seconds."
	;;
status)
	stage
	if bound; then echo "chain: on"; else echo "chain: off"; fi
	if hooked; then echo "at every start: yes"; else echo "at every start: no"; fi
	if [ -f "$PROFILE" ]; then
		echo "speaker.tune: $(sed -n 's/^name[[:space:]]*//p' "$PROFILE" | head -n 1)"
	else
		echo "speaker.tune: none"
	fi
	if watching; then echo "jack: watched"; else echo "jack: not watched"; fi
	"$Z" show 2> /dev/null || echo "settings: none yet"
	;;
boot)
	# The handheld's start (the line `install` adds to device.sh). Nothing
	# plays yet, so nothing is started again. Every step that fails leaves
	# the system's own sound, and says so in the kernel's log.
	[ -f "$PROFILE" ] || exit 0
	stage
	if ! profile_good; then
		say_boot "speaker.tune is not a profile; the sound is the system's"
		exit 1
	fi
	if ! bound; then
		write_conf
		"$Z" load "$PROFILE" > /dev/null || { say_boot "could not take speaker.tune"; exit 1; }
		in_init mount -o bind "$RUN/asound.conf" "$CONF" || { say_boot "could not bind over $CONF"; exit 1; }
	else
		"$Z" load "$PROFILE" > /dev/null || { say_boot "could not take speaker.tune"; exit 1; }
	fi
	watch_start
	say_boot "the speaker's tuning is on ($(sed -n 's/^name[[:space:]]*//p' "$PROFILE" | head -n 1))"
	;;
install)
	stage
	[ -f "$PROFILE" ] || fail "no speaker.tune beside this script ($HERE): a profile goes there first"
	profile_good || fail "speaker.tune is not a profile: nothing was changed"
	[ -f "$DEVICE_SH" ] || fail "no $DEVICE_SH: not a ZyperOS card as this script knows it"
	if hooked; then
		echo "tune.sh: already at every start"
		exit 0
	fi
	{
		cat "$DEVICE_SH" || exit 1
		cat <<HOOK

$MARK_IN
# The speaker's tuning at every start, before anything opens a sound
# (tools/tune/tune.sh install put these lines here; \`tune.sh uninstall\`
# takes them out, and an update of ZyperOS writes this file without them).
if [ -f "$HERE/tune.sh" ]; then
	sh "$HERE/tune.sh" boot < /dev/null > /dev/null 2>&1 || :
fi
$MARK_OUT
HOOK
	} > "$DEVICE_SH.zytune" || fail "could not write beside $DEVICE_SH"
	sh -n "$DEVICE_SH.zytune" || { rm -f "$DEVICE_SH.zytune"; fail "the new device.sh does not read as a script: nothing was changed"; }
	sync
	mv "$DEVICE_SH.zytune" "$DEVICE_SH" || fail "could not put the new device.sh in place"
	sync
	echo "tune.sh: the speaker's tuning is on at every start, from the next one"
	;;
uninstall)
	if ! hooked; then
		echo "tune.sh: not at any start"
		exit 0
	fi
	# What is between the marks, the marks too, and the empty line before them
	awk -v a="$MARK_IN" -v b="$MARK_OUT" '
		$0 == a { skip = 1; held = ""; have = 0; next }
		skip { if ($0 == b) skip = 0; next }
		have { print held }
		{ held = $0; have = 1 }
		END { if (have && held != "") print held }
	' "$DEVICE_SH" > "$DEVICE_SH.zytune" || fail "could not write beside $DEVICE_SH"
	sh -n "$DEVICE_SH.zytune" && [ -s "$DEVICE_SH.zytune" ] ||
		{ rm -f "$DEVICE_SH.zytune"; fail "what is left does not read as a script: nothing was changed"; }
	sync
	mv "$DEVICE_SH.zytune" "$DEVICE_SH" || fail "could not put device.sh back"
	sync
	echo "tune.sh: not at any start any more; this start's chain stays until the next (or tune.sh off)"
	;;
serve)
	stage
	exec "$Z" serve
	;;
*)
	echo "usage: tune.sh on [--force] | off [--force] | status | serve | boot | install | uninstall" >&2
	exit 2
	;;
esac
