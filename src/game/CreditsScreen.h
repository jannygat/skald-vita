#pragma once

#include <string>
#include <vector>

#include "game/SheetScreen.h"

namespace skald {

// CreditsState (GUIControlCredits): sobre el fondo de los menús, los créditos del juego (Credits.txt) en 14 líneas
// amarillas en (62, 177) con una barra a la derecha (también con la rueda del ratón). Arriba/abajo desplazan 4
// líneas; Esc (○) vuelve al menú principal.
class CreditsScreen : public SheetScreen {
public:
    explicit CreditsScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    bool usesTabCarousel() const override { return false; }
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }

private:
    std::vector<std::string> lines_;
    std::vector<ui::UITextBlock*> buttons_;
    ui::UIScrollbar* scrollbar_ = nullptr;
    int scrollIndex_ = 0;
};

}  // namespace skald
