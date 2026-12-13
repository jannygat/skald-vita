#pragma once

#include <memory>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "game/Parallax.h"
#include "game/VisualEffects.h"
#include "ui/UITextBlock.h"

namespace skald {

// IntroBackgroundMaker: el fondo animado de los menús. Capas (cielo, montañas, niebla, personajes bajo la lluvia,
// primer plano y otra niebla) que se desplazan a un lado o al otro cada vez que se abre un menú, el logo que
// aparece "creciendo" desde dos puntos con chispas y destellos (y la pantalla tiembla) y, al terminar, la lluvia
// y el número de versión.
class MenuBackground {
public:
    MenuBackground(Assets& assets, const GameData& data, const EffectColors& colors);
    ~MenuBackground();

    void togglePan() { parallax_.togglePan(); }
    bool logoFinished() const { return cellularFinished_ && flashFinished_; }  // isLogoFinished
    // El logo ya entero: el original tiene un solo fondo (estático) para toda la ejecución, así que tras volver a
    // empezar o cargar una partida el logo ya ha crecido.
    void skipLogo();
    // drawAndGetOutput: un tick del fondo.
    const Image& drawAndGetOutput();

private:
    void drawLogo(Image& target);
    void fadeIn();
    void flash();
    bool shouldSetPixel(int index);
    void setPixel(int index);

    Assets& assets_;
    const GameData& data_;
    const EffectColors& colors_;
    ParallaxControl parallax_;
    Image output_;
    // Logo
    const Image* logo_ = nullptr;
    Image logoShown_;
    std::vector<bool> fade_;
    bool cellularFinished_ = false, flashFinished_ = false;
    int flashChance_ = -30, fireChance_ = -30, seedCount_ = 0, life_ = 0;
    Color32 flashColor_{};
    bool flashing_ = false;
    Particles particles_;
    bool logoFinishedTriggersFired_ = false;
    std::unique_ptr<ui::UITextBlock> version_;
    int screenShake_ = 0;
    Image shakeBuffer_;
};

}  // namespace skald
