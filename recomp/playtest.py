#!/usr/bin/env python3
"""Partida automática repetible: playtest.py <nombre> <fotogramas> <capturas a,b,c> <teclas f:Tecla:duración,...>
Cada una usa su carpeta work/play/<nombre> (partida nueva salvo --keep).
--unlocked empieza con todos los niveles abiertos.
--original ejecuta el código original emulado, como referencia; hash.txt lleva la huella de memoria de cada fotograma."""
import os, shutil, struct, subprocess, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from recomp.build_host import ENV, GAME, OUT, ROOT, UNICORN
keep, original = "--keep" in sys.argv, "--original" in sys.argv
a = [x for x in sys.argv[1:] if not x.startswith("--")]
d = ROOT / "work/play" / a[0]
if d.exists() and not keep: shutil.rmtree(d)
(d / "save").mkdir(parents=True, exist_ok=True)
if "--unlocked" in sys.argv:  # partida inventada con todos los niveles abiertos
    (d / "save/savedata").mkdir(exist_ok=True)
    w = lambda *v: struct.pack(f"<{len(v)}i", *v)
    (d / "save/savedata/scores.bin").write_bytes(w(17) + b"".join(w(4, 0, 5183999, 0, 0) for _ in range(17)) + w(157, *[2] * 26, 0, *[2] * 130)
        + w(11, *[0] * 11) + w(17, *[0] * 17) + w(11, *[0] * 11) + w(20, *[2] * 20))
for f in d.glob("frame-*.bmp"): f.unlink()
r = subprocess.run([str(OUT / "tbp_host.exe"), str(GAME / "They Bleed Pixels PC.exe"), str(GAME), "save"], cwd=d, capture_output=True,
                   text=True, timeout=3000 if original else 400, env=dict(ENV, TBP_SOUND=str(ROOT / "work/sonido/sound.tbs"), TBP_MUTE="1", TBP_HIDDEN="1", TBP_FAST="1", TBP_FRAMES=a[1], TBP_SHOTS=a[2], TBP_KEYS=a[3], **({} if os.environ.get("TBP_PROFILE") else {"TBP_HASH": "hash.txt"}),
                   **({"TBP_ORACLE": str(UNICORN / "lib/unicorn.dll")} if original else {})))
print(a[0], r.returncode, r.stdout.strip()[-300:], r.stderr.strip()[-300:])
