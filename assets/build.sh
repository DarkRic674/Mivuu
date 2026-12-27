#!/bin/sh
# Zeichnet alle Grafiken neu und wandelt sie ins 3DS-Format um (braucht tex3ds, pycairo, numpy, Pillow)
set -e
cd "$(dirname "$0")"
python3 make_assets.py
tex3ds -i sheet.t3s -o ../romfs/sheet.t3x -H ../source/sheet.h
(cd dark && tex3ds -i sheet.t3s -o ../../romfs/sheet_dark.t3x)
python3 make_extra.py
(cd extra && tex3ds -i extra.t3s -o ../../romfs/extra.t3x -H ../../source/extra.h)
for d in "" dark/; do
	s=$( [ -n "$d" ] && echo _dark || true )
	for b in top bottom; do tex3ds -f rgb888 -z auto $d$b.png -o ../romfs/$b$s.t3x; done
	tex3ds -f rgba8888 -z auto ${d}topui.png -o ../romfs/topui$s.t3x
done
