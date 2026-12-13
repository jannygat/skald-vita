#include "ui/ListButtons.h"

namespace skald::ui {

namespace {
// C64Color
constexpr Color32 kGrayLight{178, 178, 178, 255};
constexpr Color32 kGray{123, 123, 123, 255};
constexpr Color32 kWhite{255, 255, 255, 255};
constexpr Color32 kRed{129, 51, 56, 255};
}  // namespace

ListButtons::ListButtons(Assets& assets, const Font& font, int width, int height)
    : UICanvasVertical(0, 0, width, height), assets_(assets), font_(font) {}

UITextBlock* ListButtons::createButton() {
    // ListButtonControl.createButton: UITextButton de una línea con la letra pequeña.
    auto button = std::make_unique<UITextBlock>(assets_, 0, 0, baseWidth(), 0, kGrayLight, font_);
    if (center_) button->alignments = Alignments{VAlign::Top, HAlign::Center};
    button->setSingleLine();
    button->stretchHorizontal = true;
    button->foregroundColors.hover = kWhite;
    button->foregroundColors.leftClicked = kGray;
    button->foregroundColors.shadowMain = shadow_;
    button->padding.bottom = 2;
    button->setTabWidth(tabWidth_);
    return addNew(std::move(button));
}

void ListButtons::setTabWidth(int width) {
    tabWidth_ = width;
    for (auto& e : elements()) static_cast<UITextBlock*>(e.get())->setTabWidth(width);
}

void ListButtons::setButtons(const std::vector<std::string>& names, bool redHover) {
    while (elements().size() < names.size()) createButton();
    for (size_t i = 0; i < elements().size(); ++i) {
        auto* button = static_cast<UITextBlock*>(elements()[i].get());
        if (i < names.size()) {
            button->setContent(names[i]);
            // (los iconos de las entradas, getImagePath, llegarán con los estados)
            if (i != 0 && redHover) button->backgroundColors.hover = kRed;
        } else {
            button->setContent(" ");  // setContent()
            button->backgroundColors.hover = Color32{};
        }
    }
    alignElements();
}

ButtonPresses ListButtons::update() { return updateButtons(elements(), isRevealed(), nullptr); }

void ListButtons::collectScrollable(std::vector<UIElement*>& out) const {
    for (const auto& e : elements()) {
        if (e->useableAsScrollableElement()) out.push_back(e.get());
    }
}

// ---------------------------------------------------------------------------------------------
// ControllerSelection

void ControllerSelection::bound(const std::vector<UIElement*>& list) {
    const int count = static_cast<int>(list.size());
    if (current_ < 0) current_ = 0;
    else if (current_ >= count) current_ = count - 1;
}

void ControllerSelection::increment(const std::vector<UIElement*>& list) {
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i]->getHover()) {
            current_ = static_cast<int>(i) + 1;
            break;
        }
    }
    bound(list);
}

void ControllerSelection::decrement(const std::vector<UIElement*>& list) {
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i]->getHover()) {
            current_ = static_cast<int>(i) - 1;
            break;
        }
    }
    bound(list);
}

void ControllerSelection::setToHovered(const std::vector<UIElement*>& list) {
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i]->getHover()) {
            current_ = static_cast<int>(i);
            bound(list);
            return;
        }
    }
}

UIElement* ControllerSelection::current(const std::vector<UIElement*>& list) {
    if (list.empty()) return nullptr;
    bound(list);
    return list[static_cast<size_t>(current_)];
}

}  // namespace skald::ui
