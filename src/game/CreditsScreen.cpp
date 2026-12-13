#include "game/CreditsScreen.h"

#include <cmath>

#include "game/Game.h"

namespace skald {

namespace {
constexpr int kX = 62, kY = 178, kButtonWidth = 170, kButtons = 14;  // CreditsSheetComplex
}

CreditsScreen::CreditsScreen(Game& game) : SheetScreen(game, SheetTab::Credits) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "", controller(), SheetFrame::Layout::Bare);
    allowQuickButtons_ = false;
    // CreditsState.instantiateCreditsList: una entrada por línea de Credits.txt.
    std::string text;
    game.assets().readFile("credits.txt", text);
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines_.push_back(line);
        start = end + 1;
    }
    // CreditsButtons(62, 177, 170, 100, 14): letra alta amarilla de una línea, sombra negra, tabulador a 90.
    const ColorDef* yellowDef = game.data().color("COL_Yellow");
    const Color32 yellow = yellowDef ? yellowDef->color : Color32{237, 241, 113, 255};
    auto list = std::make_unique<ui::UICanvasVertical>(kX, kY - 1, kButtonWidth, 100);
    list->fixedPosition = true;
    list->padding.top = 10;
    list->stretchVertical = true;
    for (int i = 0; i < kButtons; ++i) {
        auto button = std::make_unique<ui::UITextBlock>(game.assets(), 0, 0, kButtonWidth, 9, yellow, game.data().font("FON_TinyFontTall"));
        button->setSingleLine();
        button->stretchHorizontal = true;
        button->foregroundColors.hover = yellow;
        button->foregroundColors.leftClicked = yellow;
        button->foregroundColors.shadowMain = kBlack;
        button->padding.bottom = 2;
        button->setTabWidth(90);
        buttons_.push_back(list->addNew(std::move(button)));
    }
    frame_->root().add(std::move(list));
    // UIScrollbarCredits(62 + 170 + 4, 178 - 12, 16, 150): fija, con la rueda del ratón en cualquier sitio.
    auto scrollbar = std::make_unique<ui::UIScrollbar>(16, 150, nullptr);
    scrollbar->setPosition(kX + kButtonWidth + 4, kY - 12);
    scrollbar->padding.top = -1;
    scrollbar->fixedPosition = true;
    scrollbar->setWheelAnywhere(true);
    scrollbar_ = frame_->root().addNew(std::move(scrollbar));
    frame_->root().alignElements();
}

SheetScreen::Result CreditsScreen::update(const InputState& input) {
    // BaseMenuState.update: arriba/abajo desplazan 4 líneas (GUIControlCredits.setMouseToClosestOption*).
    if (input.isPressed(Action::Up)) {
        for (int i = 0; i < 4; ++i) scrollbar_->scrollDownByIncrement();
    } else if (input.isPressed(Action::Down)) {
        for (int i = 0; i < 4; ++i) scrollbar_->scrollUpByIncrement();
    }
    // CreditsState.update: Esc vuelve al menú principal.
    if (input.isPressed(Action::Cancel)) return Result::close();
    const int count = static_cast<int>(lines_.size());
    scrollbar_->updateMouseInteraction();
    scrollbar_->setIncrement(count);
    const int index = static_cast<int>(std::nearbyint(static_cast<float>(count) * scrollbar_->degree()));
    scrollIndex_ = index < 0 ? 0 : (index >= count ? count - 1 : index);  // SkaldObjectList.setScrollIndex
    for (int i = 0; i < kButtons; ++i) {
        const int line = scrollIndex_ + i;
        const std::string& content = line < count ? lines_[static_cast<size_t>(line)] : std::string();
        ui::UITextBlock* button = buttons_[static_cast<size_t>(i)];
        if (button->content() != content) button->forceSetContent(content.empty() ? " " : content);
    }
    return Result::stay();
}

}  // namespace skald
