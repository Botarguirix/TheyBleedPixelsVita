#!/usr/bin/env python3
"""Convierte los vídeos del juego (Theora 1280x720) a MP4 H.264 960x544 para el reproductor de la Vita.
  pack_videos.py [salida]      por defecto work/videos/; se copian a ux0:data/theybleedpixels/game/video/
Necesita ffmpeg: el del PATH, el de la variable FFMPEG o el de work/tools/ffmpeg/."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get("TBP_GAME", "C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels"))

def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "work/videos"; out.mkdir(parents=True, exist_ok=True)
    local = sorted((ROOT / "work/tools/ffmpeg").glob("*/bin/ffmpeg.exe"))
    ffmpeg = os.environ.get("FFMPEG") or shutil.which("ffmpeg") or (str(local[0]) if local else None)
    if not ffmpeg: raise SystemExit("falta ffmpeg")
    def one(source):
        target = out / (source.stem + ".mp4")
        r = subprocess.run([ffmpeg, "-y", "-v", "error", "-i", str(source), "-vf", "scale=960:544:flags=lanczos,format=yuv420p",
                            "-c:v", "libopenh264", "-profile:v", "high", "-b:v", "2500k", "-g", "60",
                            "-c:a", "aac", "-ar", "48000", "-ac", "2", "-b:a", "128k", "-movflags", "+faststart", str(target)], capture_output=True, text=True)
        if r.returncode: raise SystemExit(f"{source.name}: {r.stderr[-2000:]}")
        print(f"{target.name}: {target.stat().st_size >> 10} KiB", flush=True)
    with ThreadPoolExecutor(4) as pool: list(pool.map(one, sorted((GAME / "Content/Videos").glob("*.ogv"))))

if __name__ == "__main__": main()
