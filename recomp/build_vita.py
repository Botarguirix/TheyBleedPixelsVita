#!/usr/bin/env python3
"""Compila el juego traducido para la Vita y hace el VPK personal (lleva código traducido: no se publica).
  build_vita.py            VPK de jugar            build_vita.py --test     VPK de pruebas (otro icono y otro nombre)
Los datos del juego se buscan en la consola en ux0:data/theybleedpixels/game/ o dentro del VPK (app0:data)."""
import argparse, hashlib, os, subprocess, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHA = "59c1be46135ef47f9ebbc87f78b2a3145c1ce9cda4ef4742d8745afb0812b478"
SDK = Path(os.environ.get("VITASDK", "C:/vitasdk")); BIN = SDK / "bin"
GEN, RUNTIME, HOST, VITA = ROOT / "artifacts/recomp" / SHA / "gen", ROOT / "recomp/runtime", ROOT / "recomp/host", ROOT / "recomp/vita"
PRIVATE = ROOT / "artifacts/private"  # effects.h: efectos derivados de los del juego, no se suben
PC_ONLY = {"audio_pc.c", "debug_pc.c", "gl_pc.c", "oracle_pc.c", "platform_pc.c", "sdl_pc.c"}
LIBS = """-lvitaGL -lvitashark -lSceShaccCgExt -lmathneon -ltaihen_stub -lSceShaccCg_stub -lSceKernelDmacMgr_stub -lSceGxm_stub
 -lSceCommonDialog_stub -lSceAppUtil_stub -lSceSysmodule_stub -lSceAvPlayer_stub -lSceAppMgr_stub -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceAudio_stub
 -lSceSysmem_stub -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lSceProcessmgr_stub -lScePower_stub -lfreetype -lbz2 -lpng -lz -lstdc++ -lpthread -lm -lgcc -lpthread""".split()

def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: raise SystemExit(f"{cmd[0]}\n{r.stdout[-1500:]}\n{r.stderr[-5000:]}")
    return r.stdout

def compile_one(t):
    src, obj, flags, deps = t
    if obj.exists() and obj.stat().st_mtime >= max(p.stat().st_mtime for p in [src, *deps]): return None
    r = subprocess.run([str(BIN / "arm-vita-eabi-gcc.exe"), *flags, "-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    if not r.returncode: print("  ", src.name, flush=True)
    return f"{src.name}:\n{r.stderr[-3000:]}" if r.returncode or (r.stderr and src.parent != GEN) else None

def segment_gap(elf):
    a, b = [l.split() for l in run([BIN / "arm-vita-eabi-readelf.exe", "-lW", elf]).splitlines() if l.strip().startswith("LOAD")][:2]
    return int(b[2], 16) - int(a[2], 16) - int(a[5], 16)

def main():
    p = argparse.ArgumentParser(description=__doc__); p.add_argument("--test", action="store_true"); p.add_argument("--jobs", type=int, default=2)
    p.add_argument("--opt", default="-O2"); a = p.parse_args()
    out = ROOT / "build/vita"; common_dir = out / ("obj" + a.opt); clean = bool(os.environ.get("TBP_SIN_PRIVADOS"))  # como lo compila quien no tiene artifacts/private/particles.h
    host_dir = out / (("obj-test" if a.test else "obj-play") + ("-sin" if clean else ""))
    for d in (common_dir, host_dir): d.mkdir(parents=True, exist_ok=True)
    # -frounding-math: el código traducido cambia el redondeo. Sin tablas de excepciones: no caben (guía 33).
    common = ["-std=gnu11", a.opt, "-frounding-math", "-fno-strict-aliasing", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
              "-mtune=cortex-a9", "-mfpu=neon", f"-I{RUNTIME}"]
    header = RUNTIME / "guest.h"
    # Unidades 7 y 8: partículas (sangre). Con las cuentas x87 dentro, sin una llamada por cada una; en todas, el programa crece demasiado.
    tasks = [(s, common_dir / (s.stem + ".o"), common + ["-w", f"-I{GEN}"] + (["-DT123_X87_INLINE_BIG"] if s.stem.startswith("unit_") else []), [header, GEN / "lifted.h"]) for s in [*sorted(GEN.glob("unit_*.c")), GEN / "table.c"]]
    host = [s for s in sorted(HOST.glob("*.c")) if s.name not in PC_ONLY] + sorted(VITA.glob("*.c")) + [RUNTIME / "guest.c"]
    flags = common + ["-Wall", "-Wextra", "-Wno-unused-function", f"-I{HOST}", f"-I{PRIVATE}", f"-I{SDK / 'arm-vita-eabi/include/freetype2'}"] + (["-DTBP_TEST"] if a.test else []) + (["-DTBP_SIN_PRIVADOS"] if clean else [])
    tasks += [(s, host_dir / (s.stem + ".o"), flags, [header, *HOST.glob("*.h"), *PRIVATE.glob("*.h")]) for s in host]
    t0 = time.time()
    with ThreadPoolExecutor(a.jobs) as pool: messages = [m for m in pool.map(compile_one, tasks) if m]
    print("\n".join(messages)); print(f"compilado en {time.time() - t0:.0f} s")
    if any("error:" in m for m in messages): raise SystemExit(1)
    title = "TBPX00002" if a.test else "TBPX00001"; name = "They Bleed Pixels" + (" (pruebas)" if a.test else "")
    work = out / title; work.mkdir(exist_ok=True); elf, velf, eboot, sfo = work / "tbp.elf", work / "tbp.velf", work / "eboot.bin", work / "param.sfo"
    lib = [f"-L{os.environ['TBP_VITAGL']}"] if os.environ.get("TBP_VITAGL") else []
    link = [BIN / "arm-vita-eabi-gcc.exe", "-Wl,-q", "-Wl,-z,nocopyreloc", *[t[1] for t in tasks], *lib, *LIBS]
    run([*link, "-o", elf]); gap = segment_gap(elf)
    if gap < 8192:  # vita-elf-create necesita sitio al final del código
        pad = work / "pad.c"; pad.write_text(f"__attribute__((used)) const char tbp_pad[{(gap - 8192) % 0x10000 or 0x10000}] = {{1}};\n")
        run([BIN / "arm-vita-eabi-gcc.exe", "-c", pad, "-o", work / "pad.o"]); run([*link, work / "pad.o", "-o", elf])
    run([BIN / "vita-elf-create.exe", elf, velf]); run([BIN / "vita-make-fself.exe", "-c", velf, eboot])
    run([BIN / "vita-mksfoex.exe", "-s", "APP_VER=00.01", "-s", f"TITLE_ID={title}", "-d", "ATTRIBUTE2=12", name, sfo])
    vpk = out / ("tbp_pruebas.vpk" if a.test else "tbp.vpk")
    art = ROOT / "work/livearea"  # tools/livearea.py; sin ellas sale el VPK sin imágenes
    images = [x for f in sorted((art / "sce_sys").rglob("*.*")) for x in ("-a", f"{f}={f.relative_to(art).as_posix()}")]
    run([BIN / "vita-pack-vpk.exe", "-s", sfo, "-b", eboot, *images, vpk])
    size = run([BIN / "arm-vita-eabi-size.exe", elf]).splitlines()[-1].split()
    print(f"código {int(size[0]) >> 10} KiB, datos {(int(size[1]) + int(size[2])) >> 10} KiB; {vpk} {vpk.stat().st_size >> 10} KiB\nsha256 {hashlib.sha256(vpk.read_bytes()).hexdigest()}")

if __name__ == "__main__": main()
