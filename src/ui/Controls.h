#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "ui/UIElement.h"

namespace skald::ui {

// Lo que ha pasado con una fila o columna de botones en este tick (UIButtonControlBase).
struct ButtonPresses {
    int left = -1;           // clic izquierdo (o pulsado con el mando/teclado)
    int right = -1;          // clic derecho
    int doubleClicked = -1;
    int hover = -1;          // bajo el puntero
};

// UIButtonControlBase.update: cada botón mira el ratón; 'padPressed(i)' dice si el botón i se ha pulsado con
// el mando o el teclado (puede ser nulo). Los botones ocultos o sin descubrir no cuentan.
ButtonPresses updateButtons(std::vector<std::unique_ptr<UIElement>>& buttons, bool revealed,
                            const std::function<bool(int)>& padPressed);

// UIScrollbar / UIScrollbarStandard: barra gris con su "cabeza" y dos botones. El grado (0-1) dice cuánto se
// ha desplazado; 'increment' es el número de pasos. La rueda (o las flechas) mueve un paso si el puntero está
// sobre la zona que desplaza; un clic encima o debajo de la barra, también; arrastrar coloca la cabeza.
class UIScrollbar : public UIElement {
public:
    UIScrollbar(int width, int height, UIElement* target);
    float degree() const { return degree_; }
    // UIScrollbarCredits.canMouseWheelScroll: la rueda del ratón la mueve esté donde esté el puntero.
    void setWheelAnywhere(bool value) { wheelAnywhere_ = value; }
    void reset() { degree_ = 0.0f; }
    void setIncrement(int increment);
    void scrollUpByIncrement() { scrollByIncrement(true); }
    void scrollDownByIncrement() { scrollByIncrement(false); }
    void updateMouseInteraction() override;
    void draw(Image& target) override;
    uint32_t visualKey() const override;

private:
    void setHead();
    void scrollByIncrement(bool up);
    bool canMouseWheelScroll() const;
    int scrollDownButtonY() const;
    int scrollUpButtonY() const;
    int scrollableHeight() const;

    UIElement* target_;
    float degree_ = 0.0f;
    int increment_ = 1;
    bool wheelScrollable_ = false;
    bool wheelAnywhere_ = false;
    Image bar_, head_, headLight_, upButton_, downButton_;
};

}  // namespace skald::ui
