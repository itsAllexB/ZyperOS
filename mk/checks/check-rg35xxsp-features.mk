#@ skips: mac
CHECKS += check-rg35xxsp-features
#| the RG35XX SP's own: its 8%/10% default brightness on its 0..2499 ladder, the H616 codec's
#| "DAC Playback Volume" and its window, the DAC, line-out and speaker switches, its own
#| asound.conf, the codec node's headphone switch deleted, the battery's 1.472 A charge current in its
#| device tree, the lid's 300 ms debounce in the tree, the chip's watchdog stopped for a sleep and the
#| clock that wakes it in the kernel, wpa_supplicant/hostapd/alsa-lib/dropbear in its board config, and the
#| launcher's codec route on the PREPROCESSED source (a comment or a dead #if cannot satisfy it). Diatom's
#| is check-diatom-ports'.
