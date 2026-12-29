#!/usr/bin/env python3
"""Convierte el sonido de tu copia en un solo archivo para el reproductor propio (recomp/host/mixer.c).
  pack_sound.py [salida]          por defecto work/sonido/sound.tbs
  pack_sound.py --raw [salida]    la música sin comprimir (≈435 MiB en vez de ≈110), para comparar
Usa las DLL de sonido del propio juego (tools/banco_fmod.c, 32 bits) para sacar nombres y audio, y para medir
en silencio el volumen y el tono al azar de cada evento. El juego solo se lee. Necesita numpy y mingw32."""
import argparse, itertools, math, os, shutil, struct, subprocess, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get("TBP_GAME", r"C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels"))
MINGW32 = Path(r"C:/msys64/mingw32/bin")
HELPER = ROOT / "build/pc/banco_fmod.exe"
WORK = ROOT / "work/sonido"
BLOCK = 1024            # muestras por bloque de ADPCM (igual en mixer.c)
LATENCY = 6144          # silencio inicial de la salida del motor original
# Parámetro «Pitch» de los dos efectos que lo usan: semitonos = base + tramo * valor (medido)
PITCH = {"SND_AUTO_SIGIL_METER_UP": (2.5, 11.0), "SND_AUTO_WALLSLIDE": (0.25, 4.0)}

def helper():
    source = ROOT / "tools/banco_fmod.c"
    if not HELPER.exists() or HELPER.stat().st_mtime < source.stat().st_mtime:
        HELPER.parent.mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, PATH=str(MINGW32) + os.pathsep + os.environ.get("PATH", ""))
        subprocess.run([str(MINGW32 / "gcc.exe"), "-O2", "-w", str(source), "-static", "-o", str(HELPER)], env=env, check=True)

def engine(lines):
    """Toca los eventos pedidos con el motor original y devuelve lo que sale (estéreo, 48 kHz)."""
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        subprocess.run([str(HELPER), str(GAME), d, "--medir"], input="\n".join(lines) + "\n", text=True, check=True, capture_output=True)
        return np.fromfile(d + "/medida.wav", np.int16, offset=68).reshape(-1, 2).astype(np.float64)

# ---- lectura del banco -------------------------------------------------------------------------
def read_bank():
    data = (GAME / "Content/Master Bank.bank").read_bytes()
    def walk(a, end, out):
        while a + 8 <= end:
            tag = data[a:a + 4]; n = struct.unpack_from("<I", data, a + 4)[0]
            if tag in (b"RIFF", b"LIST"):
                node = (data[a + 8:a + 12].decode(), []); out.append(node); walk(a + 12, a + 8 + n, node[1])
            else:
                out.append((tag.decode(), data[a + 8:a + 8 + n]))
            a += 8 + n + (n & 1)
    tree = []; walk(0, len(data), tree)
    records, groups = {}, {}
    def index(nodes):
        for tag, value in nodes:
            if isinstance(value, list):
                groups.setdefault(tag, []).append(value); index(value)
            else:
                records.setdefault(tag, []).append(value)
    index(tree)
    return records, groups

def guid(b, at=0): return b[at:at + 16]

