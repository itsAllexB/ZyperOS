#!/bin/sh
# Build the PSP shelf's core, ppsspp_libretro.so, and the files it reads from
# Bios/PPSSPP (PPSSPP's assets/: the PSP's fonts in flash0, the VFPU tables,
# the game fixes in compat.ini, the system dialogs' languages and atlas).
#
# PPSSPP v2.0.2, its newest release (2026-12-22). The core here was v1.20.4
# until 1.1.2, the release ROCKNIX's libretro core (ppsspp-lr) and ArkOS's
# standalone PPSSPP pinned then and the base Deadstation Portable (the
# Brick's PSP emulator) is cut from. Every RK3326 system runs the PSP on
# PPSSPP; ROGUE OS, ROCKNIX, Knulli and ArkOS each run it standalone by
# default. ZyperOS runs its libretro core in Diatom, which gives a core
# OpenGL ES in its GPU frames (diatom/src/hw.c).
#
# What v2.0 changed under this build (each read in its source):
# - The ARM64 JIT of v1.20.4 is gone (66d7975e7f, "Remove the legacy (non-IR)
#   x86-64 and ARM64 JITs"): ppsspp_cpu_core = JIT is the IR-based ARM64 JIT
#   now (Core/MIPS/ARM64/Arm64IRJit.cpp).
# - FFmpeg (the PSP's movies and some of its sound) is no longer a submodule
#   of prebuilt static libraries: the part of FFmpeg 3.0.2 that PPSSPP uses
#   is in its tree (ext/ffmpeg) and CMake builds it (ext/ffmpeg-build), with
#   every assembly path off, so its H.264 is C on every CPU. USE_FFMPEG=ON
#   with USE_SYSTEM_FFMPEG=OFF is that copy: plastron has no FFmpeg.
# - With PSP firmware in Saves/PSP/NAND the core loads the firmware's own
#   modules for some libraries (Core/HLE/HLE.cpp, HLECheckModuleAvailability)
#   and boots the PSP's menu from flash0/vsh/module/vshmain.prx; and a game
#   disc that carries a firmware update has it installed there as the game
#   boots (Core/Util/PSARUnpack.cpp, AutoInstallFirmwareFromDisc, on by
#   default). ZyperOS ships no firmware.
#
# The flags are ROCKNIX's ppsspp-lr OpenGL ES set without its Vulkan and
# Wayland (the Pixel 2 has neither in Diatom): USING_GLES2, the one OpenGL ES
# build PPSSPP has (it uses OpenGL ES 3 when the context is 3.x, and Mesa's
# Mali is allowed it, Common/GPU/OpenGL/GLFeatures.cpp), FBDEV without EGL,
# the libretro core. And ROCKNIX's two build patches as compiler flags:
# -Ofast -fno-tree-slp-vectorize, -mno-outline-atomics (the Cortex-A35 has no
# LSE atomics, so the inline LL/SC loops are what it runs anyway), with the
# RK3326's CPU, -mcpu=cortex-a35.
#
# The source is PPSSPP's git tree at the release's commit with its
# submodules, at the commits the tree records: git checks every object by its
# hash, so the commit names all of it. The build itself reads nothing from
# the network. Seven patches of ours, and mk/core-stamp.sh holds the core to
# them (each patch says why):
#   mk/patches/ppsspp-context-null.patch    no ContextDestroy on the context
#                                           retro_unload_game deleted (every
#                                           PSP quit crashed Diatom)
#   mk/patches/ppsspp-panfrost-blit.patch   framebuffer copies are blits on
#                                           Panfrost, which copies images on
#                                           the CPU after waiting for the GPU
# and the late skip the Nintendo DS has, from the same signal of Diatom's:
#   mk/patches/ppsspp-frontend-frameskip.patch
#                                           a frame the frontend will not
#                                           show (late, under frameskip=late,
#                                           or passed over in fast forward)
#                                           is left undrawn, never two in a
#                                           row (ppsspp_frontend_frameskip,
#                                           auto by default)
# and the OpenGL ES 3 calls on the TrimUI Smart Pro and Brick, whose EGL
# (Imagination's 1.4, for the GE8300) has none of them, so that v2.0 drops
# to OpenGL ES 2.0 on their 3.2 context:
#   mk/patches/ppsspp-gl3-frontend-procs.patch
#                                           the core asks the frontend
#                                           (hw_render.get_proc_address) for
#                                           its OpenGL ES 3 calls, not EGL
# and the XMB, the menu of a PSP firmware the player's own game disc
# brought (above), which the launcher lists on the PSP shelf (DESIGN.md
# 11.87). Each is written as PPSSPP could take it, in its libretro front
# end, and does what its app does; PPSSPP's pull request #23627, open on
# 26 December 2026, has the first and part of the second, and when it is in
# a release those parts go from here:
#   mk/patches/ppsspp-xmb-boot.patch        a game picked in the XMB starts,
#                                           and goes back to it: the boot
#                                           the XMB asks for is taken, as the
#                                           app and headless take it; no
#                                           save states in that session
#   mk/patches/ppsspp-xmb-games-folder.patch
#                                           the XMB lists the games of the
#                                           folder the frontend names
#                                           (Diatom's browse=), not of
#                                           Bios/PPSSPP, and Saves/PSP/GAME,
#                                           where it reads its list, is made
#                                           when the XMB starts
#   mk/patches/ppsspp-xmb-registry.patch    what the XMB's settings change
#                                           is kept, in Saves/PSP/SYSTEM/
#                                           ppsspp_registry.ini
#
# The eleven other patches v1.20.4 was built with are not needed on v2.0.2.
# PPSSPP has these itself now (the commit named is in v2.0.2):
#   ppsspp-audio-thread     00f5f4fc90, the sound buffer under a lock (held
#                           across the frontend's callback, where ours
#                           swapped two buffers), and b71fbaeb5c, a block
#                           converted straight into it
#   ppsspp-serialize-size   c42a3f070a took START_REQUESTED out of the
#                           emulation thread's states, and since b71fbaeb5c
#                           retro_run starts a thread the measure left paused
#   ppsspp-boot-unload      d3f33d96d3 (PSP_Shutdown joins the loader) and
#                           715c13dcba (unload and reset let a boot finish)
#   ppsspp-gl-draw-range    eb2f5dfc61, glDrawRangeElements with the range
#   ppsspp-gl3-fallback     2b9d556772, ES 2.0 when the ES 3 calls are missing
#   ppsspp-copy-caps        33a9c97ff1, the copy offered with the extension
#                           whose call the build loads
#   ppsspp-tc-float-bounds  cae707764a, the bounds of through-mode float UVs
#                           kept after the decode (UpdateFloatThroughBounds)
#   ppsspp-vfpu-dot         649561764d and 4dedfa2b8b, the exact dot product
#                           in NEON (vfpu_dot_neon), and 3e1198bf22, in the
#                           JIT's own code
# and these were written for code v2.0 removed or rewrote:
#   ppsspp-vfpu-jit         Core/MIPS/ARM64/Arm64CompVFPU.cpp is gone with
#   ppsspp-jit-blocks       Core/MIPS/ARM64/Arm64Jit.cpp, the old JIT's
#   ppsspp-vertex-pairs     the ARM64 vertex decoder JIT it rewrote changed
#                           under it (NaNs and infinities cleaned out of
#                           positions, e6185ba6bb; morph steps compiled,
#                           f28896e1ed), so its pair loops would no longer
#                           give the one-vertex loop's bytes. Not ported: it
#                           needs its pair steps redone against the new
#                           one-vertex steps, checked byte for byte, and a
#                           measured gain on v2.0.2 (research/ppsspp-2.0.md)
# mk/ppsspp-copy-check.py, after cmake, still refuses a tree that offers the
# framebuffer copy with an extension whose call it does not load.
#
# In mk/cmake-cores.Dockerfile, Debian bullseye's g++ 10 and CMake.
# SOURCE_DATE_EPOCH is the release's date: the libpng PPSSPP bundles writes
# the time it was built into the core (__DATE__ and __TIME__, which GCC takes
# from it), and two builds an hour apart differed in nothing else. Checked
# as the other OpenGL ES cores are: no unversioned undefined symbol but
# OpenGL ES's and EGL's own (it would not dlopen), then against the sha256s
# here, the core's and the assets' (every file's sha256, in path order).
#
#   vendor/cores/ppsspp_libretro.so
#   vendor/ppsspp/                  assets/, as PPSSPP ships it; mk/payload.sh
#                                   ships it as ZyperOS/ppsspp and launch.sh
#                                   puts it in Bios/PPSSPP
#
# Usage: mk/build-ppsspp.sh [work dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
WORK=${1:-/tmp/zyperos-ppsspp}
PIN=facf1f401c5fe1cf56c66463352c80ec1f2f7419   # hrydgard/ppsspp v2.0.2
EPOCH=1797962720                               # v2.0.2's commit time
SHA=b288d3ffd42d89cf20e061bb77a28569fb854d5b388aeb4b39bb42f62322b4b3
DATA_SHA=913d1e4bc8af6af1553db313237a47f0ac18e9fe63f7597e5b11352ecefde281
# What the libretro core builds from (OpenXR's SDK and miniupnp for their
# headers alone: Common/VR and Core/Util/PortManager.h include them on every
# platform, UPnP off). Left out: the test suites, Discord's (off), macOS's
# SDL, the web debugger's page, Android's Adreno tools and oboe, FreeType,
# which only AtlasTool links (ext/CMakeLists.txt), and nanosvg, which nothing
# in this build includes (a build without the two is the same core, byte for
# byte). FFmpeg and naett are no longer submodules
SUBMODULES='libretro/libretro-common ext/armips ext/glslang ext/SPIRV-Cross
ext/rapidjson ext/zstd ext/cpu_features ext/rcheevos ext/libchdr
ext/lua ext/aemu_postoffice ext/OpenXR-SDK ext/miniupnp'

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v git    >/dev/null || { echo "need git" >&2; exit 1; }
docker build --platform linux/arm64 -q -f "$ROOT/mk/cmake-cores.Dockerfile" -t zyperos-cmake-cores "$ROOT/mk" >/dev/null

