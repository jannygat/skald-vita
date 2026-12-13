# Informe Fase 1 — Arquitectura del juego original

> Análisis propio. No contiene código ni datos del juego; solo nombres de clases/campos y conclusiones.
> Referencias: `codigo_descompilado/ilspy/` (ilspycmd 8.2) y `assets_extraidos/` (AssetRipper 2.0.0). Ambos ignorados por git.

## 1. Datos técnicos básicos

| Aspecto | Valor |
|---|---|
| Motor | Unity 2020.3.36, backend **Mono** (IL2CPP no) |
| Código del juego | `Managed/SKALDAssembly.dll` → 414 archivos C#, ~90.500 líneas |
| Resolución interna | **480×270** (`ScreenControl.GAME_WIDTH/HEIGHT`) |
| Bucle lógico | `MainControl.FixedUpdate` con paso fijo **1/60 s** |
| Renderizado | **Por software**: todo se compone en CPU sobre búferes `Color32[]` (`TextureTools.TextureData`) y se sube a una textura de Unity por frame. Solo el efecto CRT usa shaders. |
| Escenas Unity | Solo una (`level0`) con `MainControl`. No usa tilemaps, prefabs ni animator de Unity. |
| Contenido | **Un único JSON** (`Resources/data/builddata/SkaldProject.bytes`, 26 MB), el mismo formato que el editor oficial `Skald Tools/Skald Data Editor.exe`. |
| Imágenes | 2.314 PNG en `Resources/images/**` (≈176 MB descomprimidos en RGBA; ~30 MB en disco) |
| Audio | 183 OGG: 37 músicas (186 MB), 37 versiones cortas, 109 efectos |
| Guardado | `SkaldSaveControl` con `BinaryFormatter` de .NET |

**Conclusión principal:** Skald es en la práctica un motor propio escrito *dentro* de Unity. Usa Unity casi solo como
"ventana + entrada + audio + subir un framebuffer", así que un port a C++ no tiene que imitar Unity: basta con replicar su motor.

## 2. Implicaciones para el port

1. **Render:** el original pinta píxel a píxel en un búfer de 480×270. Lo más fiel y sencillo es hacer lo mismo en C++ y
   subir **una textura por frame**. En Vita (960×544) eso es **escala ×2 exacta** (960×540) con 2 px de borde arriba y abajo.
   → Con **SDL2 + SDL_Renderer** basta (una textura en streaming). vitaGL/OpenGL solo haría falta para el shader CRT (opcional).
2. **CPU de la Vita:** componer 130k píxeles por frame con mezcla alfa en un Cortex-A9 a 444 MHz es viable en C++, pero hay
   que cuidarlo: blits por filas, saltar píxeles transparentes (el original ya lo hace con `compressionOffsetArray`), y caché de
   capas estáticas del mapa. Los efectos de luz, clima y partículas son el riesgo de rendimiento.
3. **Memoria:** 176 MB de imágenes en RGBA no caben cómodamente con todo lo demás. El original ya carga bajo demanda con
   cachés (`fullImageBuffer`, `imageBuffer`, `propBuffer`, `characterBuffer`). Haremos igual, y quizá con paletas de 8 bits (el
   juego usa una paleta tipo C64: `C64Color`).
4. **JSON de 26 MB:** parsearlo entero en la Vita sería lento y gastaría mucha RAM. El conversor (Fase 2) lo partirá en
   archivos por categoría y/o lo pasará a un binario compacto.
5. **Script:** las cadenas `{metodo|arg1;arg2}` se ejecutan por reflexión sobre `DataControl` (`TextParser.callFunctionFromString`).
   Existen 456 métodos (`Skald Tools/MethodList.txt`), pero **los datos solo usan 198** (3.743 llamadas). En C++: tabla
   `nombre → función` con argumentos `std::string`. Los más usados: `clearScene`, `gotoScene`, `isCharacterAvailable`, `runScript`,
   `hasJournalEntry`, `addJournalEntry`, `spawnByProps`, `isQuestActive`…
