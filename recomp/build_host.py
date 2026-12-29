#!/usr/bin/env python3
"""Compila el juego traducido para PC y, con --run, lo ejecuta en work/run.
Los datos del juego solo se leen; lo que guarda va a work/run/save."""
import argparse, importlib.util, os, subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get("TBP_GAME", r"C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels"))
SHA = "59c1be46135ef47f9ebbc87f78b2a3145c1ce9cda4ef4742d8745afb0812b478"
BIN = Path(r"C:/msys64/ucrt64/bin")
CLEAN = bool(os.environ.get("TBP_SIN_PRIVADOS"))  # sin artifacts/private/particles.h, como en el convertidor
GEN, OUT = ROOT / "artifacts/recomp" / SHA / "gen", ROOT / ("build/pc-sin" if CLEAN else "build/pc")
RUNTIME, HOST = ROOT / "recomp/runtime", ROOT / "recomp/host"
UNICORN = Path(importlib.util.find_spec("unicorn").origin).parent  # emulador de la partida de referencia
ENV = dict(os.environ, PATH=str(BIN) + os.pathsep + os.environ.get("PATH", ""))

def compile_one(task):
    src, obj, flags, deps = task
    if obj.exists() and obj.stat().st_mtime >= max(p.stat().st_mtime for p in [src, *deps]):
        return None
    r = subprocess.run([str(BIN / "gcc.exe"), *flags, "-c", str(src), "-o", str(obj)], env=ENV, capture_output=True, text=True)
    return f"{src.name}:\n{r.stderr}" if r.returncode or (r.stderr and src.parent != GEN) else None

def build(jobs):
    OUT.mkdir(parents=True, exist_ok=True)
    common = ["-std=gnu11", "-O1", "-frounding-math", "-fno-strict-aliasing", "-DT123_TRACE_CALLS", f"-I{RUNTIME}"]
    tasks = [(s, OUT / (s.stem + ".o"), common + ["-w", f"-I{GEN}"], [RUNTIME / "guest.h", GEN / "lifted.h"])
             for s in [*sorted(GEN.glob("unit_*.c")), GEN / "table.c"]]
    tasks += [(s, OUT / (s.stem + ".o"), common + ["-g", "-Wall", "-Wextra", "-Wno-unused-function", f"-I{HOST}", f"-I{ROOT / 'artifacts/private'}",
               "-IC:/msys64/ucrt64/include/freetype2", f"-I{UNICORN / 'include'}", *(["-DTBP_SIN_PRIVADOS"] if CLEAN else [])], [RUNTIME / "guest.h", *HOST.glob("*.h"), *(ROOT / 'artifacts/private').glob("*.h")])
              for s in [*sorted(HOST.glob("*.c")), RUNTIME / "guest.c"]]
    with ThreadPoolExecutor(jobs) as pool:
        messages = [m for m in pool.map(compile_one, tasks) if m]
    print("\n".join(messages))
    exe = OUT / "tbp_host.exe"
    r = subprocess.run([str(BIN / "gcc.exe"), *[str(t[1]) for t in tasks], "-lSDL2", "-lfreetype", "-lpng", "-lz", "-lm", "-lpthread",
                        "-o", str(exe)], env=ENV, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stderr[-4000:])
    return exe

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--run", action="store_true")
    p.add_argument("--jobs", type=int, default=6)
    p.add_argument("--timeout", type=int, default=60)
    a = p.parse_args()
    exe = build(a.jobs)
    if a.run:
        run = ROOT / "work/run"
        (run / "save").mkdir(parents=True, exist_ok=True)
        try:
            r = subprocess.run([str(exe), str(GAME / "They Bleed Pixels PC.exe"), str(GAME), "save"], cwd=run, env=dict(ENV, TBP_SOUND=str(ROOT / "work/sonido/sound.tbs")),
                               capture_output=True, text=True, timeout=a.timeout)
            print(r.returncode, r.stdout[-1500:], r.stderr[-1500:])
        except subprocess.TimeoutExpired:
            print("sigue en marcha al llegar al límite de tiempo")
