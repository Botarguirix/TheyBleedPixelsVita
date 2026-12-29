#!/usr/bin/env python3
"""Cambia en las imágenes de TU copia las referencias al mando de PC por las de la PS Vita.
  vita_art.py            deja las imágenes cambiadas en work/vita_art/ (no se suben);
                         pack_images.py las usa en lugar de las originales.
- El mando de Xbox de la pantalla de carga pasa a ser una PS Vita en pixel art (dibujada aquí).
- «gamepad» pasa a «PS Vita».
- «Control Setup» pierde la columna del teclado (el cursor y las teclas los quita el propio port).
- L1/L2 y R1/R2 pasan a ser L y R: la Vita solo tiene dos gatillos. Se usan los dibujos L y R del propio juego.
Los botones de PlayStation ya vienen en el juego y los elige él solo."""
import os
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get("TBP_GAME", r"C:/Program Files (x86)/Steam/steamapps/common/they bleed pixels")) / "Content"
OUT = ROOT / "work/vita_art"

def vita():
    """La consola a un tercio de su tamaño: el juego dibuja sus mandos con puntos de 3x3."""
    im = Image.new("RGBA", (58, 30)); d = ImageDraw.Draw(im)
    edge, body, shade, light, screen = (67, 59, 77, 255), (57, 55, 66, 255), (39, 37, 47, 255), (112, 108, 128, 255), (24, 22, 32, 255)
    d.rounded_rectangle((5, 0, 17, 5), 2, fill=shade, outline=light); d.rounded_rectangle((40, 0, 52, 5), 2, fill=shade, outline=light)  # L y R
    d.rounded_rectangle((0, 2, 57, 29), 12, fill=body, outline=(204, 206, 225, 255))
    d.line((12, 3, 45, 3), fill=light); d.arc((2, 8, 55, 28), 20, 160, fill=shade)
    d.rectangle((13, 5, 44, 23), fill=screen, outline=edge)
    d.polygon([(30, 6), (36, 6), (22, 22), (16, 22)], fill=(52, 48, 72, 255)); d.polygon([(39, 6), (41, 6), (27, 22), (25, 22)], fill=(52, 48, 72, 255))
    d.rectangle((6, 7, 7, 13), fill=(204, 206, 225, 255)); d.rectangle((4, 9, 9, 11), fill=(204, 206, 225, 255)); d.point((6, 10), fill=shade); d.point((7, 10), fill=shade)
    for x, y, c in ((50, 7, (99, 200, 170, 255)), (53, 10, (232, 110, 80, 255)), (50, 13, (150, 160, 215, 255)), (47, 10, (210, 130, 180, 255))):
        d.rectangle((x, y, x + 1, y + 1), fill=c)
    for x in (5, 47):  # palancas
        d.ellipse((x, 16, x + 6, 22), fill=shade, outline=light); d.point((x + 2, 18), fill=light)
    d.rectangle((26, 26, 31, 26), fill=light)  # botón PS
    d.point((50, 25), fill=light); d.point((52, 25), fill=light)  # SELECT y START
    return im.resize((174, 90), Image.NEAREST)

def controllers():
    """Las cuatro casillas (Xbox 360, One, Pro, PS4) quedan con la Vita, y el adorno detrás."""
    im = Image.open(GAME / "controllers.png").convert("RGBA")
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if a and not (abs(r - 107) < 6 and abs(g - 70) < 6 and abs(b - 62) < 6): px[x, y] = (0, 0, 0, 0)
    for slot in range(4): im.alpha_composite(vita(), (0, slot * 129 + 18))
    return im

def shoulders(path, x, y):
    """(x, y): esquina de la casilla 48x48 del dibujo L de Switch; R va al lado y la fila de PlayStation, debajo."""
    im = Image.open(GAME / path).convert("RGBA")
    left, right = im.crop((x, y, x + 48, y + 48)), im.crop((x + 48, y, x + 96, y + 48))
    for k, cell in enumerate((left, right, left, right)):  # L1 R1 L2 R2
        im.paste(cell, (x + 48 * k, y + 48))
    return im

