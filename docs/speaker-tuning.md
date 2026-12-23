# Speaker tuning

A handheld's speakers are a few millimeters across in a plastic shell. They
play no bass, they ring in the low mids, and most roll off early at the top.
A tuning is a fixed correction for one model's speakers: an equalizer that
takes away what the speaker cannot play and evens out what it can, then a
compressor and a limiter that keep the result at a steady level without
clipping.

This page says how the tuning chain works, how to run it on a handheld
today, and how to make a tuning for a handheld that has none.

**Status.** This is work in progress and not part of a ZyperOS release. The
chain, its check, the tuning rig and one profile (the TrimUI Smart Pro's)
are in the tree. The chain is not yet run by ZyperOS's own programs, and
there is no row for it in MENU > Sound; "Where this is going" below says
what is left.

## The chain

```
a program's sound
  -> the player's equalizer and volume boost   (src/eqdsp.h, MENU > Sound > Equalizer)
  -> trim -> 8 bands -> compressor -> limiter  (src/eqtune.h, the speaker's tuning)
  -> the mix -> the codec -> the speaker
```

| stage | what it does | settings |
| --- | --- | --- |
| trim | a gain before everything: the headroom the bands' boosts need | -24 to +24 dB |
| 8 bands | each a peak, low shelf, high shelf, high-pass, low-pass or notch (RBJ biquads) | 20 Hz to 20 kHz, -18 to +18 dB, Q 0.1 to 20 |
| compressor | feed-forward, soft knee, peak or RMS detector, parallel mix | threshold, ratio 1 to 20, knee, attack, release, make-up, mix |
| limiter | instant attack, 100 ms release: no sample passes the ceiling | ceiling -12 to 0 dB of full scale |

The equalizer is first and the compressor after it, so the compressor
levels the sound the speaker will actually get.

The player's own equalizer (five bands, Bass / Voice / Treble / Custom) is a
taste, and it is kept for the speaker and for headphones separately. The
speaker's tuning is a correction, the same for everyone with that handheld,
and it comes after the player's equalizer so the limiter is the last thing
before the mix.

Every setting moves over 20 ms when it changes, and the whole chain turns
on and off as a 20 ms crossfade, so nothing clicks. Turned off, the samples
pass untouched, to the bit. Its cost is small: the check measures under a
millisecond of a desktop computer's time for a second of stereo sound. It
has not been measured on a handheld.

`src/eqtune.h` is the chain, header-only C with no dependencies.
`tools/eqtune-check.c` holds it to its numbers on test tones:

```sh
cc -O2 -Wall -Wextra -o eqtune-check tools/eqtune-check.c -lm && ./eqtune-check
```

### The speaker only

A speaker's tuning played into headphones is wrong: it would cut their bass
and boost their top. On these handhelds the speaker and the headphone jack
are one ALSA device, and the kernel reports the jack as a switch
(`SW_HEADPHONE_INSERT`) on the codec's input device. `zytune watch` sleeps
on that device and, while headphones are in, sets a hold that the chain
reads: the sound passes as it came. Taking them out brings the tuning back.
Bluetooth headsets and USB DACs are ALSA devices of their own, and the
chain is not in their path at all.

## A profile

A profile is one handheld's tuning as a text file, a setting a line
(`src/eqtune_profile.h`):

```
# The TrimUI Smart Pro's speakers
profile 1
name TrimUI Smart Pro
trim -11
eq on
band loshelf 91 -18 1
band peak 218 12.5 0.63
band peak 11856 16 0.56
comp on
threshold -27.5
ratio 1.596
knee 24
attack 0.601
release 2000
makeup 5
detector peak
mix 1
limiter on
ceiling -0.5
```

| line | meaning | values |
| --- | --- | --- |
| `profile 1` | the first line that is not a note: the format's number | `1` |
| `name TEXT` | the handheld, as its menu names it | up to 63 letters |
| `trim DB` | gain before the bands | -24 to 24 |
| `eq on\|off` | the bands as a whole | |
| `band KIND HZ DB Q` | one band, up to eight, in the order written | `peak` `loshelf` `hishelf` `hipass` `lopass` `notch`; 20 to 20000; -18 to 18; 0.1 to 20 |
| `comp on\|off` | the compressor | |
| `threshold DB` | where it starts, dB of full scale | -60 to 0 |
| `ratio N` | | 1 to 20 |
| `knee DB` | the knee's width, 0 hard | 0 to 24 |
| `attack MS`, `release MS` | | 0.1 to 200, 5 to 2000 |
| `makeup DB` | gain after it | -12 to 24 |
| `detector peak\|rms` | what it measures | |
| `mix N` | how much of the compressed sound, for parallel compression | 0 to 1 |
| `limiter on\|off` | | |
| `ceiling DB` | the limiter's ceiling, dB of full scale | -12 to 0 |

Anything after a `#` is a note. A setting the file does not name keeps its
default (flat, compressor off, limiter on at -1 dB). A file is taken whole
or not at all: a word that is not a setting, or a number out of range, is an
error that names its line.

Profiles are in `tools/tune/profiles/`, one a handheld, named by the
handheld's id (`smartpro.tune`).

## Running it on a handheld today

The tuning rig (`tools/tune/`, and its `README.md`) puts the chain into a
running ZyperOS as an ALSA plugin, with nothing of ZyperOS built again. It
has two uses.

**Tuning live.** A page on your computer with the equalizer's curve, the
compressor's controls and meters, driving the handheld over Developer
Mode's SSH (the cable or Wi-Fi) while a game plays. Each change is heard
within 20 ms.

**Living with a tuning.** `bridge.py install` puts a profile on the card and
has the chain start with the handheld, before any program opens a sound:

```sh
tools/tune/build.sh
python tools/tune/bridge.py install --host ADDRESS --key KEYFILE --profile tools/tune/profiles/smartpro.tune
```

Then restart the handheld. `bridge.py uninstall` takes it out again, and so
does deleting `Developer/tune/speaker.tune` from the card. An update of
ZyperOS also takes it out (it adds one marked block to the card's
`ZyperOS/device.sh`, which an update replaces); run `install` again after
one.

What the rig covers: games and everything else Diatom runs, MP4 (video and
music) and the launcher's own sounds, on the speaker. What it does not:
ports and standalone emulators (a port has an ALSA config of its own).

## Making a profile for another handheld

You need the handheld on ZyperOS with Developer Mode on, a computer with
Python 3 and an SSH key on the card (`docs/building.md`, "Developer mode"),
and a compiler for aarch64 Linux for the two small programs (`build.sh`
says which).

1. **Start the rig.** `build.sh`, then `bridge.py push`, `on` and `serve`
   with the handheld's address, and open http://127.0.0.1:8765.
2. **Play something you know well**, at the volume you would play at, held
   as you would hold it: your hands are part of how a handheld sounds.
3. **Set the trim first.** Every boost needs headroom, and games are
   mastered to full scale. Start the trim at minus your largest planned
   boost and bring it up at the end.
4. **Take away what the speaker cannot play.** A low shelf or a high-pass
   below the speaker's lowest useful note stops the cone from wasting its
   travel on bass nobody hears, which is where most of the loudness and the
   distortion at high volume come from.
5. **Cut before you boost.** Find the ringing in the low mids and the
   harshness in the upper mids with a narrow peak swept across them, and
   cut. Narrow cuts, wide boosts.
6. **Then the compressor.** A low ratio and a wide knee level a game's
   quiet and loud passages without being heard. Watch the Comp meter: a few
   dB on loud passages, back to 0 on quiet ones.
7. **Leave the limiter on.** It is the guarantee that nothing clips. Its
   meter should rest at 0 on ordinary sound and move only on peaks. A
   limiter that is always working means the trim is too high.
8. **A/B all the time.** The **Chain on** button, or the B key, switches
   between the tuning and the sound as it came.
9. **Save a preset** as you go, and **Export profile** when you are done:
   the page writes `speaker.tune`.

### Before you send it

A profile ships to everyone with that handheld, so it has to hold up
outside the game it was tuned on. Check each of these and say in the pull
request what you found:

- **Full volume**, and full volume with MENU > Sound's volume boost at its
  top: no buzzing, no rattle from the shell, no audible pumping.
- **The player's equalizer at Bass, Voice and Treble**: the limiter still
  holds, and nothing distorts.
- **More than one kind of sound**: an 8-bit system's square waves, a
  PlayStation or PSP game's music, speech, and a song in the music player.
- **Quiet late-night volume**: dialogue is still clear.
- **Headphones in the jack**: the tuning lets go (the page says so), and
  comes back when they are out.
- **The meters over a few minutes of play**: In reaches 0 dB, Out stays
  under the ceiling, Limit rests at 0.
- If you can, **a measurement**: a sweep recorded with a measurement
  microphone 30 cm in front of the handheld, with the tuning off and on.

Put the file in `tools/tune/profiles/` under the handheld's id, with notes
at its top saying who tuned it, when, on which ZyperOS, by ear or measured,
and what each band is there for. A tuning nobody can explain cannot be
reviewed.

## Where this is going

The rig is a way to find a tuning and to live with one early. What is meant
to ship is the chain run by ZyperOS's own programs, as `src/eqdsp.h` is:

- `src/eqtune.h` run after `eqdsp.h` in Diatom, MP4, the launcher's sounds
  and the ports' plugin, so ports get it too and nothing is mounted.
- A handheld's profile in its own files (`sd/<device>/`), read at start.
- A row in MENU > Sound under Equalizer, **Improved Speaker**, on by
  default, shown only on a handheld that has a profile, and in every
  language.
- The speaker only, from the launcher's own knowledge of where the sound
  goes (`src/audioout.h`), in place of `zytune watch`.
- The check as one of `make`'s (`mk/checks/check-eqtune.mk`).

## Limits known

- A band's kind changed while it plays, and the equalizer's own switch,
  change at once and can click. A profile never does either.
- The compressor has no look-ahead and no side-chain filter, and the
  limiter no look-ahead.
- The Smart Pro's profile was tuned by ear and has not been measured.
