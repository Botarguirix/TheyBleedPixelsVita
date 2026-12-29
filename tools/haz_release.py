#!/usr/bin/env python3
"""Hace el zip de una release: solo las herramientas, de una lista cerrada y solo lo que está en el último commit.
  haz_release.py v0.1.0   ->  build/release/TheyBleedPixelsVita-v0.1.0.zip y su SHA-256
Se niega si ve algo que no puede publicarse (datos, binarios, material derivado del juego, datos personales)."""
import hashlib, re, subprocess, sys, zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ["CONVERTIR.bat", "README.md", "docs", "licencias", "livearea", "recomp", "tools"]
ALLOWED = {".bat", ".md", ".txt", ".py", ".c", ".h", ".png", ".ps1"}
PRIVATE = re.compile(rb"192\.168\.\d+\.\d+|[\w.+-]+@(gmail|hotmail|outlook)\.com|C:[/\\]Users[/\\](?!Public)\w+")

def main():
    version = sys.argv[1]
    out = ROOT / "build/release"; out.mkdir(parents=True, exist_ok=True)
    path = out / f"TheyBleedPixelsVita-{version}.zip"
    subprocess.run(["git", "archive", "--format=zip", f"--prefix=TheyBleedPixelsVita-{version}/", "-o", str(path), "HEAD", "--", *LIST], cwd=ROOT, check=True)
    with zipfile.ZipFile(path) as z:
        for name in z.namelist():
            if name.endswith("/"): continue
            short = name.split("/", 1)[1]
            bad = None
            if Path(name).suffix.lower() not in ALLOWED and not short.endswith("natives.txt"): bad = "tipo de archivo no admitido"
            elif short.endswith((".png",)) and not short.startswith("livearea/"): bad = "imagen fuera de livearea/"
            elif Path(name).name in ("effects.h", "particles.h"): bad = "material derivado del juego"
            elif PRIVATE.search(z.read(name)): bad = "datos personales"
            if bad: z.close(); path.unlink(); raise SystemExit(f"NO SE HACE: {short}: {bad}")
        count = len(z.namelist())
    print(f"{path}\n{count} entradas, {path.stat().st_size >> 10} KiB\nsha256 {hashlib.sha256(path.read_bytes()).hexdigest()}")

if __name__ == "__main__": main()