SRC="$WORK/ppsspp"
mkdir -p "$WORK"
[ -d "$SRC/.git" ] || git clone -q --no-checkout https://github.com/hrydgard/ppsspp.git "$SRC"
git -C "$SRC" cat-file -e "$PIN^{commit}" 2>/dev/null || git -C "$SRC" fetch -q origin "$PIN"
git -C "$SRC" -c advice.detachedHead=false checkout -q --force "$PIN"
git -C "$SRC" clean -q -dffx
[ "$(git -C "$SRC" rev-parse HEAD)" = "$PIN" ] || { echo "!! PPSSPP is not at $PIN" >&2; exit 1; }
# shellcheck disable=SC2086
git -C "$SRC" submodule update -q --init --force --depth 1 --recursive -- $SUBMODULES
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-context-null.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-panfrost-blit.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-frontend-frameskip.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-gl3-frontend-procs.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-xmb-boot.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-xmb-games-folder.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-xmb-registry.patch"

docker run --rm --platform linux/arm64 -v "$SRC:/src" -v "$ROOT/mk:/mk:ro" -e SOURCE_DATE_EPOCH="$EPOCH" \
	zyperos-cmake-cores bash -c '
set -e
FLAGS="-Ofast -fno-tree-slp-vectorize -mno-outline-atomics -mcpu=cortex-a35"
mkdir -p /tmp/b && cd /tmp/b
cmake /src -DCMAKE_BUILD_TYPE=Release -DLIBRETRO=ON -DFORCED_CPU=aarch64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_CXX_FLAGS="$FLAGS" \
	-DUSING_GLES2=ON -DUSING_FBDEV=ON -DUSING_EGL=OFF \
	-DVULKAN=OFF -DUSE_VULKAN_DISPLAY_KHR=OFF -DUSING_X11_VULKAN=OFF -DUSE_WAYLAND_WSI=OFF \
	-DUSE_FFMPEG=ON -DUSE_SYSTEM_FFMPEG=OFF -DBUILD_SHARED_LIBS=OFF \
	-DANDROID=OFF -DWIN32=OFF -DAPPLE=OFF -DUNITTEST=OFF \
	-DSIMULATOR=OFF -DHEADLESS=OFF -DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF \
	> cmake.log 2>&1 || { tail -30 cmake.log >&2; exit 1; }
