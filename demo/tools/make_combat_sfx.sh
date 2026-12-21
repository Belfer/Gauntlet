#!/bin/sh
# Generates the weapon sounds that aren't blade scrapes, with ffmpeg:
#   Combat/whoosh_0..2.ogg  air whooshes for melee swings and dodges: three noise bands whose
#                           swells peak one after another, so the pitch seems to rise through the swing.
#   Combat/crossbow.ogg     a crossbow shot: a sharp release click, a short low string twang and
#                           a wooden thunk from the stock.
set -e
DIR="$(dirname "$0")/../assets/Audio/Combat"

# whoosh <out> <seed> <length> <peak1> <peak2> <peak3> <width>
whoosh() {
  env() { echo "exp(-pow((t-$1)/$2,2))"; }
  ffmpeg -y -hide_banner -loglevel error \
    -f lavfi -i "anoisesrc=color=pink:amplitude=0.9:seed=$2:d=$3:r=44100" \
    -f lavfi -i "aevalsrc='$(env $4 $7)':s=44100:d=$3" \
    -f lavfi -i "aevalsrc='$(env $5 $7)':s=44100:d=$3" \
    -f lavfi -i "aevalsrc='$(env $6 $7)':s=44100:d=$3" \
    -filter_complex "\
[0]asplit=3[a][b][c];\
[a]bandpass=f=320:width_type=q:w=1.2,volume=2.2[a1];[a1][1]amultiply[lo];\
[b]bandpass=f=750:width_type=q:w=1.4,volume=1.8[b1];[b1][2]amultiply[mid];\
[c]bandpass=f=1600:width_type=q:w=1.6,volume=1.2[c1];[c1][3]amultiply[hi];\
[lo][mid][hi]amix=inputs=3:normalize=0,highpass=f=120,afade=t=out:st=$(awk "BEGIN{print $3-0.05}"):d=0.05,alimiter=limit=0.9,volume=-7dB[out]" \
    -map "[out]" -ac 1 -ar 44100 -c:a libvorbis -q:a 4 "$DIR/$1"
}

whoosh whoosh_0.ogg 3 0.34 0.09 0.13 0.17 0.06
whoosh whoosh_1.ogg 5 0.30 0.08 0.11 0.15 0.05
whoosh whoosh_2.ogg 9 0.38 0.10 0.15 0.19 0.07

# Crossbow: click (bright noise, 15 ms), twang (falling 140 Hz plus an overtone, ~150 ms),
# thunk (low noise band, 60 ms).
TWANG="0.55*exp(-t*22)*sin(2*PI*140*t*(1+0.25*exp(-t*40)))+0.25*exp(-t*30)*sin(2*PI*283*t*(1+0.25*exp(-t*40)))"
ffmpeg -y -hide_banner -loglevel error \
  -f lavfi -i "anoisesrc=color=white:amplitude=1:seed=21:d=0.45:r=44100" \
  -f lavfi -i "aevalsrc='exp(-t*260)':s=44100:d=0.45" \
  -f lavfi -i "aevalsrc='$TWANG':s=44100:d=0.45" \
  -f lavfi -i "anoisesrc=color=brown:amplitude=1:seed=22:d=0.45:r=44100" \
  -f lavfi -i "aevalsrc='exp(-t*55)':s=44100:d=0.45" \
  -filter_complex "\
[0]highpass=f=2500,volume=1.4[n];[n][1]amultiply[click];\
[3]bandpass=f=220:width_type=q:w=1.5,volume=3[t];[t][4]amultiply[thunk];\
[click][2][thunk]amix=inputs=3:normalize=0,highpass=f=60,afade=t=out:st=0.38:d=0.07,alimiter=limit=0.9,loudnorm=I=-17:TP=-1.5:LRA=7[out]" \
  -map "[out]" -ac 1 -ar 44100 -c:a libvorbis -q:a 4 "$DIR/crossbow.ogg"

echo "wrote whooshes and crossbow to $DIR"