6. **Partidas guardadas:** usan `BinaryFormatter` (formato interno de .NET). **No será práctico importar partidas del PC**;
   el port tendrá su propio formato de guardado.
7. **Steam/GOG/logros:** se eliminan (`SteamManager`, `GogManager`, `AchievementControl`, `DiscordPoster`, `FeedbackTool`).
8. `sidecontent/SkaldProject1/2.bytes` no se cargan en el código (solo `builddata/SkaldProject`). Parecen restos; se ignoran salvo que aparezca un uso.

## 3. Formato de datos (SkaldProject JSON)

Raíz con contenedores; cada uno tiene `list` de objetos con campos comunes `id`, `title`, `description`, `imagePath`,
`modelPath`, `notes`. Contenedores principales (nº de entradas):

- `mapDataContainer.mapSaveDataList` (106 mapas) y `data.mapMetaData` (86: título, música, luz, mapas vecinos/arriba/abajo, triggers de entrada).
- **Mapa** = `width`×`height` + 10 `terrainLayers` (Ground 1-3, Wall 1-3, Decorations 1-3, Technical, Info) + `characterLayer`, `propLayer`, `itemLayer`.
  Cada capa de terreno: lista de `{id: TER_x, subImages: [{subImage: n, positionIndexList: [...]}]}`; posición = `y*width + x`.
  Props/objetos: `{pos, id}`.
- `terrainContainers.terrainTiles` (114): hoja de sprites (`modelPath` → `images/tiles/*.png`), `sheetWidth` (columnas),
  `sheetPixelWidth` (16 px), `sheetPadding` (1 px), flags (`impassable`, `water`, `visibility`, `light`, `animation`…).
- `data.sceneData` (31 escenas con nodos): diálogos/escenas de texto. Nodo = `description` + lista de salidas
  (`option`, `target`, `testAttribute`, `difficulty`, `exitTrigger`). Los `target` pueden ser otro nodo o un script.
- `data.scriptContainer` (67), `eventContainer`, `encounterContainer` (42), `variableContainer`.
- Personajes: `characterContainer` (uniqueHumanoids 101, commonHumanoids 88, monsters 62, animals 7), razas, clases, trasfondos, dotes.
- Objetos: `itemContainer` (20 categorías), `loadoutContainers`, `recipeContainers`, `enchantmentContainers`.
- Magia/habilidades: `abilityContainers` (98 hechizos, 35 maniobras…), `conditionContainers`, `effectContainers`.
- Misiones: `questContainers` (12 principales, 24 secundarias), `journalContainers`.
- Props: `propContainer` (puertas, warps, contenedores, triggers, luces, camas, trampas…).
- UI: `uiContainer.fontData` (10 fuentes bitmap → `images/customfonts`), `colorData`.

## 4. Sistemas y clases

Dificultad: ★ fácil · ★★ media · ★★★ alta · ★★★★ muy alta (para replicarlo fielmente en C++).

