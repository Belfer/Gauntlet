#!/bin/sh
# Generates the looping dungeon ambience (game/assets/Audio/Music/dungeon_ambience.ogg) with ffmpeg.
# Tones use frequencies with a whole number of cycles in 40 s, and the wind noise is crossfaded
# across the loop point, so the track loops without a click.
set -e
OUT="$(dirname "$0")/../game/assets/Audio/Music/dungeon_ambience.ogg"
LEN=40

TONES="0.16*sin(2*PI*55*t)*(0.7+0.3*sin(2*PI*0.05*t))\
+0.10*sin(2*PI*82.5*t)*(0.6+0.4*sin(2*PI*0.075*t+1))\
+0.07*sin(2*PI*110*t)*(0.5+0.5*sin(2*PI*0.025*t+2))\
+0.04*sin(2*PI*164.8*t)*(0.5+0.5*sin(2*PI*0.1*t+4))"

ffmpeg -y -hide_banner -loglevel error \
  -f lavfi -i "aevalsrc='$TONES':s=44100:d=$LEN" \
  -f lavfi -i "anoisesrc=color=brown:amplitude=0.5:seed=7:d=$((LEN + 3)):r=44100" \
  -filter_complex "\
[1]lowpass=f=320,highpass=f=40,volume=0.6,asplit=2[n1][n2];\
[n1]atrim=0:$LEN,asetpts=PTS-STARTPTS,afade=t=in:d=3[body];\
[n2]atrim=$LEN:$((LEN + 3)),asetpts=PTS-STARTPTS,afade=t=out:d=3[tail];\
[body][tail]amix=inputs=2:duration=first:normalize=0[wind];\
[0][wind]amix=inputs=2:duration=first:normalize=0,alimiter=limit=0.7[out]" \
  -map "[out]" -ac 1 -c:a libvorbis -q:a 3 "$OUT"

echo "wrote $OUT"