# A framebuffer copy offered only with an extension whose call the core
# loads (mk/ppsspp-copy-check.py: the Brick and Smart Pro called address 0)
python3 /mk/ppsspp-copy-check.py /tmp/b || exit 1
make -j3 ppsspp_libretro > make.log 2>&1 ||
	{ grep -E -B2 -A6 "error:|Error [0-9]|undefined reference" make.log | head -60 >&2; exit 1; }
so=$(find . -name ppsspp_libretro.so | head -1)
strip --strip-unneeded $so
# OpenGL ES, EGL and zlib functions are unversioned and come from
# libGLESv2, libEGL and libz, which the core names (NEEDED) and plastron
# has; anything else would not resolve
Z=" (gl|egl)[A-Z]| (adler32|crc32|deflate|inflate|gz|compress|uncompress|zError|zlibVersion)"
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -Evc "$Z")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -Ev "$Z" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
! readelf -d $so | grep -q "libGL\." || { echo "!! $so links desktop OpenGL" >&2; exit 1; }
cp $so /src/ppsspp_libretro.so
'
SO="$SRC/ppsspp_libretro.so"
GOT=$(shasum -a 256 "$SO" | cut -d' ' -f1)
GOT_DATA=$(cd "$SRC/assets" && find . -type f ! -name .git | LC_ALL=C sort |
	while IFS= read -r f; do shasum -a 256 "$f"; done | shasum -a 256 | cut -d' ' -f1)
if [ "$GOT" != "$SHA" ] || [ "$GOT_DATA" != "$DATA_SHA" ]; then
	echo "!! ppsspp sha256 $GOT, expected $SHA" >&2
	echo "!! ppsspp assets sha256 $GOT_DATA, expected $DATA_SHA" >&2
	echo "  The toolchain image or the source changed. Verify the core, then" >&2
	echo "  update SHA and DATA_SHA here." >&2
	exit 1
fi
mkdir -p "$ROOT/vendor/cores"
cp "$SO" "$ROOT/vendor/cores/ppsspp_libretro.so"
rm -rf "$ROOT/vendor/ppsspp"
mkdir -p "$ROOT/vendor/ppsspp"
( cd "$SRC/assets" && find . -type f ! -name .git | LC_ALL=C sort |
	while IFS= read -r f; do mkdir -p "$ROOT/vendor/ppsspp/${f%/*}"; cp "$f" "$ROOT/vendor/ppsspp/$f"; done )
echo "$PIN" > "$ROOT/vendor/ppsspp/.pin"
echo "  built  ppsspp ($PIN)"
echo "  sha256 $GOT"
# Which patches are in it, for mk/payload.sh to hold it to (mk/core-stamp.sh)
sh "$ROOT/mk/core-stamp.sh" write ppsspp
