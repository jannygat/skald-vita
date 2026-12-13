# Instalar Skald Vita en la consola

Necesitas una PS Vita con **HENkaku/Enso** y **VitaShell**, el `.vpk` (`build-vita/skald.vpk`) y la carpeta
`datos_convertidos/` generada con `tools/convertir.py` a partir de **tu** copia del juego.

## 1. Conectar la Vita al PC (VitaShell)
En VitaShell, el botón **SELECT** activa la conexión con el PC. Qué tipo de conexión abre (USB o FTP) depende de la
opción **"Botón SELECT"** de sus ajustes (se abren con **START**); ahí mismo, en **"Dispositivo USB"**, elige la
**tarjeta de memoria** (`ux0:`).

- **Por cable USB (lo más sencillo):** conecta el cable y pulsa **SELECT**. La Vita aparece en Windows como una unidad
  nueva: es `ux0:`.
- **Por Wi-Fi (FTP):** pulsa **SELECT**; verás una dirección tipo `ftp://192.168.1.50:1337`. Escríbela en la barra de
  direcciones del Explorador de archivos de Windows (o usa FileZilla).

(Si tu versión de VitaShell muestra otros menús, la idea es la misma: modo USB o servidor FTP.)

## 2. Copiar los archivos
1. Copia `build-vita\skald.vpk` a la **raíz** de la unidad de la Vita (`ux0:`).
2. En la unidad de la Vita, entra en la carpeta `data`, crea dentro una carpeta llamada **`skald`** y copia en ella
   **todo el contenido** de `datos_convertidos` (no la carpeta en sí). Debe quedar así:
   ```
   ux0:data/skald/manifest.json
   ux0:data/skald/data/...
   ux0:data/skald/images/...
   ux0:data/skald/maps/...
   ux0:data/skald/sounds/...
   ```
   Son unos 150 MB; por USB tarda poco, por Wi-Fi unos minutos.
3. Expulsa la unidad en Windows y cierra la conexión en VitaShell (pulsa ◯ o el botón que indique en pantalla).

## 3. Instalar el .vpk
1. En VitaShell ve a `ux0:`, colócate sobre `skald.vpk` y pulsa **✕** → **Sí** para instalar.
2. Al terminar aparece la burbuja **Skald Vita** en la pantalla de inicio. Ya puedes borrar el `.vpk` de `ux0:` si quieres.

## 4. Jugar y medir
- **Sonido:** música y efectos, como en el PC (el volumen, en Settings → Audio). Necesita la carpeta
  `ux0:data/skald/sounds/`: si actualizas desde una versión sin sonido y no la copiaste, cópiala ahora.
- **Al arrancar:** dos diapositivas (cualquier botón las pasa), el logo que se forma y el **menú principal**: la
  cruceta arriba/abajo elige (en blanco) y **✕** confirma; también se puede tocar la opción. "Continue Game" carga
  la última partida guardada, "New Game" empieza una nueva (antes, la ventana de estilo visual: ✕ = "Default"),
  "Load" abre la lista de partidas, "Settings" los ajustes, "Credits" los créditos y "Quit" sale del juego
  (pregunta antes). "Start Module" no está (los módulos de mod.io no se portan).
- **Menú de la partida: ○** (al explorar, en una escena o en tu turno de combate) o tocar el botón "Main Menu"
  (abajo a la derecha): Continue (o ○ otra vez) vuelve al juego; Load, Save, Settings y Quit. "Save" sale
  como "..." en combate o en una escena (como en el original, ahí no se puede guardar).
- **Guardar y cargar:** a la izquierda la lista de partidas (20 huecos); un toque en una la elige (a la derecha,
  su fecha, personaje, mapa…) y otro toque sobre la misma la guarda encima o la carga. Botones: **✕** SAVE
  (o OVERWRITE) / LOAD, **○** Back, **□** Copy, **△** Rename y Delete (tocándolo). Al guardar en un hueco libre
  se propone un nombre ("Save1 Andros fecha hora") y se abre el teclado de la Vita: escribe otro o confírmalo
  vacío para dejar el propuesto, y pulsa ✕ en "Save". Las partidas quedan en `ux0:data/skald/SaveFiles/`.
