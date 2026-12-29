#!/usr/bin/env python3
"""Prepara las imágenes del LiveArea a partir de cuatro dibujos de livearea/:
icono.png (cuadrado), portada.png y fondo.png (960x544) y logo.png (con transparencia).
La Vita solo instala PNG de 256 colores. Salida: work/livearea/sce_sys/, que build_vita.py mete en el VPK."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "livearea"; OUT = ROOT / "work/livearea/sce_sys"
TEMPLATE = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
"""

def fill(im, w, h, right=False):
    """Escala hasta cubrir w x h y recorta lo que sobra, a partes iguales."""
    k = max(w / im.width, h / im.height)
    im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS)
    x, y = im.width - w if right else (im.width - w) // 2, (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))

def save(im, name):
    path = OUT / name; path.parent.mkdir(parents=True, exist_ok=True)
    im.convert("RGB").quantize(256, method=Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG).save(path, optimize=True)

def main():
    load = lambda n: Image.open(SRC / n)
    back = load("fondo.png").convert("RGB")
    save(fill(load("icono.png").convert("RGB"), 128, 128), "icon0.png")
    save(fill(load("portada.png").convert("RGB"), 960, 544), "pic0.png")
    save(fill(back, 840, 500, right=True), "livearea/contents/bg.png")  # la niña está a la derecha
    gate = fill(back.crop((0, 0, 560, 316)), 280, 158).convert("RGBA")  # cielo liso detrás del logotipo
    logo = load("logo.png").convert("RGBA"); logo.thumbnail((256, 140), Image.LANCZOS)
    gate.alpha_composite(logo, ((280 - logo.width) // 2, (158 - logo.height) // 2))
    save(gate, "livearea/contents/startup.png")
    (OUT / "livearea/contents/template.xml").write_text(TEMPLATE, encoding="utf-8")
    for p in sorted(OUT.rglob("*.*")): print(p.relative_to(ROOT).as_posix(), p.stat().st_size >> 10, "KiB")

if __name__ == "__main__": main()