| Sistema | Clases principales | Datos | Dificultad |
|---|---|---|---|
| Núcleo / bucle / estados | `MainControl` (máquina de estados `SkaldStates`), `StateBase` + ~60 `*State` | — | ★★ |
| Render por software | `TextureTools` (+`TextureData`), `C64Color`, `FrameOffsetControl`, `ParticleSystem`, `VisualEffectsControl`, `LightLevelControl`, `WeatherEffectsControl`, `BaseCRTEffect` | PNG | ★★★ (rendimiento en Vita) |
| Mapa / exploración | `Map`, `MapTile`, `MapTileGrid`, `MapIllustrator` (dibujo, vista "cubo" con mapa superior), `MiniMap`, `MapSaveDataContainer`, `MapGenerator` | mapas JSON + tiles | ★★★ |
| Movimiento / visión / niebla | `Party`, `NavigationTools`, `NavigationCourse`, `OverlandState`, `MapCutout*` | flags de tiles | ★★ |
| Props e interacción | `Prop` + `PropDoor/Warp/Cont/Trigger/Trap/Bed/LightSource...` | `propContainer` | ★★ |
| Script / lógica | `TextParser`, `LogicParser`, `DataControl` (4.600 líneas, API de script), `GameVariableContainer`, `SkaldFlagContainer`, `MasterEventManager` | cadenas `{...}` | ★★★ (volumen) |
| Diálogos / escenas | `Scene`, `SceneNode`, `SceneState`, `GUIControlScene`, `BarkControl`, `CutSceneControl` | `sceneData`, `cutScenes` | ★★ |
| Transiciones entre mapas | `DataControl.gotoMap`, `PropWarp`, `mapMetaData` (vecinos/arriba/abajo) | — | ★ |
| Personajes / stats | `Character` (6.700 líneas), `CharacterAttributes`, `AttributesControl`, `CharacterRace/Class/Background`, `FeatContainer`, `XpContainer`, `DicePool*`, `SkaldTest*` | `characterContainer`, clases, dotes | ★★★ |
| Creación de personaje | `CharacterCreation*State`, `CharacterLooksControl`, `PortraitTools` | `apperanceData` | ★★ |
| Inventario / objetos / tienda | `Inventory`, `Item*` (~35 subclases), `Store`, `TradeState`, `LoadoutBuilder`, `MagicItemMaker`, `CraftingControl` | `itemContainer`, loadouts | ★★ |
| Combate | `CombatEncounter`, `Combat*State` (planificación, colocación, objetivo, resolución), `InitiativeList`, `Damage`, `CombatLog`, `EncounterControl` | `encounterContainer` | ★★★★ |
| Magia / habilidades / condiciones | `Ability*`, `SpellContainer`, `Condition`, `ConditionContainer`, `Effect` | `abilityContainers`, `effectContainers` | ★★★ |
| Misiones / diario | `QuestControl`, `Journal`, `QuestState`, `JournalState` | `questContainers`, `journalContainers` | ★★ |
| Tiempo / campamento | `Calendar`, `CampActivityContainer`, `CampActivityState` | — | ★★ |
| Guardado | `SkaldSaveControl`, `BaseSaveData`, `ObjectSaveData` | binario .NET (no portable) | ★★★ (formato nuevo propio) |
| UI / menús | `GUIControl*` (~25), `UI*` (~60 widgets propios), `PopUp*` (~40), `UITextBlock`, `StringPrinter`, `Font` | fuentes bitmap PNG | ★★★ (volumen) |
| Entrada | `SkaldIO`, `SKALDKeyBindings`, `MouseControl`, glifos de mando | — | ★ (ya soporta mando) |
| Audio | `AudioControl` | OGG | ★ |
| Plataforma (eliminar) | `SteamManager`, `GogManager`, `AchievementControl`, `StatsAndAchievements`, `DiscordPoster`, `FeedbackTool`, `ConsoleControl` | — | — |

## 5. Riesgos y opinión sincera

- **Volumen:** ~90k líneas de C#, de las que habrá que reescribir quizá 40-60k en C++. Es un proyecto de **muchos meses**.
  Lo viable es avanzar sistema a sistema con hitos jugables.
- **Rendimiento en Vita:** el render por software es el punto más delicado. Lo mediremos pronto, en la Fase 4.
- **Fidelidad:** las fórmulas de combate y tiradas están en `Character`, `CombatEncounter`, `DicePool*` y `SkaldTest*`; se pueden
  replicar con exactitud porque el código descompilado es muy legible (Mono, sin ofuscar).
- **Ventaja enorme:** todo el contenido (mapas, diálogos, objetos, misiones) es JSON documentable. No hay que reconstruir
  escenas de Unity ni contenido "horneado" en prefabs.
