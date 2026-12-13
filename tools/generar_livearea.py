#!/usr/bin/env python3
"""Genera el icono y la LiveArea de la Vita.

La Vita exige PNG de 8 bits con paleta: icon0 128x128, bg 840x500, startup 280x158.

Dos versiones:
- Sin opciones: arte propio (sin recursos del juego) en src/platform/vita/sce_sys/ (va en git y es la que lleva el
  .vpk que se puede compartir).
- --del-juego: con el arte de SKALD (el icono del medallón, la ilustración de portada y el logotipo), sacado de los
  datos convertidos de la copia del jugador, en livearea_juego/ (NO va en git: son recursos del juego). Si esa
  carpeta existe, CMake la usa en lugar de la propia. El .vpk resultante lleva arte del juego: es para uso personal.

Uso:
    .venv\\Scripts\\python.exe tools\\generar_livearea.py               (arte propio)
    .venv\\Scripts\\python.exe tools\\generar_livearea.py --del-juego   (arte del juego; antes, tools\\convertir.py)
"""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "src" / "platform" / "vita" / "sce_sys"
OUT_GAME = ROOT / "livearea_juego"
BACKGROUND_TOP = (18, 22, 38)
BACKGROUND_BOTTOM = (6, 8, 14)
GOLD = (214, 170, 82)
GOLD_DARK = (120, 88, 36)
TEXT = (230, 222, 200)

TEMPLATE_XML = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background>
    <image>bg.png</image>
  </livearea-background>
  <gate>
    <startup-image>startup.png</startup-image>
  </gate>
</livearea>
"""


def gradient(width, height):
    img = Image.new("RGB", (width, height))
    draw = ImageDraw.Draw(img)
    for y in range(height):
        t = y / max(1, height - 1)
        color = tuple(round(a + (b - a) * t) for a, b in zip(BACKGROUND_TOP, BACKGROUND_BOTTOM))
        draw.line([(0, y), (width, y)], fill=color)
    return img


def rune(draw, cx, cy, size, width):
    """Runa Sowilo (ᛋ) estilizada dentro de un rombo: un motivo nórdico genérico."""
    s = size / 2
    diamond = [(cx, cy - s), (cx + s * 0.8, cy), (cx, cy + s), (cx - s * 0.8, cy)]
    draw.polygon(diamond, outline=GOLD_DARK, width=max(1, width // 2))
    zigzag = [(cx + s * 0.25, cy - s * 0.6), (cx - s * 0.25, cy - s * 0.05),
              (cx + s * 0.25, cy + s * 0.05), (cx - s * 0.25, cy + s * 0.6)]
    draw.line(zigzag, fill=GOLD, width=width, joint="curve")


def font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:  # Pillow antiguo
        return ImageFont.load_default()


def save_indexed(img, path, colors=64):
    path.parent.mkdir(parents=True, exist_ok=True)
    img.convert("RGB").quantize(colors=colors, method=Image.Quantize.MEDIANCUT).save(path, optimize=True)
    print("Escrito", path.relative_to(ROOT))


def write_template(out):
    path = out / "livearea" / "contents" / "template.xml"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(TEMPLATE_XML, encoding="utf-8")
    print("Escrito", path.relative_to(ROOT))


def own_art():
    icon = gradient(128, 128)
    d = ImageDraw.Draw(icon)
    d.rectangle([2, 2, 125, 125], outline=GOLD_DARK, width=2)
    rune(d, 64, 64, 96, 9)
    save_indexed(icon, OUT / "icon0.png")

    bg = gradient(840, 500)
    d = ImageDraw.Draw(bg)
    rune(d, 640, 250, 360, 26)
    d.text((60, 190), "Skald Vita", font=font(64), fill=TEXT)
    d.text((64, 280), "Port no oficial para PS Vita", font=font(26), fill=GOLD)
    d.text((64, 320), "Requiere tu copia legal del juego original", font=font(20), fill=TEXT)
    save_indexed(bg, OUT / "livearea" / "contents" / "bg.png")

    startup = gradient(280, 158)
    d = ImageDraw.Draw(startup)
    rune(d, 60, 79, 110, 9)
    d.text((120, 60), "Skald", font=font(34), fill=TEXT)
    d.text((122, 100), "Vita", font=font(22), fill=GOLD)
    save_indexed(startup, OUT / "livearea" / "contents" / "startup.png")
    write_template(OUT)


def flatten(img):
    """RGBA -> RGB sobre negro (la LiveArea no admite transparencia)."""
    base = Image.new("RGBA", img.size, (0, 0, 0, 255))
    base.alpha_composite(img.convert("RGBA"))
    return base.convert("RGB")


def game_art(data_dir):
    images = Path(data_dir) / "images"
    needed = [images / "icon.png", images / "backgrounds" / "splashimage.png",
              images / "backgrounds" / "splashimagenologo.png", images / "backgrounds" / "logo.png"]
    missing = [str(p) for p in needed if not p.exists()]
    if missing:
        raise SystemExit("Faltan imágenes convertidas (ejecuta antes tools/convertir.py):\n  " + "\n  ".join(missing))

    # Burbuja: el icono del juego (256x256, pixel art) a la mitad sin suavizar.
    icon = Image.open(images / "icon.png").convert("RGBA").resize((128, 128), Image.NEAREST)
    save_indexed(flatten(icon), OUT_GAME / "icon0.png", colors=256)

    # Fondo: la ilustración de portada con el logotipo (480x270) al doble, sin suavizar, recortada al centro
    # (840x500: se quitan 60 px a cada lado y 20 arriba y abajo; el logotipo queda entero).
    splash = Image.open(images / "backgrounds" / "splashimage.png").convert("RGBA")
    bg = flatten(splash).resize((960, 540), Image.NEAREST).crop((60, 20, 900, 520))
    save_indexed(bg, OUT_GAME / "livearea" / "contents" / "bg.png", colors=256)

    # Imagen de inicio: la ilustración sin logotipo reducida y el logotipo (216x80) encima, nítido.
    nologo = flatten(Image.open(images / "backgrounds" / "splashimagenologo.png"))
    startup = nologo.resize((281, 158), Image.LANCZOS).crop((0, 0, 280, 158)).convert("RGBA")
    logo = Image.open(images / "backgrounds" / "logo.png").convert("RGBA")
    startup.alpha_composite(logo, ((280 - logo.width) // 2, 10))
    save_indexed(startup, OUT_GAME / "livearea" / "contents" / "startup.png", colors=256)
    write_template(OUT_GAME)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--del-juego", action="store_true", help="arte del juego en livearea_juego/ (no va en git)")
    ap.add_argument("--datos", default=str(ROOT / "datos_convertidos"), help="carpeta de los datos convertidos")
    args = ap.parse_args()
    if args.del_juego:
        game_art(args.datos)
    else:
        own_art()


if __name__ == "__main__":
    main()
