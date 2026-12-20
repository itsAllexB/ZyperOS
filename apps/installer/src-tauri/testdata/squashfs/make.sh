#!/bin/sh
# The squashfs roots closed.rs's and squashfs.rs's tests read, made with the
# mksquashfs the Brick's image is made with (Buildroot's host squashfs, LZ4,
# as BR2_TARGET_ROOTFS_SQUASHFS4_LZ4 passes it), in plastron's builder:
#
#   docker run --rm -v plastron-work:/work:ro -v "$PWD":/out plastron-builder sh /out/make.sh
#
# Each is a root with the folders the lists sit in, a folder of 700 files
# (its listing more than one metadata block, an extended folder) and a 10 KB
# file over several 4 KB blocks:
#   v111.sqfs         the lists as 1.1.1's image has them (size, name on the
#                     card, SHA-256, URL), 128 KB blocks as the image's
#   v111-nofrag.sqfs  the same, 4 KB blocks, no fragments: every file in blocks
#   v111-plain.sqfs   the same, 4 KB blocks, nothing compressed
#   v110.sqfs         the lists as 1.0.6 to 1.1.0's images have them (size
#                     and plain name), word for word the published 1.1.0
#                     Brick image's
#   v105.sqfs         no lists: an image from before them, which carries its
#                     own copies
#   v111-gzip.sqfs    gzip, which the Brick's images never were
#   future.sqfs       lists in 1.1.1's form that name other files than any
#                     release so far: made-up bytes, whose sums and sizes the
#                     tests know (closed.rs's FUTURE)
set -eu
H=${HOST:-/work/release-output-brick/host}
MK="env LD_LIBRARY_PATH=$H/lib $H/bin/mksquashfs"
OUT=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
tree() {
	rm -rf "$W/$1"
	mkdir -p "$W/$1/usr/bin" "$W/$1/usr/lib/filler" "$W/$1/etc/zyperos"
	echo "version $1" > "$W/$1/etc/zyperos/system"
	i=0
	while [ $i -lt 700 ]; do printf 'filler %d\n' $i > "$W/$1/usr/lib/filler/f$(printf %03d $i)"; i=$((i + 1)); done
	i=0
	while [ $i -lt 400 ]; do printf 'line %04d of a file over several blocks\n' $i; i=$((i + 1)); done > "$W/$1/usr/bin/big.txt"
}
lists() {
	mkdir -p "$W/$1/usr/share/zyperos/closed"
	cat > "$W/$1/usr/share/zyperos/closed/pvr-ge8300.list"
}
mk() {
	src=$1 out=$2
	shift 2
	rm -f "$OUT/$out"
	$MK "$W/$src" "$OUT/$out" -noappend -processors 1 -nopad -all-root -mkfs-time 0 -all-time 0 -quiet -no-progress "$@"
}

