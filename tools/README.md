# tools/ — conversor de datos

Genera `datos_convertidos/` a partir de **tu copia legal** de SKALD. El port no incluye ningún recurso del juego.

## Instalación (una vez)
Necesitas Python 3.10 o superior.
```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tools\requirements.txt
```
(En Linux/macOS: `python3 -m venv .venv && .venv/bin/pip install -r tools/requirements.txt`.)

## Uso
```powershell
.\.venv\Scripts\python.exe tools\convertir.py --juego "C:\Program Files (x86)\Steam\steamapps\common\SKALD Against the Black Priory" --limpiar
```
Tarda 1-2 minutos y ocupa unos 150 MB. Opciones:
- `--salida <carpeta>`: por defecto `datos_convertidos`.
- `--solo datos` (o `imagenes`, `audio`, separadas por comas): rehace solo una parte.
- `--calidad-audio 0.6`: compresión OGG, de 0.0 (mejor calidad) a 1.0 (más pequeño).

Para la Vita, copia el **contenido** de `datos_convertidos/` en `ux0:data/skald/`.

Vista previa de un mapa (útil para comprobar la conversión):
```powershell
.\.venv\Scripts\python.exe tools\vista_previa_mapa.py MAP_Firgol --escala 2
```

## Cómo funciona
- `skald_conv/unity.py`: abre los `.assets` del juego con [UnityPy](https://github.com/K0lb3/UnityPy) y usa el índice del
  `ResourceManager` (las rutas que el juego pasa a `Resources.Load`).
- `skald_conv/media.py`: Texture2D → PNG RGBA y AudioClip (FSB5, decodificado con el FMOD que trae UnityPy) → OGG Vorbis.
- `skald_conv/data.py`: el proyecto JSON del juego → un JSON por lista y un JSON por mapa (rejilla densa), más la validación de referencias.
- `skald_conv/codigo.py`: tablas que el juego tiene escritas en su código (posiciones del "muñeco por piezas" y
  colores marcador), leídas de tu `SKALDAssembly.dll` con [dnfile](https://github.com/malwarefrank/dnfile) y un
  pequeño intérprete de bytecode .NET. Así el repositorio no contiene código del juego.

Partes de `--solo`: `imagenes`, `audio`, `datos`, `codigo` (esta última tarda unos segundos).

El formato de salida está en [docs/formato_datos.md](../docs/formato_datos.md).
