"""Exportación de imágenes (PNG) y audio (OGG Vorbis)."""

import io
from pathlib import Path

import soundfile as sf

# El juego solo carga imágenes de images/ y audio de sounds/. El resto de Resources/ son restos
# (p. ej. la demo de un plugin de efecto CRT en diagnostic/ y photos/).
WANTED_PREFIXES = ("images/", "sounds/")

BLOCK_FRAMES = 65536


def _wanted(path: str) -> bool:
    return path.startswith(WANTED_PREFIXES)


def export_images(textures, out_dir: Path, log) -> int:
    """Texture2D -> PNG RGBA con filas de arriba a abajo (UnityPy ya las voltea)."""
    count = 0
    for path, obj in textures:
        if not _wanted(path):
            continue
        dest = out_dir / (path + ".png")
        dest.parent.mkdir(parents=True, exist_ok=True)
        image = obj.read().image
        if image.mode != "RGBA":
            image = image.convert("RGBA")
        image.save(dest)
        count += 1
        if count % 250 == 0:
            log(f"  imágenes: {count}")
    return count


def export_audio(clips, out_dir: Path, log, quality: float) -> int:
    """AudioClip (FSB5) -> WAV en memoria (UnityPy + FMOD) -> OGG Vorbis.

    quality: 0.0 (máxima calidad) .. 1.0 (máxima compresión), parámetro de libsndfile.
    """
    count = 0
    for path, obj in clips:
        if not _wanted(path):
            continue
        samples = obj.read().samples  # {nombre.wav: bytes}
        if not samples:
            log(f"  AVISO: audio vacío en {path}")
            continue
        wav_bytes = next(iter(samples.values()))
        data, rate = sf.read(io.BytesIO(wav_bytes), dtype="float32")
        dest = out_dir / (path + ".ogg")
        dest.parent.mkdir(parents=True, exist_ok=True)
        channels = 1 if data.ndim == 1 else data.shape[1]
        with sf.SoundFile(dest, "w", rate, channels, format="OGG", subtype="VORBIS",
                          compression_level=quality) as f:
            # libsndfile desborda la pila si se le pasa un clip largo de una vez: escribir por bloques.
            for start in range(0, len(data), BLOCK_FRAMES):
                f.write(data[start:start + BLOCK_FRAMES])
        count += 1
        if count % 20 == 0:
            log(f"  audio: {count}/{len(clips)}")
    return count
