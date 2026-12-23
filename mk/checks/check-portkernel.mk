CHECKS += check-portkernel
#@ handhelds
#| the kernel of each handheld in config/handhelds whose ZyperOS runs ports (`HAS_PORTS=1` in its
#| `sd/<device>/device.sh`; a handheld another's image carries, a line "id image" there, by that
#| image's folder and flavor) mounts PortMaster's runtimes, squashfs files on the card that a port mounts through a loop
#| device: `BLK_DEV_LOOP`, `SQUASHFS` and `SQUASHFS_ZLIB` (gzip, mksquashfs's default and the
#| Westonpack runtime's) set in so many words, the last word on each, in the config its kernel is
#| built from, found from its plastron flavor as `tools/kernelcfg.sh` finds it for every kernel
#| check (on the A133, `<board>_defconfig` as the Brick's kernel patches and then the board's own
#| leave it; else the custom config its Buildroot config names with the kernel fragments over it:
#| the Pixel 2's `linux.config`, the R36S's with its fragment); and makes a port's own root
#| (`tools/portroot.c`: the image's squashfs under a tmpfs, so a game asking / for room is not
#| told 0): `OVERLAY_FS`, `TMPFS` and `TMPFS_XATTR` the same way, and the Pixel 2's fragment of
#| changes says `CONFIG_OVERLAY_FS=y`; a device with ports and no config found fails; and the
#| Brick's patches as 1.1.1-rc.11 built its kernel (without loop since the trim, and squashfs with
#| LZ4 alone) fail on those two, and its patches before 0066 on overlayfs and tmpfs's xattrs; and
#| where ports rumble on a plain motor line (`pkdev_motor`), the A133's uinput has the later kernels'
#| code for a pad with force feedback that goes away, which hangs a 4.9 kernel

check-portkernel:
	@sh tools/portkernel-check.sh
