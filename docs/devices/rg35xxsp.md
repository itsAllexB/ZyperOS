# The RG35XX SP: a start

The Anbernic RG35XX SP is the Anbernic H700 (four Cortex-A53, Mali-G31) in a
clamshell case: a 640x480 panel on an RGB+SPI interface, **two microSD
slots**, a USB-C port that follows its ID pin, a mini-HDMI port, and no
camera, PCIe or second radio. The two slots divide the work: **TF1** carries the system - the
`ZyperOS/` folder, saves, states, BIOS and settings; **TF2** is for extra
games, in a later PR (below, "What is left, in order"). ZyperOS's port is
`plastron/buildroot/board/rg35xxsp/`.

The port was written on one unit, whose panel is the one this page calls
"plus". From 1.1.2 a release carries its image: ZyperOS Installer offers it,
and zyperos.com lists it. This page is for whoever
picks it up: what is done, what was observed on
that unit, what is known about the hardware and where each fact comes from,
what the test card does, what is left in order, and what a tester can answer
that a build host cannot.

## Tried on an RG35XX SP

The port's own unit ran ROCKNIX's kernel and U-Boot before the split, and this
port was written from what it showed: its decompiled device tree
(`sp-rocknix.dts`), its boot log, and three cold starts under a stopwatch. The
panel it drives is the "plus" panel; its device tree names the real panel bus
and reset line, and the button pads and codes were read from its tree.

| Part | What was seen |
| --- | --- |
| The boot chain under ROCKNIX | about 2.9 s from the power press to ROCKNIX's first frame, over three cold starts; the two inner edges from dmesg and the front end's log (below) |
| The panel | 640x480, the "plus" panel; a black screen means the other panel or a wrong tree, not a dead unit |
| The panel bus | not `spi0`: a bit-banged `spi-gpio` bus on PI8 (CS), PI9 (SCK), PI10 (MOSI), panel reset on PI14 active-low, from the unit's decompiled tree |
| The buttons | 17 GPIO keys in the vendor joypad node; its X and Y pads are labelled the other way round from the caps (below, "The face buttons' codes") |
| The card slots | two, TF1 and TF2; only TF1 was used for the port's cards |

What the unit did not show, and this page marks as unmeasured throughout: the
first ZyperOS frame and the boot budget's inner edges, every button press under
ZyperOS (the driver is built; no key has been pressed under ZyperOS), the lid and
suspend, the Wi-Fi, brightness and volume levels, and the battery and charger
readings.

### The boot budget

The three segments, divided by the two inner edges below:

| Segment | ROCKNIX's chain, measured on the unit | This port | Read from |
| --- | --- | --- | --- |
| BROM, boot0 and U-Boot | 1.66 s | **pending the unit run** | the stopwatch's press-to-frame minus the kernel's first edge |
| Kernel to `/init` | 1.143 s | **pending the unit run**; the trim's expectation is 0.62 s (below) | the kernel's first edge and dmesg's `Run /init` |
| `/init` to first frame | 0.10 s | **pending the unit run** | dmesg's `Run /init` and the launcher's own `boot: first frame` |
| **Press to first frame** | about 2.9 s | target at or under **2.2 s**, 2.0 s the aim | three cold starts, a stopwatch, the median |

"ROCKNIX's chain" is what the unit showed while it ran
ROCKNIX's kernel and U-Boot; it is what the port started from, not this build.
The three "pending" cells belong to the unit; nothing on a build host can stand
in for them.

A stopwatch gives the total and nothing inside it. Two inner edges come from
the card as it boots normally: dmesg's `Run /init`, at CLOCK_MONOTONIC's own
ticks, is the boundary between the kernel's share and userspace's; the
launcher's log line `boot: first frame` marks the other end, in the same clock,
as `docs/device-test-ab.md` uses it. The kernel's first edge - the instant the
kernel takes over from U-Boot - is in neither: stamping it needs a program as
the initramfs's `/rdinit`, and that tool is not in this tree yet. Until it
lands, "BROM, boot0 and U-Boot" is the stopwatch's total minus the two inner
edges, and the table says so.

### What the kernel leaves out

The kernel is ROCKNIX's H700 config, merged with
`board/rg35xxsp/linux-rg35xxsp.fragment`; every line of that fragment is held
against the built config by `plastron/scripts/build-rg35xxsp-kernel.sh`, so a
trim that did not take is a build that stops. Each line's expected saving is
arithmetic from the unit's log of ROCKNIX's kernel, which shares this config;
the measurement is the unit run.

