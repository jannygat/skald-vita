"""Lectura de los archivos de Unity del juego con UnityPy.

El juego carga todo con Resources.Load(ruta), así que el índice útil es el
m_Container del ResourceManager: ruta en minúsculas -> objeto Unity.
"""

from pathlib import Path

import UnityPy

DATA_DIR_NAME = "SKALD Against the Black Priory_Data"


def find_data_dir(game_dir: Path) -> Path:
    """Acepta la carpeta de instalación o directamente la carpeta *_Data."""
    game_dir = Path(game_dir)
    if (game_dir / "globalgamemanagers").exists():
        return game_dir
    candidate = game_dir / DATA_DIR_NAME
    if (candidate / "globalgamemanagers").exists():
        return candidate
    raise FileNotFoundError(
        f"No encuentro '{DATA_DIR_NAME}' en {game_dir}. "
        "Indica la carpeta de instalación del juego (la que contiene el .exe)."
    )


def load_resources(game_dir: Path):
    """Devuelve {tipo_unity: [(ruta, objeto), ...]} con los recursos de Resources/."""
    env = UnityPy.load(str(find_data_dir(game_dir)))
    managers = [o for o in env.objects if o.type.name == "ResourceManager"]
    if not managers:
        raise RuntimeError("No se encontró el ResourceManager: ¿es una instalación válida de SKALD?")

    by_type = {}
    for path, pptr in managers[0].read().m_Container:
        if pptr.m_PathID == 0:  # entradas vacías
            continue
        obj = pptr.deref()
        by_type.setdefault(obj.type.name, []).append((path.lower(), obj))
    return by_type
