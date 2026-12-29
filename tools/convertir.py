#!/usr/bin/env python3
"""Convierte TU copia de They Bleed Pixels (Steam) en el juego para la PS Vita. Se usa con CONVERTIR.bat.
No descarga ni envía nada y no instala nada. El juego original solo se lee. Se puede repetir: aprovecha lo hecho.
Resultado en work/para_la_vita/: el VPK, la carpeta de datos y LEEME.txt."""
import hashlib, importlib.util, os, shutil, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHA = "59c1be46135ef47f9ebbc87f78b2a3145c1ce9cda4ef4742d8745afb0812b478"  # Steam 211260, build 19191019
EXE = "They Bleed Pixels PC.exe"
SDK = Path(os.environ.get("VITASDK", "C:/vitasdk"))
MINGW32 = Path("C:/msys64/mingw32/bin/gcc.exe")
MAKE = Path("C:/msys64/usr/bin/make.exe")
# La librería de dibujo se compila aquí: con la que trae VitaSDK salen rotos los fondos y las paredes.
VITAGL_REPO = os.environ.get("TBP_VITAGL_REPO", "https://github.com/Rinnegatamante/vitaGL.git")
VITAGL_COMMIT = "ee075319f1a3220db2fd12f67ff69591e7db2ccc"
OUT = ROOT / "work/para_la_vita"; LOG = ROOT / "work/convertir.log"

def stop(message):
    print("\nNO SE PUDO: " + message); raise SystemExit(1)

def find_game():
    candidates = [os.environ.get("TBP_GAME", ""), "C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels"]
    for c in candidates:
        if c and (Path(c) / EXE).is_file(): return Path(c)
    while True:
        answer = input("\nNo encuentro el juego. Arrastra aquí su carpeta (la que tiene «They Bleed Pixels PC.exe») y pulsa Intro:\n> ").strip().strip('"')
        if not answer: stop("sin la carpeta del juego no hay nada que convertir.")
        if (Path(answer) / EXE).is_file(): return Path(answer)
        print("Ahí no está el juego.")

def check_tools():
    missing = []
    modules = [m for m in ("capstone", "numpy", "PIL") if importlib.util.find_spec(m) is None]
    if modules: missing.append("Paquetes de Python. Escribe:  py -m pip install " + " ".join("pillow" if m == "PIL" else m for m in modules))
    if not (SDK / "bin/arm-vita-eabi-gcc.exe").is_file(): missing.append(f"VitaSDK en {SDK} (https://vitasdk.org); si está en otro sitio, variable VITASDK")
    else:
        lib = SDK / "arm-vita-eabi/lib"
        libs = [n for n in ("vitaGL", "vitashark", "SceShaccCgExt", "mathneon", "taihen_stub", "freetype", "bz2", "png", "z") if not (lib / f"lib{n}.a").is_file()]
        if libs: missing.append("Bibliotecas de VitaSDK. Con vdpm instala las que faltan: " + ", ".join(libs))
    if not MINGW32.is_file(): missing.append("MSYS2 con el compilador de 32 bits (https://www.msys2.org). En su ventana:  pacman -S mingw-w64-i686-gcc")
    if not MAKE.is_file(): missing.append("make de MSYS2. En su ventana:  pacman -S make")
    if not shutil.which("git"): missing.append("git (https://git-scm.com)")
    if missing: stop("falta:\n - " + "\n - ".join(missing))

def build_vitagl():
    lib = ROOT / "work/vitagl"
    if (lib / "libvitaGL.a").is_file(): return lib
    src = ROOT / "work/vitagl-src"; tmp = ROOT / "work/tmp"; tmp.mkdir(parents=True, exist_ok=True)
    if not (src / "Makefile").is_file():
        print(f"\nHay que descargar el código de vitaGL (librería libre, unos pocos MB) de:\n  {VITAGL_REPO}")
        if input("¿La descargo? [s/n] ").strip().lower() not in ("s", "si", "sí"): stop("sin vitaGL el juego no se ve bien.")
        if subprocess.run(["git", "clone", VITAGL_REPO, str(src)]).returncode: stop("no se pudo descargar vitaGL.")
    if subprocess.run(["git", "-C", str(src), "checkout", "-q", VITAGL_COMMIT]).returncode: stop("no encuentro la versión de vitaGL que hace falta.")
    print("\n== Compilar la librería de dibujo (vitaGL)", flush=True)
    # make de MSYS2: necesita las herramientas de VitaSDK en el PATH y una carpeta temporal de Windows
    env = dict(os.environ, VITASDK=SDK.as_posix(), TMP=tmp.as_posix(), TEMP=tmp.as_posix(), TMPDIR=tmp.as_posix(),
               PATH=os.pathsep.join([str(SDK / "bin"), os.environ.get("PATH", ""), str(MAKE.parent)]))
    with LOG.open("a", encoding="utf-8") as log:
        r = subprocess.run([str(MAKE), "NO_DEBUG=1", "NO_SPLASHSCREEN=1", f"-j{os.cpu_count() or 4}", f"TMP={tmp.as_posix()}", f"TEMP={tmp.as_posix()}"],
                           cwd=src, env=env, stdout=log, stderr=subprocess.STDOUT)
    if r.returncode or not (src / "libvitaGL.a").is_file(): stop(f"no se pudo compilar vitaGL. Registro: {LOG}")
    lib.mkdir(parents=True, exist_ok=True); shutil.copyfile(src / "libvitaGL.a", lib / "libvitaGL.a")
    return lib

