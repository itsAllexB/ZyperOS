#!/bin/sh
# From Remotion's render of the 1.1.2 tour (Tour112, src/tour-112) to the
# files people see:
#
#   MASTER (outside the repository, for YouTube and creators): H.264 at a high
#     quality, the audio at -16 LUFS integrated, 2.5 dB true peak headroom, as
#     scripts/finish.sh makes the 1.0.5 tour's
#   WEB: the same at a web size for zyperos.com (CRF 21; Cloudflare Pages takes
#     25 MB a file at most, and the script stops above that)
#   POSTER: the README's poster (TourPoster112: frame 0 with a play button),
#     1280 pixels wide
#
# Both MP4s are limited range BT.709 (finish.sh says why), and each one's
# frame 0 is checked (not blank) and saved beside it as NAME-poster.jpg.
#
#   npx remotion render Tour112 out/tour-112/zyperos-1.1.2-tour-raw.mp4 --crf=6 --concurrency=4
#   sh video/scripts/finish-tour112.sh [DIR]      the three files in DIR (default out/tour-112)
#   sh video/scripts/finish-tour112.sh --install DIR
#     then puts DIR's web file at site/zyperos-tour.mp4 (https://zyperos.com/zyperos-tour.mp4)
#     and its poster at res/readme/tour-poster.jpg
set -eu
VIDEO=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$VIDEO/.." && pwd)
cd "$VIDEO"
if [ "${1:-}" = --install ]; then
	DIR=${2:?the folder the files were made in}
	cp "$DIR/zyperos-1.1.2-tour.mp4" "$ROOT/site/zyperos-tour.mp4"
	cp "$DIR/zyperos-1.1.2-tour-poster-play.jpg" "$ROOT/res/readme/tour-poster.jpg"
	ls -l "$ROOT/site/zyperos-tour.mp4" "$ROOT/res/readme/tour-poster.jpg"
	exit 0
fi
RAW="$VIDEO/out/tour-112/zyperos-1.1.2-tour-raw.mp4"
DIR=${1:-$VIDEO/out/tour-112}
MASTER="$DIR/zyperos-1.1.2-tour-master.mp4"
WEB="$DIR/zyperos-1.1.2-tour.mp4"
POSTER="$DIR/zyperos-1.1.2-tour-poster-play.jpg"
[ -f "$RAW" ] || { echo "no $RAW: npx remotion render Tour112 out/tour-112/zyperos-1.1.2-tour-raw.mp4 --crf=6" >&2; exit 1; }
mkdir -p "$DIR"

# The loudness, measured first (loudnorm's first pass), then applied exactly
stats=$(ffmpeg -hide_banner -nostats -i "$RAW" -af loudnorm=I=-16:TP=-2.5:LRA=11:print_format=json -f null - 2>&1 |
	sed -n '/^{/,/^}/p')
val() { printf '%s' "$stats" | sed -n "s/.*\"$1\" : \"\([^\"]*\)\".*/\1/p"; }
norm="loudnorm=I=-16:TP=-2.5:LRA=11:measured_I=$(val input_i):measured_TP=$(val input_tp):measured_LRA=$(val input_lra):measured_thresh=$(val input_thresh):offset=$(val target_offset):linear=true"
range="scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p"
tags="-color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +faststart"

ffmpeg -loglevel error -y -i "$RAW" -vf "$range" -c:v libx264 -preset slow -crf "${MASTER_CRF:-6}" -profile:v high \
	-af "$norm" -ar 48000 -c:a aac -b:a 320k $tags "$MASTER"
ffmpeg -loglevel error -y -i "$MASTER" -c:v libx264 -preset veryslow -crf "${WEB_CRF:-21}" -tune animation \
	-profile:v high -pix_fmt yuv420p -x264-params keyint=60 -c:a aac -b:a 128k $tags "$WEB"
[ "$(stat -f %z "$WEB")" -lt 26214400 ] || { echo "$WEB is over 25 MB (Cloudflare Pages' limit): raise WEB_CRF" >&2; exit 1; }

npx remotion still TourPoster112 "$DIR/poster-play.png" >/dev/null
ffmpeg -loglevel error -y -i "$DIR/poster-play.png" -vf scale=1280:-2 -q:v 3 "$POSTER"

for f in "$MASTER" "$WEB"; do
	printf '%s  %s MB  %s s\n' "$f" "$(( $(stat -f %z "$f") / 1048576 ))" \
		"$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f")"
done
ffmpeg -hide_banner -nostats -i "$WEB" -af ebur128=peak=true -f null - 2>&1 | sed -n '/Summary/,$p' | grep -E "I:|Peak:"
python3 "$VIDEO/scripts/check-first-frame.py" "$MASTER" "$WEB"
