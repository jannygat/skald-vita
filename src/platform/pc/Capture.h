#pragma once

#include <string>

#include "game/Game.h"

namespace skald {

// Modo de prueba sin ventana: simula pulsaciones (U/D/L/R = arriba/abajo/izquierda/derecha, X = ✕ (interactuar),
// '.' = esperar),
// espera 'settleTicks' ticks, guarda el fotograma en un PNG (escala x2) y mide tiempos. Devuelve el código de salida.
int runCapture(Game& game, const std::string& moves, const std::string& pngPath, int settleTicks = 30);
// Guarda una tira con varios fotogramas del modelo por piezas del líder (para revisarlo).
int dumpLeaderModel(Game& game, const std::string& pngPath);

}  // namespace skald
