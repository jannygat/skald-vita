#pragma once

#include <memory>
#include <string>

#include "core/Assets.h"
#include "game/GameData.h"
#include "ui/Controls.h"
#include "ui/UITextBlock.h"

namespace skald {

// ToolTipPrinter: un cuadro de texto junto al puntero (para examinar algo con el clic derecho). Se queda
// mientras el puntero esté encima y se cierra al salir de él o al pulsar el botón derecho. Mientras el puntero
// está sobre él, lo de debajo no se entera del ratón (UIElement.yieldToTooltips).
class Tooltip {
public:
    Tooltip(Assets& assets, const GameData& data) : assets_(assets), data_(data) {}

    // setToolTip: el fondo (TextBoxToolTip00…8) se elige según el alto del texto; los muy largos llevan barra.
    // ToolTipPrinter.setToolTip: con las palabras clave de 'category' (setToolTipWithRules: las de reglas).
    void set(const std::string& message, const ui::TooltipCategory* category = ui::rulesTooltips());
    void clear();
    bool active() const { return block_ != nullptr; }
    bool mouseOver() const { return block_ && block_->getHover(); }
    // updateTooltips (una vez por tick). Devuelve true si ha cambiado algo visible.
    bool update();
    void draw(Image& target);

private:
    void ensureOnScreen();

    Assets& assets_;
    const GameData& data_;
    std::unique_ptr<ui::UITextBlock> block_;
    std::unique_ptr<ui::UIScrollbar> scrollbar_;
    bool clickBuffer_ = false;
    uint64_t shownSignature_ = 0;
};

}  // namespace skald
