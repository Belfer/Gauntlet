#!/bin/sh
# Generates the looping dungeon ambience (demo/assets/Audio/Music/dungeon_ambience.ogg) with ffmpeg:
# a low drone, a deep rumble, a soft, dark cave wind and
# sparse water drips with a short cave echo. Tones and swells use whole numbers of cycles in 40 s,
# and the noise is crossfaded across the loop point, so the track loops without a click.
set -e
OUT="$(dirname "$0")/../assets/Audio/Music/dungeon_ambience.ogg"
LEN=40

TONES="0.16*sin(2*PI*55*t)*(0.7+0.3*sin(2*PI*0.05*t))\
+0.10*sin(2*PI*82.5*t)*(0.6+0.4*sin(2*PI*0.075*t+1))\
+0.07*sin(2*PI*110*t)*(0.5+0.5*sin(2*PI*0.025*t+2))\
+0.05*sin(2*PI*220*t)*(0.4+0.6*sin(2*PI*0.05*t+3))\
+0.04*sin(2*PI*164.8*t)*(0.5+0.5*sin(2*PI*0.1*t+4))"

# Drips: short pings whose pitch falls as they ring, at fixed times inside the loop.
DRIPS="0.4*between(t,3.1,3.1+0.3)*exp(-max(t-3.1,0)*28)*sin(2*PI*1450*(t-3.1)*(1+0.5*exp(-max(t-3.1,0)*30)))+0.4*between(t,7.9,7.9+0.3)*exp(-max(t-7.9,0)*28)*sin(2*PI*1820*(t-7.9)*(1+0.5*exp(-max(t-7.9,0)*30)))+0.4*between(t,12.4,12.4+0.3)*exp(-max(t-12.4,0)*28)*sin(2*PI*1300*(t-12.4)*(1+0.5*exp(-max(t-12.4,0)*30)))+0.4*between(t,15.0,15.0+0.3)*exp(-max(t-15.0,0)*28)*sin(2*PI*2100*(t-15.0)*(1+0.5*exp(-max(t-15.0,0)*30)))+0.4*between(t,19.6,19.6+0.3)*exp(-max(t-19.6,0)*28)*sin(2*PI*1600*(t-19.6)*(1+0.5*exp(-max(t-19.6,0)*30)))+0.4*between(t,24.2,24.2+0.3)*exp(-max(t-24.2,0)*28)*sin(2*PI*1380*(t-24.2)*(1+0.5*exp(-max(t-24.2,0)*30)))+0.4*between(t,27.5,27.5+0.3)*exp(-max(t-27.5,0)*28)*sin(2*PI*1950*(t-27.5)*(1+0.5*exp(-max(t-27.5,0)*30)))+0.4*between(t,31.8,31.8+0.3)*exp(-max(t-31.8,0)*28)*sin(2*PI*1500*(t-31.8)*(1+0.5*exp(-max(t-31.8,0)*30)))+0.4*between(t,35.6,35.6+0.3)*exp(-max(t-35.6,0)*28)*sin(2*PI*1750*(t-35.6)*(1+0.5*exp(-max(t-35.6,0)*30)))"

# A slow swell for the wind: 2 and 3 cycles in 40 s.
SWELL="0.55+0.30*sin(2*PI*0.05*t)+0.15*sin(2*PI*0.075*t+1.7)"

ffmpeg -y -hide_banner -loglevel error \
  -f lavfi -i "aevalsrc='$TONES':s=44100:d=$LEN" \
  -f lavfi -i "anoisesrc=color=brown:amplitude=0.5:seed=7:d=$((LEN + 3)):r=44100" \
  -f lavfi -i "anoisesrc=color=pink:amplitude=0.5:seed=11:d=$((LEN + 3)):r=44100" \
  -f lavfi -i "aevalsrc='$DRIPS':s=44100:d=$LEN" \
  -f lavfi -i "aevalsrc='$SWELL':s=44100:d=$LEN" \
  -filter_complex "\
[1]lowpass=f=260,highpass=f=40,volume=0.45,asplit=2[n1][n2];\
[n1]atrim=0:$LEN,asetpts=PTS-STARTPTS,afade=t=in:d=3[body];\
[n2]atrim=$LEN:$((LEN + 3)),asetpts=PTS-STARTPTS,afade=t=out:d=3[tail];\
[body][tail]amix=inputs=2:duration=first:normalize=0[rumble];\
[2]bandpass=f=420:width_type=q:w=0.7,lowpass=f=900,volume=0.9,asplit=2[w1][w2];\
[w1]atrim=0:$LEN,asetpts=PTS-STARTPTS,afade=t=in:d=3[wbody];\
[w2]atrim=$LEN:$((LEN + 3)),asetpts=PTS-STARTPTS,afade=t=out:d=3[wtail];\
[wbody][wtail]amix=inputs=2:duration=first:normalize=0[wraw];\
[wraw][4]amultiply[wind];\
[3]aecho=0.8:0.6:180|370:0.35|0.2[drips];\
[0][rumble][wind][drips]amix=inputs=4:duration=first:normalize=0,alimiter=limit=0.7[out]" \
  -map "[out]" -ac 1 -c:a libvorbis -q:a 3 "$OUT"

echo "wrote $OUT"