def has_ffmpeg():
    return bool(os.environ.get("FFMPEG") or shutil.which("ffmpeg") or list((ROOT / "work/tools/ffmpeg").glob("*/bin/ffmpeg.exe")))

def step(title, *command, env=None):
    print(f"\n== {title}", flush=True); t0 = time.time()
    with LOG.open("a", encoding="utf-8") as log:
        log.write(f"\n== {title}\n")
        p = subprocess.Popen([sys.executable, "-u", *map(str, command)], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        last = []
        for line in p.stdout:
            log.write(line); last = (last + [line.rstrip()])[-15:]
            print("   " + line.rstrip()[:110], flush=True)
        if p.wait(): stop(f"falló «{title}». Lo último que dijo:\n" + "\n".join(last) + f"\nRegistro completo: {LOG}")
    print(f"   hecho en {time.time() - t0:.0f} s")

def main():
    print("They Bleed Pixels para PS Vita: conversión de tu copia. Tarda un buen rato la primera vez.")
    check_tools()
    game = find_game()
    if hashlib.sha256((game / EXE).read_bytes()).hexdigest() != SHA:
        stop("esta copia del juego no es la versión admitida (Steam, App ID 211260, build 19191019).")
    (ROOT / "work").mkdir(exist_ok=True); LOG.write_text("", encoding="utf-8")
    env = dict(os.environ, TBP_GAME=str(game), PYTHONPATH=str(ROOT), PYTHONIOENCODING="utf-8")
    env.pop("TBP_SIN_PRIVADOS", None)
    jobs = max(2, (os.cpu_count() or 4) - 2)
    env["TBP_VITAGL"] = str(build_vitagl())
    generated = ROOT / "artifacts/recomp" / SHA
    if not (generated / "discovery.json").exists(): step("1/8 Analizar el programa del juego", "recomp/discover.py", env=env)
    step("2/8 Traducir el código", "recomp/lift_all.py", env=env)
    step("3/8 Dibujos de la PS Vita", "tools/vita_art.py", env=env)
    step("4/8 Imágenes", "recomp/pack_images.py", "work/packed", "--jobs", jobs, env=env)
    step("5/8 Sonido", "recomp/pack_sound.py", env=env)
    if has_ffmpeg(): step("6/8 Vídeos", "recomp/pack_videos.py", env=env)
    else: print("\n== 6/8 Vídeos: sin ffmpeg, el juego saldrá sin vídeos (instálalo y repite para tenerlos).")
    step("7/8 Compilar el VPK", "tools/livearea.py", env=env)
    step("7/8 Compilar el VPK", "recomp/build_vita.py", "--jobs", jobs, env=env)
    data = OUT / "theybleedpixels/game"
    step("8/8 Reunir los datos", "tools/prepara_datos.py", data, ROOT / "work/packed", env=env)
    for video in (ROOT / "work/videos").glob("*.mp4"):
        (data / "video").mkdir(exist_ok=True); shutil.copyfile(video, data / "video" / video.name)
    shutil.copyfile(ROOT / "build/vita/tbp.vpk", OUT / "tbp.vpk")
    (OUT / "LEEME.txt").write_text(
        "1. Copia la carpeta «theybleedpixels» a ux0:data/ de la Vita (mejor por FTP o USB con VitaShell).\n"
        "2. Instala tbp.vpk con VitaShell.\n"
        "3. La consola necesita libshacccg.suprx (ur0:data/), como tantos otros ports.\n"
        "Todo esto es tuyo y de uso personal: lleva código y datos de tu copia. No lo compartas.\n", encoding="utf-8")
    print(f"\nLISTO. Todo está en {OUT} (mira LEEME.txt).")

if __name__ == "__main__": main()
