# Formato de `datos_convertidos/` (format_version 1)

Lo genera `tools/convertir.py` a partir de la instalación del jugador. El motor lo carga desde:
- PC: `./datos_convertidos/` (o la ruta que se pase por parámetro).
- Vita: `ux0:data/skald/` (copiar dentro el **contenido** de `datos_convertidos/`).

Todas las rutas están **en minúsculas** (el juego usa `Resources.Load`, que no distingue mayúsculas): el motor debe pasar a
minúsculas cualquier ruta que construya (`"Images/Tiles/" + modelPath` → `images/tiles/<modelpath>.png`).
JSON en UTF-8 sin BOM y minificado.

```
datos_convertidos/
├── manifest.json            versión del formato, de la herramienta y del juego; recuentos
├── avisos_conversion.txt    referencias rotas encontradas al validar (informativo; hoy solo 4,
│                            de los mapas de prueba MAP_Temple y MAP_TestMap, que el juego no usa)
├── credits.txt
├── images/**.png            todas las Texture2D de Resources/ (RGBA, filas de arriba a abajo)
├── sounds/{music,musicshorts,soundfx}/*.ogg   (Vorbis, recomprimido desde FSB5)
├── data/
│   ├── meta.json            metaData del proyecto (startingMap, startingTrigger, maxLevel...)
│   └── <contenedor>/<lista>.json   p. ej. data/itemContainer/meleeWeapons.json
└── maps/<MAP_id>.json       un archivo por mapa, en rejilla densa
```

## manifest.json
```json
{ "format_version": 1, "tool_version": "0.1.0", "generated": "...", "game_version": "Core 1.0.7e",
  "starting_map": "MAP_ShipHoldIntro", "counts": { "images": 0, "sounds": 0, "containers": 0, "maps": 0 } }
```
El motor debe negarse a arrancar si `format_version` no es el que espera, y pedir que se vuelva a ejecutar el conversor.

## data/
Cada archivo es **un array** con los objetos de esa lista del proyecto original (`SKALDProjectData` en el código descompilado),
con los mismos nombres de campo. Se quitan `notes`, `lastEdit` y `systemId` vacío, que solo usa el editor.
Campos comunes: `id` (clave única que usan los scripts), `title`, `description`, `imagePath`, `modelPath`.

Contenedores (carpeta → archivos): `data/` (sceneData, mapMetaData, scriptContainer, eventContainer, encounterContainer,
variableContainer, factionData, storeData…), `itemContainer/`, `loadoutContainers/`, `cutsceneContainers/`, `propContainer/`,
`recipeContainers/`, `terrainContainers/`, `raceContainers/`, `classContainers/`, `backgroundContainers/`, `featContainers/`,
`abilityContainers/`, `conditionContainers/`, `effectContainers/`, `journalContainers/`, `vehicleContainer/`,
`achievementContainers/`, `apperanceElementContainers/`, `characterContainer/`, `animationContainer/`, `questContainers/`,
`uiContainer/`, `encylopediaContainer/`, `enchantmentContainers/`. (Las erratas, como `apperance` o `encylopedia`, son del original.)

## maps/<MAP_id>.json
```json
{
  "id": "MAP_ShipHoldIntro", "width": 16, "height": 24,
  "tilesets": ["TER_FloorWood", "TER_ShipHold", "..."],
  "layers": [
    { "name": "Ground 1", "tileset": [-1, 0, 0, ...], "subimage": [-1, 193, 193, ...] },
    ...
  ],
  "characters": [{ "x": 3, "y": 4, "id": "..." }],
  "props":      [{ "x": 4, "y": 6, "id": "PRO_AscendShipStairs" }],
  "items":      [{ "x": 4, "y": 8, "id": "LOA_Potatos" }]
}
```
- `layers` va en el orden del original: Ground 1-3, Wall 1-3, Decorations 1-3, Technical y, a veces, Info.
  El juego agrupa las capas cuyo nombre contiene "Ground" (suelo) y el resto (por encima), conservando ese orden (`MapTileGrid.populateTileMap`).
