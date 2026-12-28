#!/usr/bin/env python3
"""Recorre capítulos con el dibujo original y con la capa propia y los compara: levels.py <primero> <último> [--novice]
El capítulo 0 es el tutorial. Resultado en work/play/L<n>d y L<n>b."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
a = [x for x in sys.argv[1:] if x.isdigit()]
novice = "--novice" in sys.argv
def run(task):
    n, mode = task
    pick = "345:Right," if novice else ""
    downs = "".join(f"{430 + 14 * k}:Down:3," for k in range(n))
    t = 430 + 14 * n + 20
    keys = f"300:Return,{pick}360:Return,{downs}{t}:Return,{t + 100}:Return,{t + 170}:Return,{t + 210}:Right:90,{t + 250}:Z:14,{t + 320}:X:3,{t + 340}:X:3,{t + 360}:Left:60,{t + 380}:Z:14"
    shots = ",".join(str(t + d) for d in (-5, 60, 200, 240, 300, 350, 410))
    name = f"{'N' if novice else 'L'}{n}{mode}"
    env = dict(os.environ, TBP_NOVIDEO="1", **({"TBP_GL": "direct"} if mode == "d" else {}))
    subprocess.run([sys.executable, str(ROOT / "recomp/playtest.py"), name, str(t + 420), shots, keys, "--unlocked"], env=env, capture_output=True, text=True)
    log = (ROOT / "work/play" / name / "host-trace.log").read_text(errors="replace")
    end = [l for l in log.splitlines() if l.startswith("# end")]
    odd = {l for l in log.splitlines() if l.startswith("# gl:") or "never implemented" in l or "fault" in l}
    maps = [l.split("Content/")[1].split(",")[0] for l in log.splitlines() if "Maps/" in l]
    return name, maps, end, odd
with ThreadPoolExecutor(int(os.environ.get("TBP_JOBS", "2"))) as pool:
    tasks = [(n, m) for n in range(int(a[0]), int(a[1]) + 1) for m in "db"]
    for r in pool.map(run, tasks): print(*r)
for n in range(int(a[0]), int(a[1]) + 1):
    p = f"{'N' if novice else 'L'}{n}"
    o = subprocess.run([sys.executable, str(ROOT / "recomp/compare.py"), p + "d", p + "b"], capture_output=True, text=True, errors="replace").stdout
    print(p, *[l.replace("frame-", "").replace("distintos ", "") for l in o.splitlines()], sep="\n   ")