| What is not built | Why it is dead weight here | Expected |
| --- | --- | --- |
| `VT`, `LOGO` | no console and no tty: inittab starts no getty, the kernel's line passes `console=ttyS0` and no `tty0`; `FRAMEBUFFER_CONSOLE` and `VT_CONSOLE` cannot exist once `VT` is off | 2 ms or less, and the console drivers' code |
| `BTRFS_FS`, `F2FS_FS`, `ISO9660_FS`/`ZISOFS`, `UDF_FS`, `NTFS3_FS`, `MSDOS_FS`, `EXT2_FS`, `NFS_FS`/`NFSD`, `9P_FS` | the card carries FAT (boot), squashfs (root A and B) and exFAT (the games partition datapart makes); nothing else is ever mounted | **509 ms**: `fs/btrfs/Kconfig` selects `RAID6_PQ`, whose boot benchmark picks a parity function by timing eight of them (`raid6: int64x1 816 MB/s` to `neonx8 1874 MB/s`, 0.049 s to 0.558 s in the unit's log). It is the only selector in this config - `MD_RAID456`, the other, is off - so the benchmark goes with btrfs. The filesystems' own init calls are another 25 ms |
| `MD` (RAID and device-mapper) | two card slots, but no RAID, LVM or dm-crypt; the image has no mdadm, lvm2 or cryptsetup | 1 ms or so, and the drivers' code |
| `SND_SEQUENCER`, `SND_SPI`, `SND_SUN4I_SPDIF` | no MIDI, no SPI codec, and the SP does not bring SPDIF out; the H700's codec over sun4i-i2s is what ZyperOS's `asound.conf` opens and it stays | 2 ms or so |
| `SERIO` (AT keyboard and PS/2 mice with it), `INPUT_MOUSE`, `KEYBOARD_ADC`, `INPUT_MATRIXKMAP`, `INPUT_PWM_VIBRA` | the H700 has no i8042 or PS/2 port; the buttons are GPIOs the joypad driver will poll (the Pixel 2's driver, taken from `board/px2/patches/linux` by reference), and its rumble is on PWM 2; the lid's gpio-keys and axp20x-pek stay | 1 ms or less |
| `PCI` | the H616's tree has no PCIe controller and no node for one; the bus, its port driver, AER, ASPM, endpoint mode, and the PCI front ends of EHCI/OHCI and ALSA are for a bus that cannot be there | 2 ms or so |
| `DRM_SUN6I_DSI`, `DRM_ITE_IT6263` | the panel is DPI (RGB from tcon-lcd0, mode and init from the SPI panel driver); no DSI node exists in this tree, and the IT6263 is an LVDS-to-HDMI bridge for other boards | no measurable time; 60 KB or so of code |

Sum: about 0.54 s off the kernel-to-`/init` segment, which is 1.143 s under
ROCKNIX's config - hence the expected 0.62 s. The 509 ms is 45% of that
segment on its own.

The trims also shorten what the bootloader reads: the Image these lines build
measures 25,102,344 bytes against the 29,054,984 the same tree built with
ROCKNIX's filesystem and RAID lines (13.6% less), and the LZ4 the card boots,
13,018,031 against 15,343,305 (15.2% less). At the card's 17 MB/s that is
0.14 s of read, so the bootloader's segment gets shorter with the kernel's
trim as well as its own.

The kernel keeps, and why:

- **The HDMI controller.** It is the SP's mini-HDMI port (below, "The HDMI
  port"). The display needs its driver either way: the unit's tree enables
  `6000000.hdmi`, 0204's HDMI sound machine names it, and sun4i-drm's
  component walk follows tcon-top's HDMI ports to that node, so a tree with
  the node enabled and no driver leaves the display engine waiting for a
  component that never registers - no card1, no display, no frame.
- **exFAT**, because it is what the games partition is (`mkfs.exfat` in
  `board/px2/rootfs-overlay/etc/init.d/datapart`).
- **USB audio and USB HID**, because the USB-C port follows its ID pin and can
  be a host; the kernel keeps what that port can hold.
- **The fbdev client under DRM** (`DRM_FBDEV_EMULATION`), as the Pixel 2 and
  the R36S have it: a `/dev/fb0` nothing on this board opens, not a console,
  and it is one buffer at the display engine's probe.

### What the bootloader has left

The card sets `bootdelay=0` and no USB or network initialisation, boots
`Image.lz4`, and keeps an environment small enough to load in one read. The SP's U-Boot (U-Boot v2026.04's `anbernic_rg35xx_h700_defconfig` plus
`board/rg35xxsp/u-boot/u-boot-rg35xxsp.fragment`) already had most of it:

| Item | State | Evidence |
| --- | --- | --- |
| Boot delay | 0, and the prelude sets it again for an env saved on the card | `CONFIG_BOOTDELAY=0` in the fragment, `setenv bootdelay 0` in `boot-prelude.cmd` |
| EFI | not built | `CONFIG_EFI_LOADER=n` in the fragment |
| The kernel | `Image.lz4`, unpacked straight to `kernel_addr_r` | `boot-slot.cmd`; U-Boot reads the card at about 17 MB/s (`post-image.sh`), so the smaller file is the shorter read |
| USB | not enumerated: no `CONFIG_CMD_USB` and no `CONFIG_USB_STORAGE`, so the distro script's usb target is not built at all | U-Boot's `.config` |
| Network | compiled in (`NET`, `CMD_NET`, `CMD_DHCP`, `CMD_PXE`) but only reached when *both* slots fail to boot and the power-off after them does nothing: the distro script scans mmc0 first and `boot.scr` transfers control | `board/zyperos/start-tries.cmd` and `start-refused.cmd`, around `boot-slot.cmd` |
| Environment | `ENV_IS_IN_FAT`, 64 KiB, and no `uboot.env` on the card: the read is a FAT lookup that misses | `genimage.cfg`'s boot partition |

Nothing here is worth removing: the network code costs binary size and no boot
time (it runs only where the card has already failed to boot).

## What is done

| Part | State | Where |
| --- | --- | --- |
| Its profile: screen, buttons, chords, what it has | done, on the host; the glass is 70 x 52.5 mm, from the panel descriptors' 70 x 53, until a unit's lit area is measured | `src/device/rg35xxsp_profile.c` |
| Its core options | done, unmeasured | `src/device/rg35xxsp_coreopts.c` |
| Its handheld, for the tutorial, the Controls tab and Developer Tools | done, from Anbernic's pictures (every number an estimate, below, "Measurements") | `src/device/rg35xxsp_model.c`, `src/device/rg35xxsp_measures.h`, `src/tourdevice.c` (`SLAB_RG35XXSP`) |
| Desk mode and the Simulator | done | `tools/desk run --device rg35xxsp`, `ZyperSimulator --device rg35xxsp` |
| Its 3D model, for zyperos.com and the videos | done, from Anbernic's pictures, as a hand holds it: the lid open at 135 degrees, the SP leant back 50 | `tools/build-rg35xxsp-model.py`, `design/handhelds/models/rg35xxsp.glb` |
| Its kernel (7.2.0) and its two device trees | built; not started under ZyperOS on a unit | `plastron/buildroot/board/rg35xxsp/` |
| Its boot loader (TF-A and U-Boot) | built and committed; the unit's boot chain was timed under ROCKNIX only | `board/rg35xxsp/bootloader/`, `make -C plastron rg35xxsp-bootloader` |
| The launcher's device file and Diatom's port | built and checked on the host; not run on a unit | `src/device/rg35xxsp.c`, `diatom/port/rg35xxsp.c` (the Pixel 2's, with the SP's keys, GPU node and codec) |
| The buttons | the codes are the unit's tree's; not pressed under ZyperOS yet | `src/device/rg35xxsp_input.h`, below, "The face buttons' codes" |
| Sound | the H616 codec's route is set at the start; the volume window is unmeasured | `src/device/rg35xxsp_levels.h` |
| The headphone jack | not read: the tree has no detect line, so the image has no jackswitch | below, "The hardware" |
| Wi-Fi, the hotspot | on one unit (2026-12-24) it joined a home network, and the hotspot came up in 1.4 s. On another (2026-12-26, [Board 449](https://zyperos.com/board/449)) a phone joined that hotspot and used Wi-Fi File Transfer on it | `board/rg35xxsp/rg35xxsp.config` |
| Player 2 (NES and Super Nintendo), the Link Cable over Wi-Fi | built: p2d in the payload, the kernel's `INET_DIAG_DESTROY` for the link's cut; not tried | the profile's `player2` and `link_wifi`; below, "Player 2 and the Link Cable" |
| The charging screen, and a power-off with a charger in | built: lastoff reads the AXP717's `axp20x-usb`; not tried | `board/rg35xxsp/rootfs-overlay/etc/default/lastoff` |
| File Transfer over the USB cable | built: usbrole owns the cable's link (ROLE=device, LINK_GADGET: the kernel has no role switch, its PHY follows the ID pin), binds the gadget at each power-in and tells a computer from a charger in its 3 s probe; the launcher asks it. Not tried | `board/rg35xxsp/rootfs-overlay/etc/default/usbrole`, `src/device/rg35xxsp_usb.h` |
| Developer Tools' Power and USB page | the port's 5 V is `usb0-vbus` | the profile's `usb_5v` |
| HDMI | the picture goes to a TV on the port and back to the panel; no sound over HDMI yet | below, "The HDMI port" |
| Ports, PortMaster | common runtime, SP gamepad and portkeys; image and payload must pass their checks | `sd/rg35xxsp/device.sh` |
| Share Screen, Record Anywhere | built, not tried on a unit: `zycap` reads its DRM display, and the sign, the pill and the level bar over a port are on the cursor window | kernel patch 0165; `src/device/rg35xxsp_build.c` |
| Screen Colors, Night Mode | built, not seen on a unit: the LCD timing controller's gamma table. No Saturation | kernel patch 0164; the profile's `screen_colors` |
| Rumble | built: the joypad's motor on PWM channel 2, in MENU > Sound > Rumble and in games; not felt on a unit yet | the profile's `rumble`, `src/device/rg35xxsp_coreopts.c` |
| The second card (TF2), for games | built: cardslot in the image, two slots in the profile; not tried on a unit | `board/rg35xxsp/rootfs-overlay/etc/default/cardslot`, `src/device/rg35xxsp_profile.c` |
| The lid and its sleep | written, on, not tried on a unit | "The lid and sleep"; `src/lid.c`, `src/lidrun.c`, kernel patch 0054 |
| Bluetooth | not started | below, "What is left, in order" |
| A release: config/devices, the installer, zyperos.com | from 1.1.2 | `config/devices`, `res/update/min-system-rg35xxsp`, plastron's `make release-rg35xxsp`, `installer/src-tauri/src/cards.rs`, `site/devices.json` |

On the host, every screen can be seen as the RG35XX SP:

    make native
    build-native/zyperos --shot /tmp/home.png --device rg35xxsp
    build-native/zyperos --shot /tmp/tour.png --device rg35xxsp --tour menu 2000
    tools/desk run --device rg35xxsp

## The hardware

Every row names where the fact comes from and whether the unit measured it.
"From the unit's tree" means the decompiled ROCKNIX device tree the port was
written from; "chosen" means a value ZyperOS's tree or code sets, not a reading.

| Part | The fact | Source | Measured? |
| --- | --- | --- | --- |
| Panel | 640x480, RGB/DPI from tcon-lcd0; mode and init over a 3-wire SPI bus | `dts/README`; 2024.dts, from ROCKNIX's 0111 | the "plus" panel shows a picture on the unit; the "v2" panel is unverified |
| Panel bus | not `spi0`: `spi_lcd` is a bit-banged SPI-GPIO bus on PI8 (CS), PI9 (SCK), PI10 (MOSI); panel reset PI14 active-low, 3.125 MHz | the unit's decompiled tree; `dts/README` | yes, node by node against the unit's tree |
| Display engine | DE33: display-engine, mixer0, mixer1, tcon_top, tcon_lcd0 | `sun50i-h616.dtsi` plus the board's patch 0002 | the nodes match the unit's tree; no frame timed |
| GPU | Mali-G31 over Panfrost, the Pixel 2's path (KMS/DRM, GBM, EGL) | `src/device/rg35xxsp.c` header | no: GPU steps and their cost are unmeasured |
| Buttons | 17 GPIO keys in a polled joypad node, `amux-count 0`, poll 10 ms, rumble on PWM 2; no stick | `dts/README`; the unit's tree | codes read from the dtb, not pressed under ZyperOS; the driver is the Pixel 2's, from `board/px2/patches/linux` by reference (#624 is on main) |
| Volume | two keys of their own, PE1 (down) and PE2 (up), not a rocker axis | 2024.dts; `src/device/rg35xxsp_input.h` | unmeasured |
| Power key | the AXP717's `axp20x-pek`, which sends `KEY_POWER` | `dts/README`; `src/device/rg35xxsp.c` | no power-key event read under ZyperOS |
| Charge current | 1.472 A, the battery node's `constant-charge-current-max-microamp`, as Anbernic's own tree has it (1500 mA, on the AXP717's 64 mA steps); the 2024 tree's 1.024 A is the chip's reset value | `dts/README`; Anbernic's tree, as Knulli ships it | register 0x62 read on a unit: 0x10 (1.024 A) before, 0x17 (1.472 A) with this value in 1.1.2's tree |
| Wi-Fi | the RTL8821CS is on the board, so a missing `wlan0` is Wi-Fi off, not a missing adapter | `src/device/rg35xxsp.c` header | not tried |
| Lid | `gpio-keys-lid`, PE7, `SW_LID`, `wakeup-source` | the unit's tree; inherited from `sun50i-h700-anbernic-rg35xx-sp.dts` | read, and it puts the handheld to sleep; not tried on a unit |
| RTC | the SoC's RTC, inherited from `sun50i-h616.dtsi`; no board node of its own | `dts/README` (the file adds only what the chain does not) | unmeasured |
| PMIC / battery | the AXP717's charger and gauge (`axp20x-usb`, `axp20x-battery`), not the RK817's | `src/device/rg35xxsp.c` header | voltage, charge and `usb_type` unmeasured on the unit |
| Backlight | `pwm-backlight` on pwm0, PD28, 40,000 ns period; eight anchor levels expanded to 0..2499, default level 0; the launcher's twelve rungs | `dts/README`; `src/device/rg35xxsp_levels.h` | chosen, not measured: the levels, the default and the top are unverified |
| USB-C | follows its ID pin in the kernel (phy-sun4i-usb, `usb0_id_det-gpios` PI4; no USB role switch, no otg manager). usbrole owns the gadget's link and tells a computer from a charger | the 7.2 kernel's PHY and MUSB source; the built tree; `rg35xxsp_usb.h` | usbrole's probe waits 3 s; unmeasured on a computer |
| Headphone jack | Anbernic's product sheet shows a 3.5 mm jack on the bottom edge. The tree deletes the codec's `hp-det-gpios` (PI3, the Plus's jack detect), so no switch is read: the image has no jackswitch, and the launcher reads no jack (`RK_JACK 0`) | the product sheet; `dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts` | not tried: whether headphones play, and whether PI3 is the SP's jack detect |
| Sound | the SoC's H616 codec: "DAC Playback Volume", "Line Out Playback Volume", "Speaker Switch" | `src/device/rg35xxsp_levels.h` | volume levels unmeasured |
| Suspend | s2idle only, not tried on a unit ("The lid and sleep") | the boot firmware offers no deeper one | unmeasured |

### The HDMI port

The launcher and Diatom each draw on the first connected display with a mode,
so there is only one usable output. `device_display` (`sd/rg35xxsp/device.sh`) runs before both
start and before each launcher restart: only a connected TV reporting a mode
turns the panel and its backlight off. Otherwise it keeps or restores the panel.
An empty mode list does not count as a usable TV, even if the connector says
connected; an empty EDID alone does not disqualify a reported mode. A plug
updates the status alone, so the launcher writes `detect` once for each plug to
have the modes listed. The panel has no
hotplug pin, so `detect` leaves it disconnected once it has been off. The
launcher also checks for a cable change before SDL finds its connector.

A TV plugged in or taken out is the kernel's hotplug uevent
(`src/device/rg35xxsp_hdmi.h`). The launcher keeps its place and ends, a game
saves its state and ends as at a power-off, and `launch.sh` starts both again
on the other display. A TV plugged in while File Transfer moves files or a
download runs waits until they are done, the picture staying on the panel; one
taken out never waits, as nothing would show the picture. If the panel cannot
be turned off for a TV, the picture stays on the panel. Charging comes back to the charging screen. The mode
is the TV's preferred one up to 1920x1080 at 60 Hz (`src/outmode.h`, the same
rule on the DRM connector's modes in both programs), and the launcher's
4:3 canvas goes in its middle.

A port is a program of its own, and nothing runs `device_display` while one is
open: a cable plugged in or pulled then takes effect as the port ends, and
pulled from a TV that showed the port, it leaves the panel dark until then.

Sound stays on the speaker: nothing opens the HDMI sound card yet.

### The face buttons' codes

The caps decide what a button is, not the pads' names in the device tree. The
SP's tree inherits the vendor tree's names for two face pads, and those two are
the caps the other way round: the pad called "GPIO BTN-X" (PA3) sits under the
cap printed **Y**, and "GPIO BTN-Y" (PA2) under the cap printed **X**. The
tree's `linux,code` values used to follow those names, so the cap printed X
sent BTN_WEST (0x134) and anything reading the kernel's codes straight -
Diatom and every game behind it, not only the launcher - had X and Y
exchanged. The launcher answered the caps only because its table carried the
swap instead (commit f370d324), which left the codes wrong for everything else.

`board/rg35xxsp/dts` now gives the cap printed X BTN_NORTH (0x133) and the one
printed Y BTN_WEST (0x134) - the Linux positions, the pairing the R36S's table
has - and the launcher's table (`src/device/rg35xxsp_input.h`) follows the
codes again. The pad names stay as the vendor tree has them, since they name
the pad and not the cap.

That the names, not the caps, were the wrong ones is what the unit's presses
and ROCKNIX's own front end say. ROCKNIX's tree is where this joypad node came
from, and both its `es_input.cfg` and its RetroArch `H700 Gamepad` profile
(vendor 0x484b, product 0x14df: this joypad's ids) call the pad's BTN_WEST
button, the fourth of its keys in code order, **X**, and BTN_NORTH, the third,
**Y** - the same two answers as the launcher's table after f370d324. Anbernic's
A and B names disagree with their codes the same way, and there the caps are
what the launcher follows too. The codes are the unit's dtb's until a tester
presses them under ZyperOS (below, "For a tester with an RG35XX SP").

## The lid and sleep

**On, and not tried on a unit yet**: the profile's `lid` is `DEV_LID_SLEEPS`, so
that the owners of one can test it. A file named `lid-off.txt` at the top of the
card turns the sleep off from the next start (`sd/rg35xxsp/device.sh`): the
switch is then only read and logged.

What a shut lid does then (src/lid.h, src/lidrun.c):

- **The screen goes dark at once.** A game is paused, its save is written to
  the card and its state where leaving it would write it, before anything
  sleeps. A sleep that never wakes loses nothing. The time the lid is shut is
  not play time.
- **The handheld sleeps**, unless something is playing or running: music plays
  on in the dark with the lock on, and a download, a scrape, an update or a
  transfer ends first. File Transfer that is only on, with nobody connected,
  does not hold it. Off on its charger it stays awake and dark, as it is with
  the lid open, so taking the charger out turns it off.
- **A game that does not pause in five seconds** sleeps as it is, so that the
  handheld is not awake in a bag for it. The log says so, and again as the lid
  opens. It is saved the moment it does pause, and asked once more before a low
  battery turns the handheld off.
- **A switch that fails shut** leaves no dark handheld. POWER lights the
  screen, and three presses of the keys the lid covers in that light
  (`LID_LIT_KEYS`) say that somebody has it open. The log says that the switch
  is wrong, and the lid is left alone until the next start. Ten presses over a
  minute with no light do the same. One that reads shut from the start on is
  not listened to before it has read open once. Both are kept in
  `/tmp/zyperos_lid`, over a launcher that starts again.
- **With the picture on a TV the lid does nothing.** Shut, the handheld plays on
  there. A TV that goes with the lid shut starts the launcher again on the
  panel, dark, and it waits 15 seconds (`LID_START_MS`) before it sleeps, so a
  signal that dropped and is back is seen.
- **Opening it lights the screen**, opens the lock the lid put on, and the game
  goes on. A lock the player put on stays.
- **POWER with the lid shut only lights the screen**, for ten seconds. Held as
  MENU > Power Button has it, it turns the handheld off.
- **It turns itself off after five minutes** (the profile's `lid_off_s`), so a
  quick look comes back at once and a longer break costs no battery. The time
  runs from the lid, or from the end of the last thing that kept it awake: a
  song, a download, a transfer, a linked game. The next start opens the game
  where it was.
- **Only with the game proven saved.** Its save and its state must both be
  answered for. If not, it is asked once more, and if that fails too the
  handheld stays asleep and no time turns it off. That is a core that keeps no
  state, a full card, and a game that hangs.
  Auto Off does not count while the lid is shut.
- **Over a port the lid does nothing yet.** The launcher is not there then, and
  portkeys does not read the switch: the port runs on, its picture lit.
- **Below 5% battery** (`LID_LOW_PCT`) it turns off whatever else.
- **On the charger it sleeps on.** A power-off with a charger in is a restart
  into the charging screen, which draws more than the sleep, and the AXP717
  goes back to charging without a limit when it turns off (0x19 bit 1, reset
  with the system). The five minutes start as the charger comes out. With a
  Charge Limit set it looks every five minutes (`LID_LOOK_LIMIT_S`): the
  kernel's watch over the limit sleeps too, and looks again at each wake.
- **Off, the lid cannot start it.** The switch is on the H700's own pin PE7,
  which has no power then. The AXP717 starts for its POWER pin, for a charger
  or a battery put in, and for a low level on its IRQ pin (datasheet 6.5.4.2),
  and nothing in the tree joins the lid to one of them. So after five minutes
  the player opens the lid and presses POWER.

### The sleep itself

The kernel's s2idle: `mem` into `/sys/power/state`. The boot firmware offers no
deeper one (`/sys/power/mem_sleep` holds `[s2idle]` alone), so the memory and
the chip stay powered and the processors stop. What it takes:

- **The wakeup count.** The launcher reads `/sys/power/wakeup_count`, looks at
  the lid, and writes the count back before it asks. A lid opened in between
  makes the write or the sleep fail, and the launcher sees it open. The switch
  wakes the handheld only by its opening edge, so an opening missed here would
  leave it asleep, open.
- **A wakeup source that never ends** is not waited for: the kernel's read of
  the count has no end, and the launcher would hang in it. After five seconds
  the sleep is put off a minute, and the log names the source.
- **A wake with the lid still shut** (the charger, the clock, POWER) does not
  end the sleep: it looks at the battery and sleeps again. Ten sleeps in a row
  of under two seconds stop it for a minute, dark, with a line in the log.
- **The chip's watchdog stops for the sleep** (kernel patch 0054). It counts on
  while the processors stand still, and its 16 seconds would restart the
  handheld. The launcher's own watchdogs take a sleep for what it is and not
  for a launcher that hangs (src/wdog.h, src/hwdog.c).
- **The clock that wakes it** is the H616's own, `sun6i-rtc`. The PCF8563 has
  no interrupt in the tree.
- **POWER's press** is kept from the launcher by the kernel when it is what
  woke it, so it is read from the count of its interrupt (`axp20x-pek-dbf`).
- **The bounce** is the tree's, `debounce-interval = <300>`.

`make check-lid` holds the rules and the kernel's part against files, and
`make check-lidrun` the launcher's, over a handheld stood in for. Neither can
say that this board sleeps, wakes, or gets its panel, sound and Wi-Fi back.

### Proving it on a unit

First with `lid-off.txt` on the card, so that the lid is only watched. In the log (File Transfer >
**Download logs**, or `.userdata/rg35xxsp/logs/`):

    lid: watched only: shut, nothing sleeps
    lid: gpio-keys-lid at /dev/input/event2, open
    lid: the kernel's states "freeze mem", mem_sleep "[s2idle]", wakeup_count there, the clock that wakes it /sys/class/rtc/rtc1, POWER's interrupt come 0 times

1. Close and open the lid five times, slowly: `lid: closed` and `lid: opened`,
   once each time. One that never says `opened` must not be made to sleep.

Then without that file, and nothing on the card that is not kept
elsewhere:

2. On the shelf, close the lid for ten seconds and open it. The screen comes
   back, and the log says `lid: awake after`, with the kernel's count one
   higher.
3. The same for two minutes: longer than every watchdog. The handheld must not
   have restarted.
4. Close and open it at once, ten times. It never stays dark while open.
5. In a game, save in it, close the lid at once, open it a minute later. The
   game goes on, with picture and sound.
6. In a game, close the lid, then hold POWER until the power is cut. At the
   next start the game's save and its state are those of the close.
7. Lid shut, put the charger in and take it out. It stays dark, and opens
   normally. No `holds the handheld awake` in the log; the same with a
   computer on the cable.
8. Lid shut, press POWER: light for ten seconds, dark again.
9. Music on, close the lid: it plays on, the volume keys work, and opening the
   lid shows no lock.
10. A download on, close the lid: it ends, then the handheld sleeps.
11. After a sleep, Wi-Fi comes back by itself, and Bluetooth sound too.
12. In a game, lid shut for six minutes, then open: it is off. POWER starts it,
    and the game opens where it was. The log says `min with nothing to do:
    turning off`, and at the start `first frame` and `the first game runs`.
13. A download on, lid shut until six minutes after its end: it ended, and the
    handheld is off.
14. On the charger, lid shut for ten minutes: asleep, not off. Then below 10%
    with no charger, over a game: off, and the game's state is there.

What a sleep costs is not known. An hour of it, on a card
with the profile's time made longer, would say.

## Measurements

No RG35XX SP has been measured with calipers or a tape yet. The launcher's
drawing (`src/device/rg35xxsp_measures.h`, `rg35xxsp_model.c`) and the
site's 3D model (`tools/build-rg35xxsp-model.py`) are read from Anbernic's
own published pictures, so every number is an estimate:

| What | Value | Where it comes from |
| --- | --- | --- |
| Body, closed | 89 x 85 x 27 mm | Anbernic's listing (8.9 x 8.5 x 2.7 cm); the six views agree: their base comes out 84.8 deep at 89 wide |
| Open flat | 89 x 160.4 mm | the six views of the silver SP, front 444 px across, so 4.99 px a mm |
| Base, lid | 17.8 and 8.4 mm deep | the side views; together 26.2, the listing's 27 |
| Glass | 78.6 x 59.9 mm, its middle 44.0 over the hinge | the front view, the black of it |
| Lit area | 70 x 52.5 mm in the profile | both panel descriptors the kernel loads say 70 x 53 mm (whole mm; 70 at 4:3 is 52.5); the product sheet's line drawing gives 71.2 x 53.4 at the listing's width; not measured with calipers |
| Every key's place and size | `rg35xxsp_measures.h` | the front, side, top and back views, read along rows and columns; the product sheet names each key |
| Volume on the left, POWER and RESET on the right | | the product sheet and the side views |
| Where a side key is across its side, the hinge's barrel, the ports' depth | | guessed |

A volunteer with calipers replaces a number in `rg35xxsp_measures.h` and
says so beside it: the lit area's width and height first, then the body and
the keys' middles.

## A test card

### Building it

    make -C plastron rg35xxsp DEV_KEYS=

Needs Docker; the first build takes hours (the whole toolchain). It is the
Pixel 2's system with the SP's kernel and device trees, its launcher
(`src/device/rg35xxsp.c`, `DEVICE=rg35xxsp`) and Diatom port
(`diatom/port/rg35xxsp.c`), and writes `plastron/out/rg35xxsp-sdcard.img`.
`DEV_KEYS=` leaves out the SSH key a development image otherwise takes from
`plastron/local/authorized_keys`.

### Flashing it

Write `rg35xxsp-sdcard.img` to a microSD card with any program that writes disk
images, or `dd`. It erases the whole card.
Put it in **TF1**, with nothing in TF2. The first start adds the games
partition over the rest of the card and copies ZyperOS onto it, which takes a
few minutes.

### What it does differently from a release

- The kernel writes its messages on the serial port (`ttyS0`), not the screen
  (`loglevel=1` on its line, and `CONFIG_DRM_CLIENT_LOG` off), so a start that
  stops shows where with a serial adapter attached.
- `rg35xxsp-boot.txt` on the boot partition changes the start without building
  anything. Each line in it says what it does; a line starting with `#` is off.
- Its log names the device tree that booted (`rg35xxsp: model`), the kernel's
  line, and the kernel's own lines on the panel, the power chip and the card.
- Its version is a test one, so System Update offers it nothing.

### Switching panels

SP units come with one of two panels, and the card cannot tell which one a
unit has. With nothing set, it drives the "plus" panel, the one most units
have (and the port's own). ZyperOS Installer asks which one on its Board
step: keep **Plus panel**, and if the screen stays black, install again with
**V2 panel**. The installer writes `zy_panel=v2` into `rg35xxsp-boot.txt` on
the boot partition for you, and an Update keeps the panel the card already
has. The line it writes is the one under the file's example:

    #zy_panel=plus

The two names are `plus` and `v2`; anything else is the plus panel. The v2 tree
differs in the panel's first compatible string
(`anbernic,rg35xx-sp-v2-panel`); it is unverified on hardware, and a wrong
compatible loads a different panel firmware blob and gives a garbled screen
(`dts/README`).

### Where the pieces are

| Part | Where |
| --- | --- |
| The kernel's config and its trims | `board/rg35xxsp/linux-rg35xxsp.config`, `board/rg35xxsp/linux-rg35xxsp.fragment` |
| The kernel build and its fragment guard | `plastron/scripts/build-rg35xxsp-kernel.sh` |
| The device trees and the panel variants | `board/rg35xxsp/dts/`, `plastron/scripts/fetch-rg35xxsp-panels.sh` |
| The bootloader's config and boot text | `board/rg35xxsp/u-boot/`, `board/rg35xxsp/boot-prelude.cmd`, `board/rg35xxsp/boot-slot.cmd`, `board/rg35xxsp/rg35xxsp-boot.txt` |
| The start's inner edges | dmesg's `Run /init`, and the launcher's `boot: first frame` (`src/main.c`) |
| The card's own checks | `make check-rg35xxsp-boot check-rg35xxsp-features check-rg35xxsp-cable` |

## What is left, in order

1. **The buttons under ZyperOS.** The joypad driver is built - the Pixel 2's,
   taken from `board/px2/patches/linux` by reference now that #624 is on main -
   and 17 GPIO keys are described in the tree. The table and codes above are
   what it delivers; they are not measured until a tester presses each key.
2. **The lid and its sleep.** Written and on: "The lid and sleep" has the
   fourteen steps a unit goes through.
3. **The unmeasured hardware.** The GPU steps (whether Panfrost renders and
   what it costs), the volume window and the twelve brightness rungs (their
   top, their floor, the default of 0), and the AXP717's `usb_type` are all
   chosen or inherited, not read on the unit. The cable probe's 3 s wait is
   equally unmeasured on a real computer.
4. **The other H700 handhelds.** The SP has an image of its own
   (`rg35xxsp`), which ZyperOS Installer writes from 1.1.2. The other H700
   boards (RG35XX H, RG40XX H and V, RG CubeXX, RG28XX, RG34XX SP) need their
   own trees and profiles, as handhelds this image carries.
5. **The second card on a unit.** TF1 carries the system, and cardslot reads
   a card of games in TF2. No unit has run it yet. The games partition still
   grows over the rest of TF1 on the first start.

## For a tester with an RG35XX SP

What answers most of the questions below needs only a card, a computer and
calipers for the photos; nothing here writes to the device's own firmware.

### 1. Build and start the card

Build the test card (above, "A test card"), write it to TF1, and leave TF2
empty. Start the unit; if the screen stays black, install again with the V2
panel first (above, "Switching panels") before reporting anything.

### 2. The panel

- Say which panel the unit has, and which name made it show a picture:
  `plus` (the default) or `v2`.
- If neither works, photograph the screen and say whether it is black, white,
  or garbled, and at which point (before or after the first frame).

### 3. The buttons

Unlock Developer Mode (hold L2 and R2 together for five seconds on
About ZyperOS's first page), open Developer Tools (System's last row) > Buttons and
Input, press A to start its test, and press every key once, in this order:
UP, DOWN, LEFT, RIGHT, A, B, X, Y, L1, L2, R1, R2, SELECT, START, MENU, then
VOL- and VOL+, then POWER. The page lights each key on the drawing and shows
what the kernel sends for it.

- Take a photo of the page after each press, or say for each cap which code
  it shows. In particular, confirm that the cap printed **X** sends
  `BTN_NORTH` (0x133) and **Y** `BTN_WEST` (0x134), and that A is `BTN_EAST`
  and B `BTN_SOUTH`.
- Confirm that VOL+ and VOL- are two keys, not an axis.
- Confirm that POWER sends `KEY_POWER`; then hold POWER to see the power
  menu.

### 4. Logs back

- On the card: `zyperos-setup.txt` on the boot partition (the first start,
  written as it goes), and `.userdata/rg35xxsp/logs/` on the games partition
  (each start's `zyperos.log`).
- With File Transfer, once the screen and the keys work: **Download logs** on
  its page. Wi-Fi is on the board (RTL8821CS), so no adapter is needed.
  Both are in it.

### 5. Power behaviour

- Plug in a charger and say whether the charging screen appears and what it
  shows; unplug it and say whether it goes.
- With a computer's USB-C cable, open File Transfer and say whether the unit
  appears as a device, and whether the cable probe's 3 s wait is visible as a
  delay.
- Run the unit on battery from a full charge to its shutdown and report the
  percentage and voltage it reported at the end, and whether the AXP717's
  `usb_type` said what was plugged in.
- Close the lid and say what happens: nothing, a suspend, or a wakeup on
  opening. (It sleeps and wakes on opening is the expected answer.)
- Time three cold starts with a stopwatch, press to first ZyperOS frame, and
  give the median, plus `dmesg | grep 'Run /init'` and the launcher's
  `boot: first frame` line from each.

### 6. Player 2 and the Link Cable

Both go over the handheld's own Wi-Fi network, so start with that. Each step
says what to see. Stop at the first one that fails and send the logs.

1. **The hotspot.** MENU > Connections: turn Wi-Fi off. Open **Wi-Fi File
   Transfer**, point a phone's camera at the code and join. The page asks for
   the PIN on the phone. Leave the screen.
2. **Player 2 on the hotspot.** Start an NES game for two players. MENU >
   **Player 2** > **Phone**, and join with the phone's camera. The page says
   `Connected`, and the phone shows the game. Play five minutes: the phone's
   buttons move player 2, the picture keeps up, and the game's own speed and
   sound stay as they were. The same in a Super Nintendo game.
3. **Player 2 on your home Wi-Fi.** The same with both on that network.
4. **Off again.** **Player 2** > **Off**, then quit the game: Wi-Fi is as it was
   before, on or off.
5. **The Link Cable,** with a second ZyperOS handheld (each one with Wi-Fi) and
   a Game Boy game that links. Set **Core** to gambatte on both. The SP hosts and
   the other joins; then the other hosts and the SP joins. Both say
   `Linked with ...`, and a trade or a match goes through.
6. **The cut.** While linked, turn the other handheld off. The SP's game goes on
   after about six seconds: it does not stay frozen.

In the logs: the `hotspot:` lines, and for the Link Cable the `link:` lines,
`link: linked with ...` and, at step 6, `link: the game's link cut`.

### 7. Screen Colors and Night Mode

Kernel patch 0164 was written from Allwinner's driver and has not met a panel.
On a card with SSH, `R=$(ls -d /sys/kernel/debug/regmap/*lcd-controller* | head -1)`:

1. Night Mode on: the picture turns warm, towards yellow. Towards blue, the
   table's three colours are in the wrong order.
2. `grep -E '^0*(000|400|5fc|7fc):' $R/registers`: bit 30 of `000` is on, and
   the three entries are not all alike. The same after a game, after the lid
   has been closed for ten seconds, and after a restart. The launcher does not
   write a table again that the kernel says it has, so one lost by the chip
   stays lost until a setting changes.
3. Go through Screen Colors and look at the top of the picture at each change.
   The table is off while it is written, in the time between two frames; a
   flash of the plain colours in the first lines says that this is too short.

## What only a real RG35XX SP can answer

- Which panel each unit has and how the two are told apart beyond a black
  screen; whether the v2 tree is right at all.
- Whether the kernel's codes match the caps under ZyperOS (above, "The face
  buttons' codes"), and whether every one of the 17 keys and the two volume
  keys arrives.
- The first frame's timing: the three-segment budget, the stopwatch's median,
  and the two inner edges - all pending the unit run, none measurable on a
  build host.
- Whether Panfrost renders, and what the GPU steps cost.
- The brightness rungs (0..2499: the default 0, the top, and whether the panel
  is visible at the low end) and the volume window (where it is loud and where
  it distorts).
- When the AXP717 cuts the power itself, POWER held. The log of each start says
  it (`rg35xxsp: power chip 0x22 0x.. 0x26 0x14`). The last digit of 0x26
  counts: 4 to 7 is 6 s, as the datasheet has it at reset; 0 to 3 is 4 s; 8 and
  above is later still. It cuts there only with bit 1 of 0x22 set (its last
  digit 2, 3, 6, 7, a, b, e or f), which the factory decides. What another
  system wrote to 0x26 stays until the battery is taken off, so each unit's own
  log counts. hwdog only looks at a hold here
  (`BR2_PACKAGE_HWDOG_POWER_LOOK`): past 4 s it says so in the log, and at the
  end how long the hold was. Writing the card and turning off, as on the
  Pixel 2, comes once units have said 6 s or more.
- The AXP717's readings: `usb_type`, charge state, the gauge's percentages and
  the real cutoff.
- Whether the lid suspends and wakes the unit, and whether a computer on
  the USB-C cable is recognised as a device (the 3 s probe).
- That TF2 works as the second card: with a card of games in it, the launcher
  asks to add its games, and they start.
