# Desarrollo

Notas para quien quiera compilar, probar o modificar el port. Cómo funciona el original:
[`informe_fase1_arquitectura.md`](informe_fase1_arquitectura.md); qué genera el conversor:
[`formato_datos.md`](formato_datos.md).

## Estructura

```
src/core/            motor independiente de la plataforma (imágenes, texto, archivos, registro, medidas)
src/game/            el juego: mapas, personajes, combate, escenas, inventario, misiones, menús, sonido…
src/ui/              el sistema de interfaz del original (elementos, textos, botones)
src/platform/sdl/    ventana, entrada, sonido y bucle principal con SDL2 (común a PC y Vita)
src/platform/pc/     programa del PC (+ modo de capturas para pruebas)
src/platform/vita/   programa de la Vita y su LiveArea (sce_sys/)
tools/               conversor (Python) y scripts de compilación
docs/                documentación
third_party/         stb_image, stb_image_write y nlohmann/json
```

El motor reproduce el original tal cual: resolución interna de 480×270 (×2 en la Vita), lógica a 60 Hz fijos,
dibujo por software en la CPU y el mismo sistema de interfaz y de scripts (`{método|a;b}`, `#IF … #THEN …`).

## Opciones del ejecutable del PC

- `--datos <carpeta>`: otra carpeta de datos convertidos (por defecto `datos_convertidos`).
- `--escala N`, `--pantalla-completa`: tamaño de la ventana.
- `--mapa MAP_Firgol 79 30`: empezar en un mapa y casilla (sin las escenas de inicio).
- `--sin-intro`: empezar sin las escenas de inicio. `--sin-creacion`: sin la creación de personaje (con Andros tal
  cual). `--nueva`: sin el menú, directo a la creación.
- `--partidas <carpeta>`, `--cargar <nombre>`: carpeta de partidas y empezar con una partida guardada.
- `--ajustes <archivo>`: otro archivo de ajustes.
- `--script "{recruitDirect|CHA_Kat}"`: ejecutar un script del juego al empezar.
- `--mando`: textos y símbolos de mando, como en la Vita.
- `--captura salida.png --mover RRUUX [--esperar N]`: prueba sin ventana. Simula pulsaciones (flechas = U/D/L/R,
  X = ✕, B = ○, I = inventario, T = ficha, F = dotes, G = grimorio, `]`/`[` = pestaña siguiente/anterior,
  N = siguiente personaje, `@x,y` mueve el puntero, K/J = clic izquierdo/derecho, `$texto;` escribe texto,
  `%texto;` lo escribe y confirma a la vez como el teclado de la Vita, `!` = F5), guarda el fotograma y mide el
  tiempo de cada tick. Sirve para comprobar que una optimización no cambia ni un píxel.

## Teclas del PC

Flechas / WASD moverse (chocar dos veces con algo lo usa), **Espacio / Intro** usar o esperar, **Esc** menú de la
partida, **I / E** inventario, **C** ficha, **F / L** dotes, **G** grimorio, **J** diario, **N / Q** siguiente
personaje, **Alt der./izq.** pestaña siguiente/anterior, **F5 / F9** guardado y carga rápidos, **F3**
estadísticas, **Mayús. izq.** resaltar, **T** farol. El ratón funciona como en el original (clic izquierdo para ir
o usar, derecho para examinar).

## En la Vita (depuración)

- Si existe `ux0:data/skald/inicio.txt` con una línea `MAPA X Y`, el juego empieza ahí sin las escenas de inicio.
- El registro queda en `ux0:data/skald/skald.log` (rendimiento cada 5 s y avisos de "tirones").
- Cierres: copiar `ux0:data/psp2core-*.psp2dmp` y analizarlo con `vita-parse-core` y el ELF de la compilación.
