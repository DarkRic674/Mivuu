#!/usr/bin/env python3
"""Japanische Schrift (M PLUS Rounded 1c ExtraBold) fuer romfs/jp_*.bcfnt.
Braucht mkbcfnt, fonttools, brotli und das entpackte npm-Paket @fontsource/m-plus-rounded-1c:
  python3 make_jp.py <package/files>"""
import glob, os, re, subprocess, sys, tempfile
from fontTools.ttLib import TTFont
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "../source/lang.c"), encoding="utf-8").read()
used = {c for t in re.findall(r'"((?:[^"\\]|\\.)*)"', src) for c in t if ord(c) >= 32}
kana = {chr(c) for c in list(range(0x20, 0x7F)) + list(range(0x3041, 0x3097)) + list(range(0x30A1, 0x30FF))} | set("、。・「」『』（）！？：；〜ー々〇％＋－＝＆＃…　年月日火水木金土")
rank = open(os.path.join(HERE, "kanji.txt"), encoding="utf-8").read()  # haeufige Kanji zuerst; was fehlt, zeichnet die Systemschrift
# grosse Schrift: nur Zeichen aus Texten, die auch gross vorkommen
main = "".join(open(p, encoding="utf-8").read() for p in glob.glob(os.path.join(HERE, "../source/*.c")) if "lang.c" not in p)
big = set("\n".join(l for l in main.split("\n") if re.search(r"head = |headline|TITLE|\[PAGE_|dock\[|APPID_|months\[|widget/|T\(\"(Ordner|Bild|Keine Spielkarte|Spielkarte)", l)).split('"'))
large = {c for r in re.findall(r'\{ \{ "((?:[^"\\]|\\.)*)".*"((?:[^"\\]|\\.)*)" \} \}', src) if r[0] in big for c in r[1]}
def fill(base, cells): return base | set([c for c in rank if c not in base][:cells - len(base) - 2])
tmp = tempfile.mkdtemp()
fonts, have = [], set()
def order(p): m = re.search(r"normal-(\d+)", p); return (0 if "-latin-800" in p else 1, int(m[1]) if m else -1, p)
for i, p in enumerate(sorted(glob.glob(sys.argv[1] + "/*-800-normal*.woff2"), key=order)):
    f = TTFont(p); f.flavor = None; q = f"{tmp}/{i}.ttf"; f.save(q); fonts.append(q); have |= {chr(c) for c in f.getBestCmap()}
for name, size, chars in (("small", 12, fill(used | kana, 2856)), ("normal", 17, fill(used | kana, 2808)), ("title", 32, large | kana)):
    chars = sorted(ord(c) for c in chars & have)
    w = f"{tmp}/{name}.txt"; open(w, "w").write("\n".join(map(hex, chars)))
    # mkbcfnt rechnet in Punkt bei 96 dpi
    subprocess.check_call(["mkbcfnt", "-s", str(size * 0.75), "-w", w, "-o", os.path.join(HERE, f"../romfs/jp_{name}.bcfnt")] + fonts)
    print(name, len(chars), "Zeichen, es fehlen:", "".join(sorted(c for c in used - have if ord(c) > 0x7F))[:80])