tree v111
lists v111 <<'LIST'
8984 09aad21b26c0fefe-libEGL.so 09aad21b26c0fefe35cc010739a46822e1722fc31091cd87a51cd7ef3c688ca3 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libEGL.so
1449240 3208de84cd811c38-libGLESv2.so 3208de84cd811c38fa39c25d5dd7ccaded377608a5e3fb08df2bae2972d72084 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libGLESv2.so
722656 f22bf493799f7302-libGLES_CM.so f22bf493799f7302912dbb66b48a10b65d01641bd064ad4c870d4a786780b4ec https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libGLES_CM.so
352856 cae9835bc514ef15-libIMGegl.so cae9835bc514ef15b83a7c30ca0f989134110b6ccb45ba761e7d8962cd4b1251 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libIMGegl.so
627184 7b21d0437d8ca002-libsrv_um.so 7b21d0437d8ca00251595103bb5c1812b1a47ec8f7fd0b67776bc20889b755dc https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libsrv_um.so
843504 4aeac50dcbbd8d8c-libglslcompiler.so 4aeac50dcbbd8d8ce88e31f7f4159a497c1e322157a1ea982a51f8fb69316470 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libglslcompiler.so
1822552 1f3fc37aac597ec8-libusc.so 1f3fc37aac597ec89132dda290418192c10a2f545e72fa7a8c8fb20ac9f4676b https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libusc.so
36096 33cbe242f3f4b05e-libpvrNULL_WSEGL.so 33cbe242f3f4b05e9e990444fc2f2dd037cf92ccbf8f63f47d8355c0218a9e1b https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/libpvrNULL_WSEGL.so
118784 6f91fdeca61e4097-rgx.fw.22.102.54.38 6f91fdeca61e40976ed37f078870b6b8ad57b329cd0d94e0ff56945611cb6f59 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/libs/libgpu/ge8300/fbdev/glibc/lib64/firmware/rgx.fw.22.102.54.38
LIST
cat > "$W/v111/usr/share/zyperos/closed/xr829-firmware.list" <<'LIST'
2184 4912ad59f8fcdadb-boot_xr829.bin 4912ad59f8fcdadba8c10f2ace82f5dce3a4ac37d5e03e5cb814656ce53efff5 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/firmware/linux-firmware/xr829/boot_xr829.bin
312944 6220399dda4204f5-fw_xr829_bt.bin 6220399dda4204f5039de286ec92bc8792d10f278660634ce6abd815bb0ead99 https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/firmware/linux-firmware/xr829/fw_xr829_bt.bin
744 a504e3517d45b704-sdd_xr829.bin a504e3517d45b70404495c6a810fd04231a5d70143d9efac9ffd3de4caf14cdd https://raw.githubusercontent.com/CrealityTech/sonic_pad_os/7f37a7fbf4ad59907034715e3d967b9177de1cd4/package/firmware/linux-firmware/xr829/sdd_xr829.bin
175384 f702cd028538830b-fw_xr829.bin f702cd028538830b8c197c90efd76f6de278a04caec8d626d6625d32ab0669e4 https://raw.githubusercontent.com/knulli-cfw/knulli-linux/7dabcbbfaa93512530e99a130e40ab1e4166987a/board/allwinner/a133/fsoverlay/lib/firmware/fw_xr829.bin
LIST
mk v111 v111.sqfs -comp lz4 -b 131072
mk v111 v111-nofrag.sqfs -comp lz4 -b 4096 -no-fragments
mk v111 v111-plain.sqfs -no-compression -b 4096
mk v111 v111-gzip.sqfs -comp gzip -b 131072

tree v110
lists v110 <<'LIST'
8984 libEGL.so
1449240 libGLESv2.so
722656 libGLES_CM.so
352856 libIMGegl.so
627184 libsrv_um.so
843504 libglslcompiler.so
1822552 libusc.so
36096 libpvrNULL_WSEGL.so
118784 rgx.fw.22.102.54.38
LIST
cat > "$W/v110/usr/share/zyperos/closed/xr829-firmware.list" <<'LIST'
2184 boot_xr829.bin
174624 fw_xr829.bin
744 sdd_xr829.bin
312944 fw_xr829_bt.bin
LIST
mk v110 v110.sqfs -comp lz4 -b 131072

tree v105
mk v105 v105.sqfs -comp lz4 -b 131072

# A line as plastron's closed-files.sh list writes it, for made-up bytes
line() {
	sum=$(printf %s "$2" | sha256sum | cut -c1-64)
	echo "$(printf %s "$2" | wc -c | tr -d ' ') $(echo "$sum" | cut -c1-16)-$1 $sum https://example.invalid/closed/$1"
}
tree future
mkdir -p "$W/future/usr/share/zyperos/closed"
{
	line libEGL.so "egl, a later build"
	line rgx.fw.22.102.54.38 "gpu firmware, a later one"
} > "$W/future/usr/share/zyperos/closed/pvr-ge8300.list"
line fw_xr829.bin "wifi firmware, a later one" > "$W/future/usr/share/zyperos/closed/xr829-firmware.list"
mk future future.sqfs -comp lz4 -b 131072
rm -rf "$W"
ls -l "$OUT"/*.sqfs
