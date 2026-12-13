# Skald Vita

**Port no oficial de *SKALD: Against the Black Priory* para PlayStation Vita (homebrew) y PC.**

> *Unofficial PS Vita / PC port of SKALD: Against the Black Priory, rewritten from scratch in C++17. No game files
> are included: you need your own copy of the PC game, and a converter extracts the data from it. The documentation
> is in Spanish.*

Es una reimplementación desde cero, en C++17, del motor y de la lógica del juego original: la misma interfaz, las
mismas reglas, las mismas escenas y el mismo combate, a 960×544 (la resolución del original, 480×270, al doble).
Los gráficos, textos, mapas, música y sonidos **no están en este repositorio**: un conversor los saca de **tu**
copia del juego.

## Aviso legal

- Proyecto de aficionado, **sin relación** con Anders Lauridsen ni con Raw Fury, autor y editora de *SKALD: Against
  the Black Priory*. El juego, su nombre, su arte, sus textos y su música son de sus propietarios.
- Este repositorio no contiene ni reparte nada del juego (ni recursos ni su código). Para jugar hace falta
  **comprar el juego** (versión de PC) y convertir tus propios archivos.
- Si te gusta, apoya a sus autores comprando el original.

## Estado

Está portado prácticamente todo el juego:

- Menús, ajustes, partidas guardadas, sonido y música.
- Creación de personaje: dificultad, clase, trasfondo, atributos, dotes, aspecto y nombre.
- Exploración: mapas con luz, niebla y clima, personajes, escenas y diálogos (con el intérprete de scripts del
  original), misiones y diario.
- Combate por turnos: hechizos, maniobras, objetos, estados y efectos.
- Inventario, tiendas, campamento, cerraduras y artesanía.
- Mapa del mundo: encuentros aleatorios y barcos.
- Mercenarios y el final del juego.

**En la PS Vita** va a 60 FPS en lo probado hasta ahora: la creación de personaje, la intro en el barco, el
inventario y las fichas, los combates y el sonido. Otras partes (tiendas, barcos, encuentros, artesanía, el
final…) funcionan en el PC, pero aún no se han probado en la consola. Tampoco se ha jugado aún una partida
completa de principio a fin: si encuentras un fallo, abre un *issue* con el archivo de registro
(`ux0:data/skald/skald.log`).

**No se porta:** los módulos de mod.io, lo que depende de Steam (los logros son locales) y el filtro CRT.

## Qué necesitas

- **El juego:** *SKALD: Against the Black Priory* para PC (probado con la versión de Steam; la edición Deluxe
  también se reconoce).
- **Un PC con Windows** y [Python](https://www.python.org/) 3.10 o superior (probado con 3.13), para convertir
  los datos.
- **Para jugar en la Vita:** una PS Vita con HENkaku/Enso y [VitaShell](https://github.com/TheOfficialFloW/VitaShell).
- **Para compilar** (opcional si usas el `.vpk` de *Releases*): MSYS2 para el PC, y Linux o WSL con
  [VitaSDK](https://vitasdk.org/) para la Vita.

## 1. Convertir los datos de tu copia del juego

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tools\requirements.txt
.\.venv\Scripts\python.exe tools\convertir.py --juego "C:\Program Files (x86)\Steam\steamapps\common\SKALD Against the Black Priory" --limpiar
```

Tarda un par de minutos y crea la carpeta `datos_convertidos/` (unos 150 MB). Más detalles en
[tools/README.md](tools/README.md).

## 2. Jugar en la PS Vita

1. Descarga `skald.vpk` de la página de *Releases* (o compílalo, ver abajo).
2. Copia el **contenido** de `datos_convertidos/` a `ux0:data/skald/` en la Vita.
3. Instala el `.vpk` con VitaShell.

Paso a paso y todos los controles: **[docs/instalar_en_vita.md](docs/instalar_en_vita.md)**.

### Controles en la Vita (resumen)

| Botón | Acción |
|---|---|
| Cruceta / stick izquierdo | moverse, elegir opción |
| ✕ (o R) | usar, confirmar, atacar |
| ○ | menú de la partida, cancelar |
| □ / △ | inventario / ficha del personaje |
| START | diario y misiones |
| SELECT | guardado rápido (mantenido: estadísticas de rendimiento) |
| Stick derecho + L | cursor (el ratón del original) |
| Pantalla táctil | tocar = clic; mantener = examinar |
| Panel trasero | izquierda: siguiente personaje; derecha: siguiente pestaña |

## 3. Jugar en el PC (Windows + MSYS2)

Instala [MSYS2](https://www.msys2.org/) y, en su consola UCRT64:

```
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_mixer
```

Después, en PowerShell, desde la carpeta del proyecto:

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
cmake -S . -B build -G Ninja
cmake --build build
.\build\skald.exe
```

Se juega con teclado y ratón, o con mando, como el original. Las partidas se guardan en `partidas/`. Opciones y
teclas: [docs/desarrollo.md](docs/desarrollo.md).

## 4. Compilar el `.vpk` de la Vita

Con Linux o WSL, [VitaSDK](https://vitasdk.org/) y sus paquetes de SDL2:

```bash
yes | vdpm install sdl2 sdl2_mixer
bash tools/compilar_vita.sh            # genera build-vita/skald.vpk
```

Para que la burbuja y la LiveArea usen el arte del juego, genera antes
`.venv\Scripts\python.exe tools\generar_livearea.py --del-juego`, que lo saca de tus datos convertidos. **Ese
`.vpk` lleva arte del juego: es solo para tu uso personal.** Para compartir un `.vpk`, compílalo con
`bash tools/compilar_vita.sh --publico`, que usa la LiveArea propia del port y genera
`build-vita/skald-publico.vpk`.

## Documentación

- [docs/instalar_en_vita.md](docs/instalar_en_vita.md): instalación, controles y problemas frecuentes.
- [docs/desarrollo.md](docs/desarrollo.md): estructura del código, opciones de depuración y teclas del PC.
- [docs/formato_datos.md](docs/formato_datos.md): qué genera el conversor.
- [docs/informe_fase1_arquitectura.md](docs/informe_fase1_arquitectura.md): análisis del juego original.

## Licencia

El código de este repositorio se publica con la **licencia MIT** ([LICENSE](LICENSE)). Solo cubre el código del
port: *SKALD: Against the Black Priory* y todo su contenido siguen siendo de sus autores. Las bibliotecas de
terceros (SDL2, SDL2_mixer y sus decodificadores, stb, nlohmann/json) tienen sus propias licencias:
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Créditos

- *SKALD: Against the Black Priory*: un juego de **Anders Lauridsen**, publicado por **Raw Fury**.
- Port: **somanygames**.
- Gracias a la escena de la PS Vita: VitaSDK, HENkaku, VitaShell y a los autores de SDL2, stb, nlohmann/json y
  UnityPy.
