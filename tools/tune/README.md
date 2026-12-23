# The tuning rig

A parametric equalizer, a compressor and a limiter in the handheld's sound
path, set live from a page on a computer while a game plays. It is for
finding a tuning for a handheld's speaker by ear and by measurement, and
for living with one before ZyperOS runs the chain itself. It is not how a
tuning ships: what is found here goes into the tree as `src/eqtune.h` run by
the programs themselves, as `src/eqdsp.h`'s five bands are.
`docs/speaker-tuning.md` is the guide: how the chain works, and how to make
a tuning for another handheld.

```
in -> trim -> 8 bands (peak, shelf, high-pass, low-pass, notch) -> compressor -> limiter -> out
```

## What is where

| file | what it is |
| --- | --- |
| `src/eqtune.h` | the chain: header-only C, every number settable while it plays |
| `src/eqtune_profile.h` | a tuning as a text file, a profile: read and written |
| `tools/eqtune-check.c` | their check, on test tones |
| `tools/tune/zyperos_tune.c` | the chain as a LADSPA plugin, for the handheld's ALSA |
| `tools/tune/zytune.c` | the handheld's helper: keeps the settings' file, says the meters, loads a profile, watches the headphone jack |
| `tools/tune/tune.sh` | on the handheld: the chain put in the sound path, and taken out, now or at every start |
| `res/speaker/` | the tunings found, one a handheld (ZyperOS reads its own at start: MENU > Sound > Improved Speaker) |
| `tools/tune/build.sh` | the plugin and the helper built for the handheld |
| `tools/tune/bridge.py` | on the computer: the page, and the SSH session to the handheld |
| `tools/tune/ui/index.html` | the page |

## How it reaches the sound

Every program plays through ALSA's `default`. `tune.sh on` stands a copy of
the system's `/etc/asound.conf` in for it (a bind mount from `/tmp`, in
init's mount namespace, as `tools/px2-deploy.sh --system` does), whose
`default` is plug -> the plugin -> plug -> the mix, the chain
`sd/zyperos/eq-port.sh` gives a port's equalizer. Then Diatom, MP4 and the
launcher start again, as they do for any new `/etc/asound.conf`.

Nothing on the card or in the image changes. `tune.sh off`, or a restart of
the handheld, takes it all away.

The chain is after the player's own equalizer and volume boost (those run
inside each program), and in front of the mix, so it runs once for each
program that plays. It is in the codec's path, which is the speaker and the
headphone jack, and `zytune watch` holds it off while headphones are in the
jack (the kernel's `SW_HEADPHONE_INSERT`, read with no polling), so what is
tuned is the speaker alone. It is not in a port's path (a port has an ALSA
config of its own), nor Bluetooth's or a USB DAC's.

## Trying the page with no handheld

```sh
python tools/tune/bridge.py serve --simulate
```

Then http://127.0.0.1:8765. The meters are made up from the settings.

## On a handheld

Once, on the handheld: Developer Mode (MENU > About, hold L2 and R2 for five
seconds), and a key (`docs/building.md`, "Developer mode"). Over Wi-Fi, turn
on SSH over Wi-Fi on the Developer Mode page.

```sh
tools/tune/build.sh                                        # needs a compiler for aarch64 Linux: see the script
python tools/tune/bridge.py push --host ADDRESS            # the programs onto the card, in Developer/tune
python tools/tune/bridge.py on --host ADDRESS              # the chain into the sound path (the launcher restarts)
python tools/tune/bridge.py serve --host ADDRESS           # the page
python tools/tune/bridge.py off --host ADDRESS             # when done
```

`ADDRESS` is the one the Developer Mode page shows. `--key FILE` names the
private key when the SSH agent has none.

The chain starts bypassed. On the page, **Chain on** (or the B key) is the
A/B: a 20 ms crossfade with the sound as it came.

## On the page

- **Equalizer.** Drag a point for frequency and gain; the wheel over it is
  Q. Double-click empty space for a new band, a point to remove it. The
  fields under the graph are the same numbers.
- **Compressor.** The curve is the one the chain runs; the green dot is the
  meters' own level in and out.
- **Meters.** Peaks in and out (dB of full scale), and the compressor's and
  the limiter's reduction. "Chain running" means a program is playing
  through it now.
- **Presets** are JSON files in `tools/tune/presets/`. **Copy JSON** puts
  the settings on the clipboard.
- **Export profile** writes the settings as `speaker.tune`, named by the
  preset's name: the file `install` takes, and the one to send upstream.

## Living with a tuning

```sh
python tools/tune/bridge.py profile --preset "My Preset" --out speaker.tune    # or the page's Export profile
python tools/tune/bridge.py install --host ADDRESS --profile speaker.tune
```

Then restart the handheld. `install` copies the programs and the profile to
the card (`Developer/tune`, the profile as `speaker.tune`) and adds one
marked block to the end of the card's `ZyperOS/device.sh`, which `launch.sh`
sources before it starts anything: `tune.sh boot`. That puts the chain in
place and loads the profile before any program opens a sound, so nothing
starts again and nothing is heard without it. It took about 50 ms of a
Smart Pro's start (2026-12-23).

`bridge.py uninstall` takes the block out. With no `speaker.tune`, or one
that is not a profile, `boot` changes nothing and the sound is the
system's; the kernel's log has a `zytune:` line either way. `device.sh` is
ZyperOS's own file, so an update of ZyperOS writes it again without the
block: run `install` after one.

The page still drives a handheld that started this way: `serve` as before.
What is set from the page lasts until the next start, which loads
`speaker.tune` again.

## The check

```sh
cc -O2 -Wall -Wextra -o eqtune-check tools/eqtune-check.c -lm && ./eqtune-check
```

## What is not done

- It has run on one handheld, a TrimUI Smart Pro on ZyperOS 1.1.2
  (2026-12-23): on, off, the page, and a start with `install`. The jack's
  hold is checked on the computer and was not tried with headphones there.
- Ports and standalone emulators are not in the chain's path.
- The check is not one of `make`'s yet (no `mk/checks/check-eqtune.mk`).
- A band's kind changed while it plays (other than a peak or a shelf turned
  on or off), and the equalizer's own switch, change at once and can click.
- The compressor has no look-ahead and no side-chain filter.
