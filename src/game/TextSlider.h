#pragma once

#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Random.h"
#include "game/GameData.h"
#include "ui/UITextBlock.h"

namespace skald {

// UITextSliderControl.UITextCustomSliderButton: un título (cian, mayúsculas) y debajo el valor con una flecha a
// cada lado para cambiarlo (da la vuelta), y una línea marrón. Con prefijo, el valor se muestra como
// "Prefijo N" en vez de su texto.
class TextSlider : public ui::UICanvasVertical {
public:
    TextSlider(Assets& assets, const GameData& data, const std::string& title, std::vector<std::string> values, int width,
               const std::string& prefix, int startingIndex);
    // update: el ratón sobre las flechas. Devuelve true si ha cambiado el valor.
    bool update();
    // UITextSliderSettingsButton / UITextSliderCampActivityButton: el valor lo lleva otro (un ajuste): devuelve
    // +1 o -1 si se ha pulsado una flecha (0 si no) y el texto se pone con setValueText.
    int updateStep();
    void setValueText(const std::string& text);
    // El valor en blanco (como con el puntero encima): el deslizador elegido con la cruceta.
    void setHighlighted(bool on);
    int pointer() const { return pointer_; }
    std::string value() const { return values_.empty() ? std::string() : values_[static_cast<size_t>(pointer_)]; }
    void randomize(Random& random);
    // getControllerSelectedButton: la flecha que recorre el mando (la derecha, o la izquierda tras ir a la izquierda).
    ui::UIElement* controllerButton() const { return toPlus_ ? plus_ : minus_; }
    void setControllerToPlus(bool plus) { toPlus_ = plus; }

private:
    void bound();
    void showValue();

    std::vector<std::string> values_;
    std::string prefix_;
    int pointer_ = 0;
    bool toPlus_ = true;
    ui::UITextBlock* value_ = nullptr;
    ui::UIElement* minus_ = nullptr;
    ui::UIElement* plus_ = nullptr;
};

}  // namespace skald