- **Contenedores, tiendas y campamento:** en la ventana del botín, "Inv." abre la pantalla con las dos
  rejillas (el grupo y el cofre); "Drop / Pick Up" (□) en el inventario hace lo mismo con el suelo. Toca o
  pulsa ✕ dos veces sobre un objeto para pasarlo al otro lado; ✕ coge todo, □ pasa el montón, △ un objeto. En las
  tiendas (hablando con un vendedor, "Trade / Steal"), ✕ vende o compra lo elegido y □ vende el montón o intenta
  robar; los servicios (Heal, Rest) están bajo la rejilla del vendedor. Para **descansar**: el botón 7 de la fila
  de acciones (en los mapas donde se puede acampar), una cama o "Rest" en una posada; pon comida en la olla
  (10 por personaje) y pulsa ✕ ("Begin Rest").
- **Ajustes (Settings):** pestañas Gameplay (autoguardados, duración de los textos de combate, tutoriales,
  velocidad del cursor), Difficulty, Display (iluminación, lluvia y niebla, temblor de pantalla), Audio
  (volúmenes), Controls (los controles de la Vita) y Fonts (letra, colores y fondo del texto). Cada ajuste tiene
  una flecha − y otra +: tócalas o lleva el cursor con la cruceta (arriba/abajo cambia de ajuste,
  izquierda/derecha de flecha) y pulsa **L**. **○** sale y los guarda (en `ux0:data/skald/SaveFiles/Settings.json`);
  **✕ es "Reset"** (como el botón A del original): vuelve a dejar los de esa pestaña como al principio. Si la
  Vita va justa en algún sitio, apagar "Weather Effects" o "Fancy Lighting" la alivia.
- **Viajar:** por el mapa del mundo pueden salir encuentros (Attack / Flee / Sneak Away / Parlay, o Approach /
  Avoid). En la costa, pisa un barco para embarcar (el botón 7 entra en su cubierta) y toca tierra para bajar.
  Algunos muros y puentes se pueden trepar o saltar con una prueba de dados.
- **Artesanía:** en las ollas, hornos y útiles de alquimista: toca una receta (las verdes se pueden hacer) para
  poner sus ingredientes y pulsa **✕** ("Craft"); **□** devuelve lo de la mesa.
- **Cofres y puertas cerradas:** si se pueden abrir, sale una ventana: con la cruceta eliges "Pick" (ganzúas) o
  "Force" (fuerza) y ✕ tira los dados; la cerradura tiene 5 de vida.
- **Partida nueva: creación de personaje.** Primero la dificultad (tocar el nombre de arriba o llevar el cursor
  y pulsar L), luego la clase, el trasfondo, los atributos (flechas − y + junto a cada uno), las dotes y el aspecto.
  **✕** continúa y **○** abandona (pregunta antes y vuelve al menú principal). En el aspecto, **□** lo elige todo al azar. Al final se pide
  el **nombre**: se abre el teclado de la Vita; escribe el nombre (de 3 a 10 letras, sin espacios ni acentos),
  confírmalo y pulsa ✕.
- Si actualizas desde una versión anterior, copia también el `manifest.json` nuevo de `datos_convertidos` a
  `ux0:data/skald/` (ahora dice si tienes la edición Deluxe, que añade trasfondos, retratos y peinados).
- **Personajes (PNJ):** ya aparecen en los mapas (la villa, el barco…), se mueven y te ven. Si chocas con uno,
  se lanza su script (una escena, una frase…). Los enemigos alerta empiezan un combate. En la fila de botones de
  abajo: el 1 ataca si hay enemigos cerca, el 3 te **esconde** (el personaje se ve como un contorno con "N% Stealth")
  y el 4 pasa un turno; se pulsan con el cursor (stick derecho + L) o tocándolos.
