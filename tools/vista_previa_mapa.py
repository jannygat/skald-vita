#!/usr/bin/env python3
"""Dibuja un mapa de datos_convertidos/ en un PNG (sin luz, niebla, props ni personajes).

Sirve para comprobar la conversión y como referencia de cómo debe dibujar el motor:
  - subimágenes contadas desde ABAJO de la hoja (convención de Unity),
  - eje Y del mapa hacia ARRIBA (y=0 es la fila inferior de la pantalla).

Uso: python tools/vista_previa_mapa.py MAP_ShipHoldIntro [--datos datos_convertidos] [--salida mapa.png] [--escala 2]
"""

import argparse
import json
from pathlib import Path

from PIL import Image

TILE = 16
SKIPPED_LAYERS = {"Technical", "Info"}  # capas lógicas, el juego no las dibuja


def load_json(path: Path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def sub_image_box(sheet: Image.Image, columns: int, sub: int):
    """Rectángulo (en coordenadas PNG) de la subimagen 'sub', según TextureTools.getSubImage."""
    if sheet.width < 16:
        side = sheet.width
    elif sheet.width > 67:
        side = (sheet.width - (columns - 1)) // columns
    else:
        side = 16
    x = y_unity = 0
    if sub != 0 and sheet.width > 16:
        row, col = divmod(sub, columns)
        x, y_unity = col * (side + 1), row * (side + 1)
    y = sheet.height - y_unity - side
    return (x, y, x + side, y + side)


def render_map(data_dir: Path, map_id: str) -> Image.Image:
    tiles = {}
    for name in ("terrainTiles", "technicalTiles", "infoTiles"):
        for tile in load_json(data_dir / "data" / "terrainContainers" / f"{name}.json"):
            tiles[tile["id"]] = tile

    m = load_json(data_dir / "maps" / f"{map_id}.json")
    width, height = m["width"], m["height"]
    image = Image.new("RGBA", (width * TILE, height * TILE), (0, 0, 0, 255))
    sheets = {}
    missing = set()

    for layer in m["layers"]:
        if layer["name"] in SKIPPED_LAYERS:
            continue
        for i, (ts, sub) in enumerate(zip(layer["tileset"], layer["subimage"])):
            if ts < 0:
                continue
            tile = tiles[m["tilesets"][ts]]
            model = tile.get("modelPath", "").lower()
            if model:
                sheet_path = data_dir / "images" / "tiles" / f"{model}.png"
            elif tile.get("animation"):
                # Agua y oleaje animados: la subimagen es el fotograma actual; aquí dibujamos el 0.
                sheet_path = data_dir / "images" / "animations" / f"{tile['animation'].lower()}.png"
                sub = 0
            else:
                missing.add(tile["id"])
                continue
            if sheet_path not in sheets:
                sheets[sheet_path] = Image.open(sheet_path).convert("RGBA")
            sheet = sheets[sheet_path]
            piece = sheet.crop(sub_image_box(sheet, tile["sheetWidth"], sub))
            x, y = i % width, i // width
            image.alpha_composite(piece, (x * TILE, (height - 1 - y) * TILE))

    if missing:
        print("Tiles sin modelPath (no dibujados):", ", ".join(sorted(missing)))
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mapa", help="id del mapa, p. ej. MAP_ShipHoldIntro")
    parser.add_argument("--datos", type=Path, default=Path("datos_convertidos"))
    parser.add_argument("--salida", type=Path)
    parser.add_argument("--escala", type=int, default=1)
    args = parser.parse_args()

    image = render_map(args.datos, args.mapa)
    if args.escala > 1:
        image = image.resize((image.width * args.escala, image.height * args.escala), Image.NEAREST)
    out = args.salida or Path(f"{args.mapa}.png")
    image.save(out)
    print(f"Guardado {out} ({image.width}x{image.height})")


if __name__ == "__main__":
    main()
