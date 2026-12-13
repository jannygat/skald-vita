#pragma once

#include "game/Game.h"
#include "platform/sdl/SdlPlatform.h"

namespace skald {

struct MainLoopOptions {
    bool showStats = false;   // muestra FPS y tiempos en el panel lateral al empezar (SELECT/F3 lo alterna)
    bool logStats = false;    // y los escribe en el registro cada 5 s
};

// Bucle común a PC y Vita: lógica a paso fijo de 1/60 s (como FixedUpdate en el original) y un dibujado
// por fotograma. Vuelve cuando la plataforma pide salir.
// Devuelve true si el juego ha pedido volver a empezar (MainControl.restartGame): hay que crear otro Game.
bool runMainLoop(Game& game, SdlPlatform& platform, const MainLoopOptions& options);

}  // namespace skald
