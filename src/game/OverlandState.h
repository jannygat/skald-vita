#pragma once

#include <string>

#include "core/Input.h"

namespace skald {

class Game;

// Exploración del mapa (OverlandState del original): mover al grupo con la cruceta / flechas e interactuar
// con ✕ / Espacio.
class OverlandState {
public:
    explicit OverlandState(Game& game) : game_(game) {}

    void update(const InputState& input);

private:
    // Equivale a CountDownClock(16 / SCROLL_SPEED) del original: espera entre pasos.
    static constexpr int kStepTicks = 16 / 2;

    bool isReady() const;
    void setMouseInput();          // OverlandState.setMouseInput
    void move(int dx, int dy);     // OverlandState.move
    void resolveAutoMove();        // OverlandState.resolveAutoMove: un paso del camino del ratón

    Game& game_;
    int clock_ = 0;
    bool spottedOpponents_ = false;
    std::string edgeExit_;  // edgeExitbuffer: el mapa al que se sale si el camino acaba en el borde
};

}  // namespace skald
