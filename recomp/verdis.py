#!/usr/bin/env python3
"""Desensambla un rango del juego con nombres de importaciones y constantes: dis.py <dir hex> [n]"""
import re, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from capstone import CS_ARCH_X86, CS_MODE_32, Cs
from recomp.analysis.image import GAME_EXE, Image
EXE = GAME_EXE
def show(im, va, n):
    for ins in Cs(CS_ARCH_X86, CS_MODE_32).disasm(im.read(va, n * 15), va, n):
        note = ""
        for h in re.findall(r"0x([0-9a-f]{6,8})", ins.op_str):
            v = int(h, 16)
            if v in im.imports: note += f" <{im.imports[v][1]}>"
            elif im.section_at(v) and not im.is_exec(v):
                b = im.read(v, 60).split(b"\0")[0]
                if len(b) > 3 and all(31 < x < 127 for x in b): note += f" '{b.decode()}'"
                elif "qword" in ins.op_str: note += f" ={struct.unpack('<d', im.read(v, 8))[0]:g}"
                elif ins.mnemonic[0] == "f" and "dword" in ins.op_str and not ins.mnemonic.startswith("fi"): note += f" ={struct.unpack('<f', im.read(v, 4))[0]:g}"
        print(f"{ins.address:x} {ins.mnemonic} {ins.op_str}{note}")
if __name__ == "__main__":
    im = Image.from_pe(EXE); n = int(sys.argv[-1]) if len(sys.argv) > 2 else 40
    for a in sys.argv[1:-1] if len(sys.argv) > 2 else sys.argv[1:]:
        print("---", a); show(im, int(a, 16), n)
