#!/usr/bin/env python3
"""Ejecuta cada función del juego con estados al azar en el código original (Unicorn) y en
el traducido, y compara registros, x87 y memoria.  functions.py [--cases n] [--part i/n]"""
import argparse, collections, json, os, random, subprocess, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from recomp.analysis.image import Image  # noqa: E402
from recomp.build_host import BIN, ENV, GAME, GEN, OUT, RUNTIME  # noqa: E402
from recomp.verify import differential as D  # noqa: E402
RUNNER = OUT / "diff_runner.exe"

def build():
    subprocess.run([str(BIN / "gcc.exe"), "-std=gnu11", "-O1", "-frounding-math", "-DT123_TRACE_CALLS", f"-I{RUNTIME}",
                    str(ROOT / "recomp/tests/diff_runner.c"), *map(str, sorted(OUT.glob("unit_*.o"))), str(OUT / "table.o"),
                    str(OUT / "guest.o"), "-lm", "-o", str(RUNNER)], check=True, env=ENV)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cases", type=int, default=3); p.add_argument("--part", default="0/1")
    p.add_argument("--build", action="store_true"); p.add_argument("--seconds", type=float, default=55)
    a = p.parse_args()
    if a.build:
        return build()
    i, n = map(int, a.part.split("/"))
    exe = GAME / "They Bleed Pixels PC.exe"
    image = Image.from_pe(exe)
    raw = bytearray(image.sections[-1].end - image.base)
    for s in image.sections: raw[s.start - image.base:s.start - image.base + len(s.data)] = s.data
    entries = sorted(int(f["entry"], 16) for f in json.loads((GEN.parent / "discovery.json").read_text())["functions"])[i::n]
    ref = D.UnicornReference(bytes(raw), image.base)
    rng, cases, results, skipped = random.Random(1234 + i), [], [], 0
    t0 = time.time(); tried = 0
    for e in entries:
        if time.time() - t0 > a.seconds: break
        tried += 1
        for _ in range(a.cases):
            case = D.random_case(e, rng, 0x027F)
            r = ref.run(case)
            if r is None: skipped += 1
            elif not D.x87_stack_fault(r): cases.append(case); results.append(r)
    work = ROOT / f"work/diff{i}"; work.mkdir(parents=True, exist_ok=True)
    lifted = D.run_lifted(RUNNER, exe, cases, work)
    bad = collections.OrderedDict()
    for case, r, l in zip(cases, results, lifted):
        if d := D.compare(r, l): bad.setdefault(case.entry, d)
    good = {c.entry for c in cases}
    print(f"parte {i}/{n}: {tried}/{len(entries)} funciones intentadas, {len(good)} comparables, {len(cases)} casos, "
          f"{len(bad)} funciones distintas, {time.time() - t0:.0f} s")
    for e, d in bad.items(): print(f"  {e:08x} {'; '.join(d)[:200]}")

if __name__ == "__main__":
    main()