- `tileset[i]` / `subimage[i]`: casilla `i = y*width + x`; `-1` = vacía. `tileset` es un índice en `tilesets`, cuyos ids están en
  `data/terrainContainers/{terrainTiles,technicalTiles,infoTiles}.json`.
- **El eje Y va hacia ARRIBA**, como en el original (Unity): `y = 0` es la fila **inferior** en pantalla
  (`MapIllustrator` dibuja la Y de tile más alta en la parte superior). Se mantienen las coordenadas originales porque los
  scripts las usan (`{gotoMap|MAP_Firgol;79;30}`); es el motor quien invierte al dibujar: `filaPantalla = height - 1 - y`.
- Se mantienen las mismas coordenadas en `characters`, `props` e `items`.
- `Technical` e `Info` son capas lógicas (bloqueos, información) y no se dibujan.
- Los metadatos del mapa (título, música, luz, mapas vecinos, triggers) están en `data/data/mapMetaData.json`, con el mismo `id`.

## Hojas de sprites y subimágenes
Un tile (`terrainTiles`) apunta a `images/tiles/<modelPath>.png`. Campos: `sheetWidth` = columnas, `sheetPixelWidth` = lado del
tile (16), `sheetPadding` = separación (1 px). Regla del original (`TextureTools.getSubImage`):

```
lado    = (anchoHoja - (columnas - 1)) / columnas      // 16 si la hoja mide 271 px y tiene 16 columnas
fila    = sub / columnas ;  col = sub % columnas
x       = col * (lado + 1)
yUnity  = fila * (lado + 1)                            // ¡Unity cuenta filas desde ABAJO!
yPNG    = altoHoja - yUnity - lado                     // en nuestros PNG (de arriba a abajo)
```
Casos especiales del original: una hoja de ≤16 px de ancho siempre devuelve la esquina (0,0) de Unity (abajo a la izquierda);
una de <16 px de ancho usa su ancho como lado, y una de 16-67 px usa lado 16.
`tools/vista_previa_mapa.py` implementa esta regla y sirve de referencia (genera un PNG de cualquier mapa).

**Tiles animados (agua, oleaje, cloacas):** no tienen `modelPath`; usan `animation` → `images/animations/<animation>.png`,
y la subimagen dibujada es el fotograma actual de la animación, no la guardada en el mapa (`MapTile`, `MapIllustrator`).
Si `animateAsWater`, el fotograma es `(x + frameAgua) % 4`.

## data/codigo/ — tablas que el juego tiene dentro de su código
No están en los archivos de datos del juego sino escritas en su código (`SKALDAssembly.dll`). El conversor las
extrae de la DLL del jugador interpretando el bytecode .NET (`tools/skald_conv/codigo.py`), para no meter código del
juego en el repositorio. Si faltan, el motor dibuja el grupo con un sprite provisional.

- `desplazamientos_modelo.json` (FrameOffsetControl): para cada parte del "muñeco por piezas" (`legs`, `torso`,
  `cloak`, `arms`, `head`, `shield`, `light`, `weapon`, `swoosh`, `banner`, `global`), un objeto
  `{ "fotograma_de_animación": [x, y, subimagen, rotarIzquierda, espejo] }`. Los valores ya incluyen el desplazamiento
  base del contenedor y el de su "ancla" (el torso cuelga de las piernas; cabeza, brazos y capa del torso; escudo,
  luz y arma de los brazos). Cada parte se dibuja en una imagen de 46x46 en (15 + x, y), con la fila 0 abajo.
- `colores_marcador.json` (C64Color): `{ "SWAP_SKIN": "FF0000", "SWAP_SKIN_SHADE": "FF00FF", … }`. Las imágenes de
  personajes usan estos colores puros como marcadores; el juego los sustituye por los colores del aspecto del
  personaje (`uiContainer/colorData`: color y su sombra).

## Audio
`sounds/music/<musicPath>.ogg` (pistas largas), `sounds/musicshorts/` (versiones cortas), `sounds/soundfx/`.
Los nombres coinciden con `musicPath` / `combatMusicPath` de `mapMetaData` en minúsculas.