def parse(records, groups, names):
    wave_index = {guid(v): struct.unpack_from("<I", v, 22)[0] for v in records["WAV "]}
    choices = {guid(v): [wave_index[guid(v, 16)]] for v in records["WAIB"]}
    for group in groups["MUIT"]:
        d = dict((t, v) for t, v in group if not isinstance(v, list))
        playlist = d["PLST"]
        choices[guid(d["MUIB"])] = [choices[guid(playlist, 12 + 20 * i)][0] for i in range((len(playlist) - 13) // 20)]
    loops = {guid(v) for v in records.get("TRNB", [])}
    timeline = {guid(v, 16): v for v in records["TLNB"]}
    # volumen de cada tramo de la cadena de mezcla y cambios de tono al azar
    buses = {}
    for group, tag in (("IBUS", "IBSB"), ("GBUS", "GBSB"), ("MBUS", "MBSB")):
        for g in groups[group]:
            d = dict((t, v) for t, v in g if not isinstance(v, list))
            bus = d["BUS "]; at = bus.find(bytes.fromhex("ffffff7f"))
            parent = guid(d[tag], 18) if tag != "MBSB" else None
            buses[guid(d[tag])] = (parent, struct.unpack_from("<f", bus, at - 8)[0])
    modulated = {guid(v, 18) for v in records.get("MODB", []) if len(v) == 50}
    events = []
    for v in records["EVTB"]:
        path = names[guid(v)]
        tl = timeline[guid(v)]
        layers = [choices[guid(tl, o)] for o in range(32, len(tl) - 23) if guid(tl, o) in choices]
        chain = [guid(v, 48)]; parent = buses[chain[0]][0]
        while parent in buses:
            chain.append(parent); parent = buses[parent][0]
        if guid(v, 64) not in chain:
            chain.append(guid(v, 64))
        events.append(dict(path=path, layers=layers, db=sum(buses[x][1] for x in chain),
                           loop=any(tl.find(x) >= 0 for x in loops),
                           music="MUSIC" in path, random=guid(v, 64) in modulated,
                           positional=False, damage=False))
    params = {guid(v): v[23:23 + struct.unpack_from("<H", v, 21)[0]].decode() for v in records["PRMB"]}
    by_id = {guid(v): e for v, e in zip(records["EVTB"], events)}
    for v in records["PMLB"]:
        name = params[guid(v, 16)]; e = by_id[guid(v, 32)]
        e["positional"] |= name in ("PosX", "PosY")
        e["damage"] |= name == "Damage"
    return events

def wav(i):
    with wave.open(str(WORK / f"{i}.wav")) as w:
        a = np.frombuffer(w.readframes(w.getnframes()), np.int16)
        return a.reshape(-1, w.getnchannels()), w.getframerate()

def envelope(power):
    """Energía cada 10 ms: sirve para reconocer qué sonido ha salido aunque cambie un poco el tono."""
    return np.sqrt(np.add.reduceat(power, np.arange(0, len(power), 480)))

def measure_gain(event):
    """Volumen real de un evento: energía que sale / energía del sonido (o sonidos) que ha elegido."""
    short = event["path"].rsplit("/", 1)[-1]
    limit = 48000 * 20
    powers = []
    for layer in event["layers"]:
        options = []
        for i in layer:
            x = wav(i)[0][:limit].astype(np.float64)
            options.append((x ** 2).sum(1) * (2 if x.shape[1] == 1 else 1))
        powers.append(options)
    longest = max(len(x) for options in powers for x in options)
    args = "|PosX=0|PosY=0" if event["positional"] else "|Damage=0" if event["damage"] else "|Pitch=0" if short in PITCH else ""
    blocks = (longest + LATENCY) // 1024 + 8
    out = engine([f"{blocks} {event['path']}{args}"])[LATENCY:]
    heard = np.zeros(max(longest, len(out)))
    heard[:len(out)] = (out ** 2).sum(1)
    heard = heard[:longest]
    if short in PITCH:      # suena más agudo: dura menos
        longest = int(longest / 2 ** (PITCH[short][0] / 12))
        heard = heard[:longest]
    best = None
    for combo in itertools.product(*powers):
        total = np.zeros(len(heard))
        for x in combo:
            total[:min(len(x), len(total))] += x[:len(total)]
        a, b = envelope(heard), envelope(total)
        score = float(a @ b) / max(float(np.linalg.norm(a) * np.linalg.norm(b)), 1e-9)
        if best is None or score > best[0]:
            best = (score, total)
    n = int(np.flatnonzero(best[1])[-1]) + 1
    a, b = float(heard[:n].sum()), float(best[1][:n].sum())
    return math.sqrt(a / b) if a and b else None

def measure_pitch(event):
    """Margen del tono al azar (en semitonos): se toca muchas veces y se mira cuánto dura cada una."""
    if not event["random"]:
        return 0.0, 0.0
    source = max((wav(i)[0] for layer in event["layers"] for i in layer), key=len)
    frames = len(source)
    if len(event["layers"]) != 1 or len(event["layers"][0]) != 1 or event["loop"]:
        return -0.75, 0.75          # con varios sonidos la duración no sirve: margen típico
    args = "|PosX=0|PosY=0" if event["positional"] else ""
    out = engine([f"{(frames + LATENCY) // 1024 + 16} {event['path']}{args}"] * 24)
    on = np.flatnonzero(np.abs(out).max(1) > 2)
    cut = np.flatnonzero(np.diff(on) > 3000)
    lengths = (np.r_[on[cut], on[-1]] - np.r_[on[0], on[cut + 1]]).astype(float)
    if len(lengths) < 8 or lengths.min() < frames * 0.5:
        return -0.75, 0.75
    half = 6 * math.log2(lengths.max() / lengths.min())
    middle = -12 * math.log2(float(np.median(lengths)) / frames)
    middle = max(-1.0, min(1.0, middle))
    return round(middle - half, 2), round(middle + half, 2)

# ---- ADPCM (IMA) por bloques independientes, todos a la vez ------------------------------------
STEPS = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
                  130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166,
                  1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
                  8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767], np.int32)
MOVES = np.array([-1, -1, -1, -1, 2, 4, 6, 8], np.int32)

