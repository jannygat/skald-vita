#include "game/AbilityGrid.h"

namespace skald {

// UIAbilityGridRow.UIAbilityButton
class AbilityGrid::Button : public ui::UIElement {
public:
    Button(Assets& assets, int index) : index(index) {
        backgroundTexture = assets.image("images/guiicons/combatmenubuttons/menubarbox");
        backgroundTextureHover = assets.image("images/guiicons/combatmenubuttons/menubarboxhover");
        if (backgroundTexture) setDimensions(0, 0, backgroundTexture->width() - 1, backgroundTexture->height() - 1);
    }
    int index;
    Image foreground;
};

AbilityGrid::AbilityGrid(Assets& assets, int columns, Style style, int height) : assets_(assets), columns_(columns) {
    stretchHorizontal = true;
    stretchVertical = true;
    alignments.vertical = ui::VAlign::Bottom;
    if (style == Style::Combat) return;  // (UIAbilitySelectorGrid: alineado abajo y sin márgenes)
    padding.left = 3;
    if (style == Style::Sheet) {
        setHeight(height + 3);
        stretchVertical = false;
    } else {
        padding.bottom = 4;
    }
    alignments.vertical = ui::VAlign::Top;
}

void AbilityGrid::setForeground(Button& button, const Image& icon) {
    // setTexture: una copia de "MenuBarBackground" con el icono en (2, 2).
    const Image* base = assets_.image("images/guiicons/combatmenubuttons/menubarbackground");
    button.foreground = base ? *base : Image(20, 20);
    icon.drawOnto(button.foreground, 2, 2);
    button.foregroundTexture = &button.foreground;
    ++version_;
}

void AbilityGrid::setButtons(const std::vector<Image>& icons) {
    clearElements();
    addMainGrid(icons);
    alignElements();
}

void AbilityGrid::addMainGrid(const std::vector<Image>& icons) {
    // addMainGrid: la primera fila existe aunque no haya botones.
    buttons_.clear();
    auto newRow = [] {
        auto row = std::make_unique<ui::UICanvasHorizontal>();
        row->stretchHorizontal = true;
        row->stretchVertical = true;
        return row;
    };
    auto row = newRow();
    int inRow = 0;
    for (size_t i = 0; i < icons.size(); ++i) {
        auto button = std::make_unique<Button>(assets_, static_cast<int>(i));
        setForeground(*button, icons[i]);
        buttons_.push_back(button.get());
        row->add(std::move(button));
        if (++inRow >= columns_) {
            add(std::move(row));
            row = newRow();
            inRow = 0;
        }
    }
    add(std::move(row));
}

void AbilityGrid::updateTextures(const std::vector<Image>& icons) {
    for (size_t i = 0; i < buttons_.size() && i < icons.size(); ++i) setForeground(*buttons_[i], icons[i]);
}

void AbilityGrid::update() {
    leftClick_ = rightClick_ = hover_ = -1;
    for (Button* button : buttons_) {
        button->updateMouseInteraction();
        if (button->getHover()) hover_ = button->index;
        if (button->getLeftUp()) leftClick_ = button->index;
        if (button->getRightUp()) rightClick_ = button->index;
    }
}

void AbilityGrid::collectScrollable(std::vector<ui::UIElement*>& out) const {
    for (Button* button : buttons_) out.push_back(button);
}

// ---------------------------------------------------------------------------------------------
// CombatAbilityGrid

CombatAbilityGrid::CombatAbilityGrid(Assets& assets, const GameData& data, const std::vector<Image>& icons, int x)
    : AbilityGrid(assets, 3, Style::Combat) {
    setX(x + 20);
    setY(19);
    arrow_ = assets.image("images/guiicons/misccombatui/abilitymenuarrow");
    const ColorDef* white = data.color("COL_White");
    ownedText_ = std::make_unique<ui::UITextBlock>(assets, 0, 0, 0, 8, white ? white->color : kWhite, data.font("FON_TinyFont"));
    ownedText_->padding.left = 1;
    ownedText_->stretchHorizontal = true;
    ownedText_->stretchVertical = true;
    text_ = ownedText_.get();
    setTextBlock(icons.empty() ? "-Empty-" : "Select Ability!");
    // setButtons: el texto, las filas y la flecha (que se estira a lo alto).
    clearElements();
    add(std::move(ownedText_));
    addMainGrid(icons);
    auto arrow = std::make_unique<ui::UIImage>(arrow_);
    arrow->stretchVertical = true;
    add(std::move(arrow));
    alignElements();
}

void CombatAbilityGrid::setTextBlock(const std::string& text) {
    text_->setContent(text);
    text_->setLetterShadowColor(kBlack);
}

}  // namespace skald
