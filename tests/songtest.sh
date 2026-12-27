#!/bin/bash
# Braucht ffmpeg. Beispiel-Alben in $1 anlegen und lesen
set -e
d=${1:-/tmp/songtest}; rm -rf "$d"; mkdir -p "$d/m/Undertale" "$d/m/Ohne Angaben" "$d/m/Leer" "$d/f"
cd "$(dirname "$0")/.."
ffmpeg -v error -f lavfi -i "aevalsrc='0.4*sin(2*PI*(400+100*floor(t))*t)':s=44100:d=10" "$d/f/a.wav"
ffmpeg -v error -f lavfi -i color=c=red:s=300x300:d=1 -frames:v 1 "$d/c.png"
ffmpeg -v error -i "$d/f/a.wav" -b:a 128k "$d/f/cbr.mp3"
ffmpeg -v error -i "$d/f/a.wav" -b:a 128k -write_xing 0 "$d/f/ohnexing.mp3"
ffmpeg -v error -i "$d/f/a.wav" -q:a 4 -ac 2 "$d/f/vbr.mp3"
ffmpeg -v error -i "$d/f/a.wav" -ar 22050 -b:a 32k "$d/f/mpeg2.mp3"
ffmpeg -v error -i "$d/f/a.wav" -c:a libvorbis "$d/f/a.ogg"
ffmpeg -v error -i "$d/f/a.wav" -ac 2 "$d/f/a.flac"
head -c 5000 /dev/urandom > "$d/f/muell.mp3"; : > "$d/f/leer.mp3"; head -c 3000 "$d/f/a.ogg" > "$d/f/halb.ogg"
i=1; for t in "Once Upon a Time" "Start Menu" "Your Best Friend"; do
	ffmpeg -v error -i "$d/f/a.wav" -i "$d/c.png" -map 0 -map 1 -c:v copy -id3v2_version 3 -disposition:v attached_pic -t 2 -metadata title="$t" -metadata artist="Toby Fox" -metadata album="UNDERTALE Soundtrack" -metadata track=$i/101 "$d/m/Undertale/$((4 - i)) x.mp3"; i=$((i + 1)); done
for n in "01 - Erster Song" "2_Zweiter" "10. Zehnter" "11"; do cp "$d/f/a.ogg" "$d/m/Ohne Angaben/$n.ogg"; done
cp "$d/f/cbr.mp3" "$d/m/Einzeln.mp3"
gcc -Wall -g -fsanitize=address,undefined -Isource tests/songtest.c -lm -o "$d/t"
"$d/t" "$d/m" "$d"/f/*
file "$d/m/Undertale/cover."*
