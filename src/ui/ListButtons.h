#pragma once

#include <string>
#include <vector>

#include "core/Assets.h"
#include "ui/Controls.h"
#include "ui/UITextBlock.h"

namespace skald::ui {

// ListButtonControl: una columna de botones de texto de una línea, uno por entrada de una lista (gris claro;
// blanco con el puntero encima y fondo rojo, salvo el primero, que suele ser la cabecera). Los botones que
// sobran se quedan con " " (vacíos). En el original los botones van en un lienzo anidado; aquí este mismo
// lienzo hace de los dos (el anidado solo recibía el tamaño, el relleno y la posición del de fuera).
class ListButtons : public UICanvasVertical {
public:
    ListButtons(Assets& assets, const Font& font, int width, int height);

    void setTabWidth(int width);
    void setShadowColor(Color32 color) { shadow_ = color; }  // para los botones que se creen después
    void setCenterText() { center_ = true; }
    // ListButtonControl.setButtons: crea los botones que falten y les pone su texto. 'redHover': fondo rojo
    // con el puntero encima (salvo en el primero), como las listas de las fichas.
    void setButtons(const std::vector<std::string>& names, bool redHover = true);
    // UIButtonControlBase.update: el ratón sobre cada botón.
    ButtonPresses update();
    // UICanvas.getScrollableElements: los botones con texto (los que puede recorrer el mando).
    void collectScrollable(std::vector<UIElement*>& out) const;

private:
    UITextBlock* createButton();

    Assets& assets_;
    const Font& font_;
    int tabWidth_ = 68;
    Color32 shadow_{0, 0, 0, 255};  // C64Color.HighlightedSmallTextShadowColor
    bool center_ = false;
};

// La selección del mando de UICanvas (currentSelectedButton): subir o bajar parte del elemento que está bajo
// el puntero; si no hay ninguno, de la selección anterior. Los índices se acotan a la lista.
class ControllerSelection {
public:
    void increment(const std::vector<UIElement*>& list);
    void decrement(const std::vector<UIElement*>& list);
    bool canMoveTowardsStart() const { return current_ > 0; }  // canControllerScrollDown (sic)
    bool canMoveTowardsEnd(const std::vector<UIElement*>& list) const {  // canControllerScrollUp
        return current_ < static_cast<int>(list.size()) - 1;
    }
    UIElement* current(const std::vector<UIElement*>& list);  // getCurrentControllerSelectedElement
    void clear() { current_ = 0; }
    void setToHovered(const std::vector<UIElement*>& list);  // setCurrentSelectedButtonIndexToHoveredElement
    int index() const { return current_; }
    void setIndex(int value) { current_ = value; }

private:
    void bound(const std::vector<UIElement*>& list);
    int current_ = -1;
};

}  // namespace skald::ui