- **Combate** (por turnos, sobre el propio mapa): tras "Steel Thyself!" colocas al grupo en las casillas marcadas
  (cruceta o cursor; ✕ = "Begin Combat!"). En tu turno: la **cruceta** da un paso (contra un enemigo lo elige como
  objetivo; contra tu objetivo, atacas), **✕** (o **R**) ataca al objetivo (el de la mira y la barra de vida), un
  toque en la **mitad izquierda del panel trasero** cambia de objetivo. Con el cursor: un clic en una casilla marca
  el camino (puntos verdes) y un segundo clic lo sigue; abajo están las 9 órdenes (1 atacar, 2 **hechizos**, 3
  **maniobras**, 5 defender, 6 inventario, 7 esperar, 8 registro del combate, 9 repetir; los objetos llegarán más
  adelante) y, si llevas arco, el cambio de arma. Hechizos y maniobras: toca el botón 2 o 3, luego el icono (con
  candado si ahora no se puede; mantener el dedo = su descripción) y después el objetivo: el cursor empieza sobre
  tu objetivo, la **cruceta** lo mueve de casilla en casilla (la zona afectada parpadea en azul), **✕** lo lanza y
  **○** cancela. A la izquierda asoma la lista de iniciativa (orden de los turnos). Cuando sale "Continue", ✕ o
  un toque sigue. Al ganar: "Victory!", la experiencia y el botín. Si cae todo el grupo: "Game Over!": "Load Last Save"
  carga la última partida guardada, "Load Other Save" abre la lista y "Restart Game" vuelve al menú principal.
- Cruceta o stick izquierdo para moverte. Al chocar con algo, la caja marrón de abajo a la derecha dice qué es ("You see: A Chest"); si
  vuelves a chocar, lo usas (abrir una puerta o un cofre, apagar una antorcha, subir unas escaleras…).
- **✕** (o **R**) usa lo que tienes delante (lo último contra lo que chocaste) o, si no hay nada, espera ("...").
- **Escenas** (texto con imagen y opciones numeradas): la primera pulsación muestra todo el texto; la **cruceta**
  arriba/abajo elige la opción (en verde) y **✕** la confirma; también puedes **tocar** la opción en la pantalla.
  En las ventanas de aviso o de tutorial, la cruceta elige el botón y ✕ lo pulsa.
- **Cursor** (el "ratón" del juego): el **stick derecho** lo mueve y **L** hace clic. En la pantalla táctil, **tocar**
  algo es hacer clic ahí y **mantener el dedo medio segundo** es el clic derecho (examinar). El cursor se esconde
  solo tras unos segundos sin usarlo.
- **Andar tocando el mapa:** toca una casilla (o pulsa **L** con el cursor encima) y el grupo va solo hasta ella;
  si es una puerta o un cofre, al llegar lo usa. Otro toque (o la cruceta) lo para; también se para si aparecen
  enemigos. **Mantener el dedo** sobre una casilla dice qué hay (un personaje: su ficha resumida). Con el cursor
  encima, los objetos con los que se puede interactuar salen con un **contorno amarillo**; **mantén R** para
  resaltarlos todos (y a los personajes, sacos y barcos).
- **Mercenarios:** algunos (en las posadas) ofrecen sus servicios al tocarlos: "Hire" cobra y abre la creación de
  personaje para hacer al mercenario a tu gusto; "Abort" en la creación devuelve el dinero.
- **Cofres y objetos en el suelo:** ✕ delante del cofre abre la ventana del botín: ✕ en "Loot" lo coge todo, ○
  sale; con el cursor (o tocando) eliges un objeto y un clic lo coge.
- **Inventario: □** lo abre (y ○ lo cierra). La cruceta lleva el cursor de casilla en casilla, **L** (o tocar) elige
  el objeto y **✕** lo equipa o lo usa (otro clic sobre el objeto elegido, también); cruceta izquierda/derecha cambia
  el filtro (armas, armaduras…). Los botones de la derecha muestran el botón de la Vita que los pulsa
  (○ Salir, ✕ Equipar/Usar, □ Soltar/Recoger).
