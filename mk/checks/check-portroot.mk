CHECKS += check-portroot
#| a port's own root (`tools/portroot.c`, `src/portroot.h`): its / the image's squashfs under a
#| 256 MB tmpfs, an overlay in the port's mount namespace alone, so a game that asks / for room
#| before it saves is not told 0: the mounts it moves read from `/proc/self/mountinfo` as it would
#| be after its first pivot_root on an R36S (each of the old root's own once and in order, none on
#| them, none of the tmpfs's, escapes turned back, a bad line or a failed move stopping it) and
#| overlayfs found in `/proc/filesystems` only by its name (`tools/portroot-check.c`); the image
#| carries it in `/usr/lib/zyperos` where the device runs ports and `launch.sh` starts each port
#| through it; and on Linux as root (`sudo -n` where it may), around a shell: / an overlay of 256
#| MB with room in it, a file written in / there and gone after, every other mount there with its
#| type and options, /tmp the same folder, the working folder and the pid kept (it says it skipped
#| on a Mac or without the right)

check-portroot:
	@sh tools/portroot-check.sh
