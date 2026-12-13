#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/VisualEffects.h"

namespace skald {

class GameData;

// CutSceneControl: rótulos (el capítulo, "Two Weeks Earlier"…) y escenas animadas por capas (ParallaxControl).
// Mientras hay alguna, solo se ve la de encima (la última añadida) y el juego no avanza (MainControl.update).
class CutScenes {
public:
    using ScriptFn = std::function<std::string(const std::string&)>;  // TextParser.processString

    CutScenes(Assets& assets, const GameData& data, const EffectColors& colors);
    ~CutScenes();

    void addTextCard(const std::string& text);                     // addTextCard
    void addAnimated(const std::string& id, const ScriptFn& process);  // addAnimatedCutScene
    // addGameWinScreen (CutSceneGameWin): el fondo "GameWin" con el texto de la victoria; no se acaba nunca.
    void addGameWin(const std::string& text);
    bool active() const { return !scenes_.empty(); }               // hasCutScene
    void clear();
    // CutSceneControl.draw (GUIControl.bakeOutputTextureCutScene): un tick de la de encima, dibujada sobre 'target'
    // en negro; si termina, su script de salida y la siguiente escena.
    void tick(Image& target, const ScriptFn& process);
    // Música que ha pedido una escena (AudioControl.playMusic; el sonido llegará más adelante).
    std::string takeMusicRequest() {
        std::string m;
        m.swap(music_);
        return m;
    }

    class Scene;  // CutScene

private:
    Assets& assets_;
    const GameData& data_;
    const EffectColors& colors_;
    std::vector<std::unique_ptr<Scene>> scenes_;
    std::string music_;
};

}  // namespace skald
