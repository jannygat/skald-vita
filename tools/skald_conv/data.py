"""Conversión del proyecto JSON del juego (SkaldProject) a JSON pequeños por categoría y mapas densos.

Formato de salida documentado en docs/formato_datos.md.
"""

import json
from pathlib import Path

PROJECT_PATH = "data/builddata/skaldproject"
CREDITS_PATH = "data/credits"

# Campos que solo usa el editor oficial (el código del juego no los lee).
EDITOR_ONLY_KEYS = {"notes", "lastEdit"}

TERRAIN_CONTAINERS = ("terrainTiles", "technicalTiles", "infoTiles")


def _strip_editor_fields(value):
    if isinstance(value, dict):
        return {
            k: _strip_editor_fields(v)
            for k, v in value.items()
            if k not in EDITOR_ONLY_KEYS and not (k == "systemId" and v == "")
        }
    if isinstance(value, list):
        return [_strip_editor_fields(v) for v in value]
    return value


def _write_json(path: Path, value) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(value, f, ensure_ascii=False, separators=(",", ":"))


def _text_asset(text_assets, wanted_path):
    for path, obj in text_assets:
        if path == wanted_path:
            raw = obj.read().m_Script
            if isinstance(raw, str):
                raw = raw.encode("utf-8", "surrogateescape")
            return raw.decode("utf-8-sig")
    raise RuntimeError(f"No se encontró el recurso de texto '{wanted_path}'")


def convert_map(raw: dict) -> dict:
    """Pasa las capas de la forma dispersa del original (por tileset/subimagen) a rejillas densas.

    Cada capa tiene dos arrays de width*height enteros, índice = y*width + x:
      tileset[i]  -> índice en la lista 'tilesets' del mapa, o -1 si la casilla está vacía
      subimage[i] -> número de subimagen dentro de la hoja de ese tileset, o -1
    """
    width, height = raw["width"], raw["height"]
    size = width * height
    tilesets = []
    tileset_index = {}
    layers = []
    for layer in raw["terrainLayers"]:
        tileset = [-1] * size
        subimage = [-1] * size
        for inst in layer["instances"]:
            tid = inst["id"]
            if tid not in tileset_index:
                tileset_index[tid] = len(tilesets)
                tilesets.append(tid)
            for sub in inst["subImages"]:
                for pos in sub["positionIndexList"]:
                    if tileset[pos] != -1:
                        raise ValueError(f"{raw['id']}: dos tiles en la capa '{layer['id']}' posición {pos}")
                    tileset[pos] = tileset_index[tid]
                    subimage[pos] = sub["subImage"]
        layers.append({"name": layer["id"], "tileset": tileset, "subimage": subimage})

    def instances(key):
        return [{"x": i["pos"] % width, "y": i["pos"] // width, "id": i["id"]} for i in raw[key]["instances"]]

    return {
        "id": raw["id"],
        "width": width,
        "height": height,
        "tilesets": tilesets,
        "layers": layers,
        "characters": instances("characterLayer"),
        "props": instances("propLayer"),
        "items": instances("itemLayer"),
    }


def export_data(text_assets, out_dir: Path, log) -> dict:
    """Escribe data/, maps/ y credits.txt. Devuelve el proyecto ya limpio (para validar referencias)."""
    project = _strip_editor_fields(json.loads(_text_asset(text_assets, PROJECT_PATH)))

    data_dir = out_dir / "data"
    _write_json(data_dir / "meta.json", project["metaData"])

    containers = 0
    for top_name, top in project.items():
        if top_name in ("metaData", "mapDataContainer") or not isinstance(top, dict):
            continue
        for name, container in top.items():
            if isinstance(container, dict) and "list" in container:
                _write_json(data_dir / top_name / f"{name}.json", container["list"])
                containers += 1

    maps = project["mapDataContainer"]["mapSaveDataList"]
    for raw in maps:
        _write_json(out_dir / "maps" / f"{raw['id']}.json", convert_map(raw))

    credits = _text_asset(text_assets, CREDITS_PATH)
    (out_dir / "credits.txt").write_text(credits.replace("\r\n", "\n"), encoding="utf-8")

    log(f"  {containers} contenedores, {len(maps)} mapas")
    project["_stats"] = {"containers": containers, "maps": len(maps)}
    return project


def validate_references(project: dict, out_dir: Path) -> list:
    """Comprueba que los recursos a los que apuntan los datos existen en la salida. Devuelve avisos."""
    warnings = []
    terrain = {}
    for name in TERRAIN_CONTAINERS:
        for tile in project["terrainContainers"][name]["list"]:
            terrain[tile["id"]] = tile

    for tile in project["terrainContainers"]["terrainTiles"]["list"]:
        model = tile.get("modelPath", "")
        if model and not (out_dir / "images" / "tiles" / f"{model.lower()}.png").exists():
            warnings.append(f"tile {tile['id']}: falta images/tiles/{model.lower()}.png")
        animation = tile.get("animation", "")
        if animation and not (out_dir / "images" / "animations" / f"{animation.lower()}.png").exists():
            warnings.append(f"tile {tile['id']}: falta images/animations/{animation.lower()}.png")

    for raw in project["mapDataContainer"]["mapSaveDataList"]:
        for layer in raw["terrainLayers"]:
            for inst in layer["instances"]:
                if inst["id"] not in terrain:
                    warnings.append(f"mapa {raw['id']}: tileset desconocido {inst['id']}")

    for meta in project["data"]["mapMetaData"]["list"]:
        for key in ("musicPath", "combatMusicPath"):
            music = meta.get(key, "")
            if music and not (out_dir / "sounds" / "music" / f"{music.lower()}.ogg").exists():
                warnings.append(f"mapa {meta['id']}: falta música sounds/music/{music.lower()}.ogg")

    return sorted(set(warnings))
