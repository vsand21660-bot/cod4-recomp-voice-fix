#!/bin/bash
# encode.sh <name> <start s> <length s>: raw/<name>.mp4 -> <name>.mp4 (H.264, 1920x1080, 60 fps, no audio: the full-quality
# video, uploaded under the README clip) and <name>.avif (the clip itself: an animated AVIF of one loop, 960x540, 30 fps,
# AV1 by libaom), then the AVIF checked (check_clip.py) against the frames it was made from: that check's status is the script's.
# See tools/readme_clips/README.md for why AVIF and these settings.
# Environment: FFMPEG (ffmpeg, with libx264, libaom and libzimg), CLIPS (the folder with raw/, default .), SRC (the raw's name when
# not <name>), AVIF_ONLY=1 (keep <name>.mp4, make the AVIF from it: the recordings are not kept after a clip is cut, so start and
# length are not used), VF (filters before the rate and the scaling, e.g. a fade; not with AVIF_ONLY, the MP4 has it),
# AVIF_MB (6.5: the AVIF's size limit in 10^6 bytes: the crf is raised by 2 until it fits), AVIF_CRF (26: the first crf),
# AVIF_W, AVIF_H (960, 540), AVIF_FPS (30), AVIF_CPU (6: libaom's speed; 4 took four times as long in a test), AVIF_THREADS (8),
# MATRIX (470bg: the colour matrix of the recording, zscale's name for what Android's screenrecord writes),
# TARGET_MB, MAXRATE, CRF, W, H (the MP4's: 9.3 MB, which keeps it under the 10 MB GitHub's web editor takes, derived from it, 23, 1920x1080).
set -e
T=$(cd "$(dirname "$0")" && pwd)
F=${FFMPEG:-ffmpeg}
PY=${PYTHON:-python}
cd "${CLIPS:-.}"
n=$1; ss=$2; t=$3
if [ -n "$AVIF_ONLY" ]; then
  src=$n.mp4; cut=(); pre=
else
  src=raw/${SRC:-$n}.mp4; cut=(-ss "$ss" -t "$t"); pre=${VF:+$VF,}
  MR=${MAXRATE:-$(awk "BEGIN{printf \"%d\", ${TARGET_MB:-9.3}*8000/$t}")k}
  "$F" -v error -y "${cut[@]}" -i "$src" -an -vf "${pre}fps=60,scale=${W:-1920}:${H:-1080}:flags=lanczos,format=yuv420p" -c:v libx264 -preset slow -crf ${CRF:-23} -maxrate $MR -bufsize $(awk "BEGIN{printf \"%d\", ${MR%k}*2}")k -profile:v high -movflags +faststart $n.mp4 </dev/null
fi
# BT.601 data (a recording's) is converted to BT.709, the matrix every browser assumes for an AVIF labelled so: only the
# matrix, the primaries and the transfer stay what they are (an AVIF with 601 data labelled 709 has its green 2.6 levels low).
vf="${pre}fps=${AVIF_FPS:-30},zscale=w=${AVIF_W:-960}:h=${AVIF_H:-540}:filter=lanczos:matrixin=${MATRIX:-470bg}:matrix=709:primariesin=709:primaries=709:transferin=709:transfer=709:rangein=limited:range=limited,format=yuv420p"
limit=$(awk "BEGIN{printf \"%d\", ${AVIF_MB:-6.5}*1000000}")
crf=${AVIF_CRF:-26}
while :; do
  "$F" -v error -y "${cut[@]}" -i "$src" -an -vf "$vf" -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv \
    -c:v libaom-av1 -crf $crf -b:v 0 -cpu-used ${AVIF_CPU:-6} -row-mt 1 -threads ${AVIF_THREADS:-8} -f avif $n.avif </dev/null
  size=$(wc -c < $n.avif)
  echo "$n.avif: crf $crf, $size bytes"
  [ "$size" -le "$limit" ] && break
  crf=$((crf + 2))
  [ $crf -le 50 ] || { echo "encode.sh: over $limit bytes even at crf 50" >&2; exit 1; }
done
ls -l $n.mp4 $n.avif </dev/null
if [ -n "$AVIF_ONLY" ]; then
  "$PY" "$T/check_clip.py" $n.avif $n.mp4 --ffmpeg "$F"
else
  "$PY" "$T/check_clip.py" $n.avif "$src" --ss "$ss" --t "$t" --vf "$VF" --ffmpeg "$F"
fi
