#!/usr/bin/env python3
"""Une las capturas de work/run en una sola imagen: sheet.py [salida]"""
import glob, sys
from PIL import Image, ImageDraw
fs = sorted(glob.glob((sys.argv[2] if len(sys.argv) > 2 else "work/run") + "/frame-*.bmp"), key=lambda f: int(f.split("-")[-1][:-4]))
W = Image.new("RGB", (1440, 270 * ((len(fs) + 2) // 3)))
for i, f in enumerate(fs):
    im = Image.open(f).convert("RGB").resize((480, 270)); ImageDraw.Draw(im).text((4, 4), f.split("-")[-1][:-4], fill=(255, 0, 255))
    W.paste(im, (i % 3 * 480, i // 3 * 270))
W.save(sys.argv[1] if len(sys.argv) > 1 else "work/run/sheet.png")