def loading():
    """La pantalla «recomienda usar un mando»: se vuelve a escribir su segunda línea."""
    im = Image.open(GAME / "0/loading_background.jpg").convert("RGB")
    box = (140, 297, 1140, 345)
    ink = max((im.getpixel((x, y)) for x in range(150, 500) for y in range(305, 340)), key=sum)
    ImageDraw.Draw(im).rectangle(box, fill=im.getpixel((box[2], box[1])))
    fonts = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
    path = str(next(p for p in (fonts / "GOUDOSB.TTF", GAME / "Fonts/GL-AntiquePlus.ttf") if p.exists()))
    size = 20  # la misma altura de letra que la línea original, que medía 790 puntos de ancho
    while ImageFont.truetype(path, size + 1).getlength("the use of a gamepad to all prospective students.") <= 790: size += 1
    ImageDraw.Draw(im).text((154, 320), "the use of a PS Vita to all prospective students.", font=ImageFont.truetype(path, size), fill=ink, anchor="lm")
    mando(im)
    return im

def mando(im):
    """El fondo lleva además el mando de Xbox dibujado: se busca y se cambia por la casilla nueva."""
    old = Image.open(GAME / "controllers.png").convert("RGBA").crop((0, 0, 170, 125))
    want = [(x, y, old.getpixel((x, y))[:3]) for y in range(8, 120, 9) for x in range(8, 165, 9) if old.getpixel((x, y))[3] == 255]
    error = lambda ox, oy, n: sum(abs(a - b) for x, y, c in want[::n] for a, b in zip(im.getpixel((ox + x, oy + y)), c))
    ox, oy = min(((x, y) for y in range(90, 200) for x in range(90, 260)), key=lambda p: error(*p, 7))
    ox, oy = min(((x, y) for y in range(oy - 3, oy + 4) for x in range(ox - 3, ox + 4)), key=lambda p: error(*p, 1))
    assert error(ox, oy, 1) < 40 * 3 * len(want), "no encuentro el mando en la pantalla de carga"
    new = controllers().crop((0, 0, 176, 129))
    ImageDraw.Draw(im).rectangle((ox, oy, ox + 175, oy + 128), fill=(0, 0, 0))
    im.paste(new, (ox, oy), new)
    ImageDraw.Draw(im).rectangle((ox + 130, oy + 122, ox + 175, oy + 136), fill=(0, 0, 0))  # resto de un mango del viejo

def control_setup():
    """«Control Setup» sin la mitad del teclado. La imagen son paneles de 1280x720 en dos columnas; a la derecha de
    cada uno está el de «Options», casi todo papel en blanco: de ahí sale el parche."""
    im = Image.open(GAME / "0/Screens/scr_06_optionsback.jpg").convert("RGB")
    for top in (0, 720):
        # cada trozo del mismo sitio de su panel, para que los bordes oscuros del papel coincidan
        im.paste(im.crop((1280 + 560, top + 74, 2560, top + 720)), (560, top + 74))
        im.paste(im.crop((1280 + 600, top + 74, 1280 + 710, top + 720)), (450, top + 74))  # aquí el panel de opciones tiene sus botones
    return im

def main():
    def save(im, rel):
        (OUT / rel).parent.mkdir(parents=True, exist_ok=True); im.save(OUT / rel, **({"quality": 95} if rel.endswith(".jpg") else {})); print(rel)
    save(controllers(), "controllers.png")
    for lang in ("0", "1"):
        save(shoulders(f"{lang}/Screens/scr_05_options.png", 200, 749), f"{lang}/Screens/scr_05_options.png")
        save(shoulders(f"{lang}/Screens/tutorial.png", 1199, 2782), f"{lang}/Screens/tutorial.png")
    save(loading(), "0/loading_background.jpg")
    save(control_setup(), "0/Screens/scr_06_optionsback.jpg")
    japanese = GAME / "1/loading_background-console.jpg"  # sin mención del mando
    if japanese.exists(): save(Image.open(japanese).convert("RGB"), "1/loading_background.jpg")

if __name__ == "__main__": main()
