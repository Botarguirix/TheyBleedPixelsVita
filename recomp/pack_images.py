#!/usr/bin/env python3
"""Convierte las imágenes de tu copia a 256 colores con paleta (1 byte por punto) para la Vita.
  pack_images.py <carpeta de salida> [--raw] [--only texto]
--raw guarda los puntos sin cambios: sirve para comprobar el cargador en el PC.
Archivo .tbt: "TBT1", formato (0 = RGBA, 1 = paleta), ancho, alto, [paleta de 1024 bytes], puntos."""
import argparse, os, struct
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image

GAME = Path(os.environ.get("TBP_GAME", r"C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels"))

def palette(rgba):
    """Paleta de 256 (k-medias). Se compara con el color ya multiplicado por su opacidad: lo que se ve."""
    px = rgba.reshape(-1, 4)
    colors, back, count = np.unique(px.view(np.uint32).ravel(), return_inverse=True, return_counts=True)
    c = colors.view(np.uint8).reshape(-1, 4)
    if len(c) <= 256:
        pal = np.zeros((256, 4), np.uint8); pal[:len(c)] = c
        return pal, back.astype(np.uint8), 0.0
    f = c.astype(np.float32); a = f[:, 3:] / 255
    v = np.concatenate([f[:, :3] * a, f[:, 3:]], 1); w = count.astype(np.float32)
    rng = np.random.default_rng(1)
    pick = np.arange(len(v)) if len(v) <= 30000 else rng.choice(len(v), 30000, False, p=np.sqrt(w) / np.sqrt(w).sum())
    s, sw = v[pick], np.sqrt(w[pick])
    # inicio: cortes por la mediana del grupo con más error
    groups = [np.arange(len(s))]; err = [np.inf]
    def spread(g): m = np.average(s[g], axis=0, weights=sw[g]); return float((((s[g] - m) ** 2) * sw[g][:, None]).sum())
    while len(groups) < 256:
        k = int(np.argmax(err)); g = groups[k]
        if len(g) < 2: err[k] = -1; continue
        ax = int(np.argmax(s[g].var(0))); m = np.average(s[g][:, ax], weights=sw[g]); lo = s[g][:, ax] <= m
        if lo.all() or not lo.any(): err[k] = -1; continue
        groups[k], err[k] = g[lo], spread(g[lo]); groups.append(g[~lo]); err.append(spread(g[~lo]))
    k = np.array([np.average(s[g], axis=0, weights=sw[g]) for g in groups], np.float32)
    near = lambda x: ((k ** 2).sum(1) - 2 * x @ k.T).argmin(1)
    for _ in range(10):
        d = near(s); n = np.bincount(d, sw, 256)
        for ch in range(4): k[:, ch] = np.where(n > 0, np.bincount(d, sw * s[:, ch], 256) / np.maximum(n, 1e-6), k[:, ch])
    idx = np.concatenate([near(v[i:i + 100000]) for i in range(0, len(v), 100000)])
    e = float(((v - k[idx]) ** 2).mean(1) @ w / w.sum())
    pal = np.zeros((256, 4), np.float32); pal[:, 3] = np.round(k[:, 3])
    al = np.maximum(pal[:, 3:], 1) / 255; pal[:, :3] = np.where(pal[:, 3:] > 0, k[:, :3] / al, 0)
    return np.uint8(np.clip(np.round(pal), 0, 255)), idx[back].astype(np.uint8), e

def one(job):
    src, dst, raw = job
    rgba = np.ascontiguousarray(np.asarray(Image.open(src).convert("RGBA")))
    h, w = rgba.shape[:2]; dst.parent.mkdir(parents=True, exist_ok=True)
    e = 0.0
    if raw: body, fmt = rgba.tobytes(), 0
    else: pal, idx, e = palette(rgba); body, fmt = pal.tobytes() + idx.tobytes(), 1
    dst.write_bytes(b"TBT1" + struct.pack("<3I", fmt, w, h) + body)
    return src.name, w * h, 99.0 if e < 1e-3 else 10 * np.log10(65025 / e)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("out", type=Path); p.add_argument("--raw", action="store_true")
    p.add_argument("--only", default=""); p.add_argument("--jobs", type=int, default=2); a = p.parse_args()
    root = GAME / "Content"
    art = Path(__file__).resolve().parents[1] / "work/vita_art"  # tools/vita_art.py: botones y mando de la Vita
    jobs = [(art / f.relative_to(root) if (art / f.relative_to(root)).exists() else f, (a.out / f.relative_to(root)).with_name(f.name + ".tbt"), a.raw)
            for f in sorted(root.rglob("*")) if f.suffix.lower() in (".png", ".jpg") and a.only in f.as_posix()]
    jobs = [j for j in jobs if not j[1].exists() or (art in j[0].parents and j[1].stat().st_mtime < j[0].stat().st_mtime)]
    with ProcessPoolExecutor(a.jobs) as pool:
        done = []
        for r in pool.map(one, jobs): done.append(r); print(f"{r[2]:5.1f} dB {r[1] / 1e6:5.1f} Mpx {r[0]}", flush=True)
    print(len(done), "imágenes,", sum(r[1] for r in done) >> 20, "MiB")
