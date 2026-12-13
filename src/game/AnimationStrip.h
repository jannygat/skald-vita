#pragma once

#include <string>
#include <vector>

#include "core/Random.h"

namespace skald {

// Definición de una animación de data/animationContainer/animations.json.
struct AnimationDef {
    std::vector<int> frames{0};
    float fps = 6.0f;
    bool nonLinear = false;          // cada cambio va a un fotograma al azar
    bool looping = true;
    bool randomStartingFrame = false;
    bool randomFrameLength = false;  // cada fotograma dura entre 0,5x y 1,5x
    std::string exitTarget;          // al terminar (sin bucle), la animación que sigue (p. ej. el final de un ataque)
};

// Reproductor de animaciones como AnimationStrip del original: avanza cuando pasan más de 60/fps ticks.
class AnimationStrip {
public:
    // Bucle sencillo de los fotogramas 0..3 (agua, props).
    explicit AnimationStrip(float fps, bool randomStartingFrame = false);
    explicit AnimationStrip(const AnimationDef& def);

    // Un tick (AnimationStrip.getCurrentFrame avanza y devuelve; aquí son dos pasos).
    void tick();
    int frame() const;
    bool isDead() const { return dead_; }
    // willAnimationTerminate: no hace bucle (hay que esperar a que acabe).
    bool willTerminate() const { return !def_.looping && !def_.nonLinear && def_.fps > 0.0f; }
    const AnimationDef& def() const { return def_; }

private:
    void start(bool randomStartingFrame);
    void nextFrame();

    AnimationDef def_;
    float maxTick_ = 10.0f;
    float tick_ = 0.0f;
    int current_ = 0;
    bool dead_ = false;
};

}  // namespace skald
