#!/usr/bin/env python3
"""Reúne en una carpeta los archivos de tu copia que necesita la Vita: prepara_datos.py <destino> [imágenes convertidas]
Si existe work/sonido/sound.tbs (recomp/pack_sound.py), lo copia también.
Las imágenes van convertidas (recomp/pack_images.py) y se enlazan sin duplicar disco cuando se puede."""
import os, shutil, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from recomp.pack_images import GAME
dst = Path(sys.argv[1]); packed = Path(sys.argv[2]) if len(sys.argv) > 2 else None
def put(a, b, link=False):
    b.parent.mkdir(parents=True, exist_ok=True)
    if b.exists() and b.stat().st_size == a.stat().st_size: return
    if b.exists(): b.unlink()
    try:
        if not link: raise OSError
        os.link(a, b)
    except OSError: shutil.copyfile(a, b)
for n in ("They Bleed Pixels PC.exe", "gamecontrollerdb.txt"): put(GAME / n, dst / n)
for f in (GAME / "Content").rglob("*"):
    if f.suffix.lower() in (".bin", ".ttf", ".txt", ".data"): put(f, dst / f.relative_to(GAME))
if packed:
    for f in packed.rglob("*.tbt"): put(f, dst / "packed" / f.relative_to(packed), True)
sound = Path(__file__).resolve().parents[1] / "work/sonido/sound.tbs"
if sound.exists(): put(sound, dst / "sound.tbs", True)
else: print("sin sonido: falta", sound)
print(sum(f.stat().st_size for f in dst.rglob("*") if f.is_file()) >> 20, "MiB en", dst)