def adpcm(pcm):
    """pcm: (muestras, canales) int16. Bloque: por canal 2 B de predicción, 1 B de paso, 1 B libre; luego 512 B por canal."""
    frames, ch = pcm.shape
    blocks = (frames + BLOCK - 1) // BLOCK
    x = np.zeros((blocks, BLOCK, ch), np.int32)
    x.reshape(-1, ch)[:frames] = pcm
    x = x.transpose(0, 2, 1).reshape(blocks * ch, BLOCK)
    predictor = x[:, 0].copy()
    start = np.abs(np.diff(x[:, :32], axis=1)).mean(axis=1)
    index = np.clip(np.searchsorted(STEPS, start), 0, 88).astype(np.int32)
    first_predictor, first_index = predictor.copy(), index.copy()
    nibbles = np.zeros((blocks * ch, BLOCK), np.uint8)
    for k in range(BLOCK):
        step = STEPS[index]
        diff = x[:, k] - predictor
        sign = (diff < 0).astype(np.int32) * 8
        code = np.minimum(np.abs(diff) * 4 // step, 7)
        delta = (step >> 3) + np.where(code & 4, step, 0) + np.where(code & 2, step >> 1, 0) + np.where(code & 1, step >> 2, 0)
        predictor = np.clip(predictor + np.where(sign, -delta, delta), -32768, 32767)
        index = np.clip(index + MOVES[code], 0, 88)
        nibbles[:, k] = code | sign
    head = np.zeros((blocks * ch, 4), np.uint8)
    head[:, 0] = first_predictor & 255; head[:, 1] = (first_predictor >> 8) & 255; head[:, 2] = first_index
    packed = nibbles[:, 0::2] | (nibbles[:, 1::2] << 4)
    return np.concatenate([head.reshape(blocks, -1), packed.reshape(blocks, -1)], axis=1).tobytes()

# ---- archivo -----------------------------------------------------------------------------------
# cabecera: "TBS1", eventos, sonidos; 90 × evento; 125 × sonido; audio. Igual que en mixer.c.
EVENT = struct.Struct("<64s4BfffffHH2x12H12H2x")
SOUND = struct.Struct("<IIIBB2x")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out", nargs="?", default=str(WORK / "sound.tbs"))
    p.add_argument("--raw", action="store_true")
    a = p.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    helper()
    subprocess.run([str(HELPER), str(GAME), str(WORK)], check=True)
    names = {}
    for line in (WORK / "events.txt").read_text().splitlines():
        h, path = line.split(" ", 1); names[bytes.fromhex(h)] = path
    events = parse(*read_bank(), names)
    with ThreadPoolExecutor(3) as pool:
        gains = list(pool.map(measure_gain, events))
        ranges = list(pool.map(measure_pitch, events))
    music = {i for e in events if e["music"] for layer in e["layers"] for i in layer}
    count = 1 + max(i for e in events for layer in e["layers"] for i in layer)

    sounds, chunks = [], []
    base = 12 + EVENT.size * len(events) + SOUND.size * count
    offset = base
    for i in range(count):          # primero los efectos (se cargan juntos), luego la música
        sounds.append(None)
    for i in sorted(range(count), key=lambda i: (i in music, i)):
        pcm, rate = wav(i)
        assert rate == 48000
        codec = 1 if i in music and not a.raw else 0
        blob = adpcm(pcm) if codec else pcm.astype("<i2").tobytes()
        sounds[i] = SOUND.pack(offset, len(blob), len(pcm), pcm.shape[1], codec)
        chunks.append(blob); offset += len(blob) + (-len(blob) & 3); chunks.append(bytes(-len(blob) & 3))

    table = []
    for e, gain, (lo, hi) in zip(events, gains, ranges):
        short = e["path"].rsplit("/", 1)[-1]
        chain = 10 ** (e["db"] / 20)
        if gain is None:
            gain = chain
        layers = (e["layers"] + [[], []])[:2]
        assert len(e["layers"]) <= 2 and all(len(x) <= 12 for x in layers), e["path"]
        pitch = PITCH.get(short, (0.0, 0.0))
        flags = e["loop"] * 1 | e["positional"] * 2 | e["damage"] * 4
        table.append(EVENT.pack(e["path"].encode(), e["music"], flags, len(e["layers"]), 0, gain, lo, hi, *pitch,
                                len(layers[0]), len(layers[1]), *(layers[0] + [0] * 12)[:12], *(layers[1] + [0] * 12)[:12]))
        print(f"{short:34} vol {gain:.3f} (banco {chain:.3f}) tono {lo:+.2f} {hi:+.2f}{' bucle' if e['loop'] else ''}")
    out = Path(a.out); out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(struct.pack("<4sII", b"TBS1", len(events), count)); f.write(b"".join(table)); f.write(b"".join(sounds))
        for chunk in chunks:
            f.write(chunk)
    for i in range(count):
        (WORK / f"{i}.wav").unlink()
    print(f"{out}: {out.stat().st_size >> 20} MiB")

if __name__ == "__main__":
    main()
