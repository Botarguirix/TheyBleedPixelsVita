"""Read-only view of a PE32 image (or a synthetic one for tests) at its virtual addresses."""
from __future__ import annotations

import hashlib
import os
import struct
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME_EXE = Path(os.environ.get("TBP_GAME", r"C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels")) / "They Bleed Pixels PC.exe"
GAME_SHA256 = "59c1be46135ef47f9ebbc87f78b2a3145c1ce9cda4ef4742d8745afb0812b478"
SECTION_EXEC = 0x20000000


@dataclass(frozen=True)
class Section:
    name: str
    start: int
    data: bytes  # padded with zeros to the virtual size
    executable: bool

    @property
    def end(self) -> int:
        return self.start + len(self.data)


class Image:
    def __init__(self, base: int, entry: int, sections: list[Section],
                 imports: dict[int, tuple[str, str]] | None = None, sha256: str = ""):
        self.base = base
        self.entry = entry
        self.sections = sorted(sections, key=lambda s: s.start)
        self.imports = imports or {}
        self.sha256 = sha256

    @classmethod
    def from_pe(cls, path: Path, expected_sha256: str | None = GAME_SHA256) -> "Image":
        """PE32 reader (sections and imports) without external dependencies."""
        raw = Path(path).read_bytes()
        digest = hashlib.sha256(raw).hexdigest()
        if expected_sha256 and digest != expected_sha256:
            raise SystemExit(f"this is not the supported game build (SHA-256 {digest})")
        u16 = lambda o: struct.unpack_from("<H", raw, o)[0]
        u32 = lambda o: struct.unpack_from("<I", raw, o)[0]
        pe = u32(0x3C)
        opt = pe + 24
        base = u32(opt + 28)
        sections = []
        for i in range(u16(pe + 6)):
            o = opt + u16(pe + 20) + 40 * i
            vsize, va, rsize, rptr = struct.unpack_from("<4I", raw, o + 8)
            data = raw[rptr:rptr + min(rsize, vsize)].ljust(vsize, b"\0")
            sections.append(Section(raw[o:o + 8].rstrip(b"\0").decode("ascii", "replace"),
                                    base + va, data, bool(u32(o + 36) & SECTION_EXEC)))
        image = cls(base, base + u32(opt + 16), sections, {}, digest)

        def text(va: int) -> str:
            return image.read(va, 256).split(b"\0")[0].decode("ascii", "replace")
        d = base + u32(opt + 104)
        while image.u32(d + 12):
            dll, iat = text(base + image.u32(d + 12)), base + image.u32(d + 16)
            names = base + (image.u32(d) or image.u32(d + 16))
            k = 0
            while thunk := image.u32(names + 4 * k):
                image.imports[iat + 4 * k] = (
                    dll, f"#ord{thunk & 0xFFFF}" if thunk >> 31 else text(base + thunk + 2))
                k += 1
            d += 20
        return image

    def section_at(self, va: int) -> Section | None:
        for s in self.sections:
            if s.start <= va < s.end:
                return s
        return None

    def is_exec(self, va: int) -> bool:
        s = self.section_at(va)
        return bool(s and s.executable)

    def read(self, va: int, size: int) -> bytes:
        s = self.section_at(va)
        if not s:
            return b""
        offset = va - s.start
        return s.data[offset:offset + size]

    def u8(self, va: int) -> int | None:
        b = self.read(va, 1)
        return b[0] if b else None

    def u32(self, va: int) -> int | None:
        b = self.read(va, 4)
        return struct.unpack("<I", b)[0] if len(b) == 4 else None

    @property
    def exec_sections(self) -> list[Section]:
        return [s for s in self.sections if s.executable]

    @property
    def data_sections(self) -> list[Section]:
        return [s for s in self.sections if not s.executable]
