#!/usr/bin/env python3
"""Compara las capturas de dos partidas: compare.py <nombreA> <nombreB>. Escribe work/run/diff-<fotograma>.png si algo cambia."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image
ROOT = Path(__file__).resolve().parents[1] / "work"
a, b = (ROOT / "play" / n for n in sys.argv[1:3])
bad = 0
for f in sorted(a.glob("frame-*.bmp"), key=lambda p: int(p.stem[6:])):
    if not (b / f.name).exists(): print(f.stem, "falta"); bad += 1; continue
    x, y = (np.asarray(Image.open(p).convert("RGB")).astype(int) for p in (f, b / f.name))
    d = abs(x - y).max(axis=2); n = int((d > 8).sum())
    print(f"{f.stem}: distintos {(d > 0).mean() * 100:.3f}%  >8: {n} px  máximo {d.max()}  media {abs(x - y).mean():.4f}")
    if n: bad += 1; Image.fromarray(np.concatenate([x, y, np.repeat(np.minimum(d * 4, 255)[..., None], 3, 2)], 1).astype("uint8")).save(ROOT / f"run/diff-{f.stem[6:]}.png")
print("con diferencias visibles:", bad)