- **Ficha del personaje: △** la abre (o tocar el retrato del personaje que lleva el grupo). Tiene 6 pestañas:
  Character, Attributes, Inventory, Feats (dotes), Spells (hechizos) y Abilities (habilidades). Se cambia de pestaña
  tocándola o con un toque en la **mitad derecha del panel trasero**. La cruceta lleva el cursor de opción en
  opción y **L** (o tocar) la elige: a la derecha sale su descripción (con su barra para leer los textos largos).
- **Dotes (Feats):** un clic elige una dote y otro clic sobre la misma le pone un rango (gasta un punto). **R** es
  el clic derecho en las fichas: sobre la dote elegida quita el rango. Abajo: **✕** "Save and Exit" (guarda), **○**
  "Abort" (deshace y sale), **□** "Reset". Si el personaje puede subir de nivel, al entrar sube (ventana con lo que
  gana). Las dotes de magia hacen elegir hechizos al guardar: L (o tocar) elige, R examina, ✕ confirma.
- **Examinar:** **R** en las fichas (o mantener el dedo medio segundo) sobre un objeto, un hechizo o un retrato abre
  su descripción; se cierra al sacar el cursor de ella. Fuera de las fichas, **R** sigue siendo como ✕.
- **Retratos:** tocar el de otro personaje le pasa el mando del grupo; tocar el del que ya lo lleva abre su ficha.
- **Panel trasero:** un toque en la mitad izquierda pasa el mando del grupo al siguiente personaje; en la derecha,
  la siguiente pestaña de las fichas.
- **Diario: START** (o el botón 5 de la fila de acciones, el del pergamino) abre las misiones. Tiene 3 pestañas:
  Journal (las entradas del diario por capítulos), Quests (misiones en curso, completadas y falladas, con sus
  submisiones debajo) y Factions (facciones y si son hostiles). START otra vez o ○ lo cierran. Cuando empiezas o
  terminas una misión, o se añade algo al diario, sale un aviso arriba a la izquierda del mapa.
- **SELECT** (al explorar) guarda la partida al momento ("Quick_Save", como el botón Back del mando en el original);
  se carga desde el menú (○ → Load).
- **SELECT mantenido un segundo** muestra u oculta las estadísticas de rendimiento, arriba a la izquierda, encima del mapa:
  `FPS` (ideal 60), `LOGICA` (ms medios de la lógica por tick), `PICO` (el tick más lento del último segundo, p. ej. al
  dar un paso), `DIBUJO` (componer la pantalla) y `ENVIO` (subir la imagen a la pantalla, incluye esperar al refresco).
  Debajo, el reparto de la lógica por partes del dibujado del mapa (TERRENO, ANIMADOS, PROPS, LUCES, CAPAS, NIEBLA, OSCURIDAD).
- Cada 5 segundos se guardan también en `ux0:data/skald/skald.log`. Para sacar ese archivo, vuelve a conectar por USB
  o FTP y cópialo al PC.

## Empezar en otro sitio (depuración)
Si creas el archivo `ux0:data/skald/inicio.txt` con una línea `MAPA X Y`, el juego empieza ahí, sin las escenas de
inicio de la partida. Lo más fácil es copiar el `build-vita/inicio.txt` que genera el PC (ya tiene el formato
correcto). Ejemplos:
- `MAP_ShipDeckIntro 10 15`: cubierta superior del barco; empieza la escena del motín (con una prueba de dados).
- `MAP_ShipHoldIntro 5 5`: parte de abajo de la bodega, junto a las escaleras.

La puerta cerrada de la habitación inicial se abre llevando equipada la daga o el garrote del cofre de la
habitación (ábrelo con ✕, coge las armas y equipa una en el inventario con □). Da igual si el archivo se llama
`inicio.txt.txt` (Windows oculta las extensiones), si está en UTF-8/UTF-16 o si el mapa va en minúsculas; si el mapa
no existe, lo dice la caja de texto de la derecha. Para volver al inicio normal, borra el archivo.

## Problemas
- **Sale un mensaje de que no encuentra los datos:** revisa que exista `ux0:data/skald/manifest.json`.
- **Se cierra al abrir:** copia `ux0:data/skald/skald.log` al PC; ahí se ve hasta dónde llegó.
