#!/usr/bin/env python3
"""Genera datos_convertidos/ a partir de la copia legal de SKALD del jugador.

Uso:
  python tools/convertir.py --juego "C:/Program Files (x86)/Steam/steamapps/common/SKALD Against the Black Priory"
  python tools/convertir.py --juego <ruta> --solo datos          (solo JSON y mapas, rápido)

Por defecto escribe en ./datos_convertidos (en Vita se copia a ux0:data/skald/).
"""

import argparse
import json
import shutil
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from skald_conv import FORMAT_VERSION, TOOL_VERSION  # noqa: E402
from skald_conv.data import export_data, validate_references  # noqa: E402
from skald_conv.media import export_audio, export_images  # noqa: E402
from skald_conv.unity import load_resources  # noqa: E402
from skald_conv.codigo import extract_code_tables  # noqa: E402

PARTS = ("imagenes", "audio", "datos", "codigo")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--juego", required=True, type=Path, help="carpeta de instalación de SKALD")
    parser.add_argument("--salida", type=Path, default=Path("datos_convertidos"), help="carpeta de salida")
    parser.add_argument("--solo", default=",".join(PARTS), help=f"partes a generar, separadas por comas: {','.join(PARTS)}")
    parser.add_argument("--calidad-audio", type=float, default=0.6,
                        help="compresión OGG de 0.0 (mejor calidad) a 1.0 (más pequeño). Por defecto 0.6")
    parser.add_argument("--limpiar", action="store_true", help="borra la carpeta de salida antes de empezar")
    args = parser.parse_args()

    parts = {p.strip() for p in args.solo.split(",") if p.strip()}
    unknown = parts - set(PARTS)
    if unknown:
        parser.error(f"partes desconocidas: {', '.join(sorted(unknown))}")

    out = args.salida.resolve()
    if args.limpiar and out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True, exist_ok=True)

    def log(msg):
        print(msg, flush=True)

    start = time.time()
    log(f"Leyendo recursos de {args.juego} ...")
    resources = load_resources(args.juego)
    log("  " + ", ".join(f"{k}: {len(v)}" for k, v in sorted(resources.items())))

    stats = {}
    if "imagenes" in parts:
        log("Exportando imágenes ...")
        stats["images"] = export_images(resources.get("Texture2D", []), out, log)
    if "audio" in parts:
        log("Convirtiendo audio a OGG (tarda unos minutos) ...")
        stats["sounds"] = export_audio(resources.get("AudioClip", []), out, log, args.calidad_audio)

    project = None
    if "datos" in parts:
        log("Convirtiendo datos y mapas ...")
        project = export_data(resources.get("TextAsset", []), out, log)
        stats.update(project.pop("_stats"))

    if "codigo" in parts:
        log("Extrayendo tablas del código del juego (desplazamientos del modelo, colores marcador) ...")
        offsets, markers = extract_code_tables(args.juego)
        code_dir = out / "data" / "codigo"
        code_dir.mkdir(parents=True, exist_ok=True)
        (code_dir / "desplazamientos_modelo.json").write_text(json.dumps(offsets, separators=(",", ":")), encoding="utf-8")
        (code_dir / "colores_marcador.json").write_text(json.dumps(markers, indent=1), encoding="utf-8")
        stats["code_tables"] = len(offsets) + 1
        log(f"  {sum(len(v) for v in offsets.values())} desplazamientos en {len(offsets)} tablas, {len(markers)} colores marcador")

    manifest_path = out / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.exists() else {}
    manifest.update({
        "format_version": FORMAT_VERSION,
        "tool_version": TOOL_VERSION,
        "generated": datetime.now(timezone.utc).isoformat(timespec="seconds"),
    })
    # MainControl.isDeluxeEdition pregunta a Steam si está el DLC "Deluxe Edition"; aquí se mira si su contenido
    # (el mapa y los fondos de pantalla) está instalado junto al juego.
    manifest["deluxe_edition"] = (args.juego / "MapAndWallpaper").is_dir()
    if project is not None:
        manifest["game_version"] = project["metaData"].get("version", "")
        manifest["starting_map"] = project["metaData"].get("startingMap", "")
    manifest.setdefault("counts", {}).update(stats)
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False), encoding="utf-8")

    if project is not None:
        warnings = validate_references(project, out)
        report = out / "avisos_conversion.txt"
        report.write_text("\n".join(warnings) + ("\n" if warnings else ""), encoding="utf-8")
        log(f"Validación: {len(warnings)} avisos (ver {report.name})")

    log(f"Hecho en {time.time() - start:.0f} s -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
