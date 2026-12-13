#include "ui/Controls.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace skald::ui {

ButtonPresses updateButtons(std::vector<std::unique_ptr<UIElement>>& buttons, bool revealed,
                            const std::function<bool(int)>& padPressed) {
    ButtonPresses result;
    if (!revealed) return result;
    for (size_t i = 0; i < buttons.size(); ++i) {
        UIElement& button = *buttons[i];
        const int index = static_cast<int>(i);
        if (button.hidden) {
            button.setMouseInteraction(false, false, false, false, false, false);
            continue;
        }
        button.updateMouseInteraction();
        if (button.getDoubleClicked()) result.doubleClicked = index;
        if (button.getHover()) result.hover = index;
        if (button.getLeftUp() || (padPressed && padPressed(index))) result.left = index;
        else if (button.getRightUp()) result.right = index;
    }
    return result;
}

// ---------------------------------------------------------------------------------------------
// UIScrollbar

namespace {
// C64Color: los grises de la barra.
constexpr Color32 kGray{123, 123, 123, 255};
constexpr Color32 kGrayDark{74, 74, 74, 255};
constexpr Color32 kGrayLight{178, 178, 178, 255};
constexpr Color32 kWhite{255, 255, 255, 255};
}  // namespace

UIScrollbar::UIScrollbar(int width, int height, UIElement* target)
    : UIElement(0, 0, width, height), target_(target), bar_(8, height), upButton_(6, 8), downButton_(6, 8) {
    padding.left = 1;
    padding.top = 1;
    setAllowDoubleClick(false);
    bar_.clear(kGray);
    upButton_.clear(kGrayDark);
    downButton_.clear(kGrayDark);
    setHead();
}

int UIScrollbar::scrollableHeight() const { return height() - (downButton_.height() + upButton_.height() + 2); }
int UIScrollbar::scrollDownButtonY() const { return y() - (1 + padding.top + downButton_.height()); }
int UIScrollbar::scrollUpButtonY() const { return y() - (bar_.height() + padding.top - 1); }

void UIScrollbar::setHead() {
    const int scrollable = scrollableHeight();
    const int h = std::clamp(scrollable / increment_ - 2, 2, std::max(2, scrollable));
    head_ = Image(6, h);
    head_.clear(kGrayLight);
    headLight_ = Image(6, h);
    headLight_.clear(kWhite);
}

void UIScrollbar::setIncrement(int increment) {
    if (increment == increment_) return;
    increment_ = increment == 0 ? 1 : increment;
    setHead();
}

void UIScrollbar::scrollByIncrement(bool up) {
    if (increment_ <= 1) return;
    const float step = 1.0f / static_cast<float>(increment_);
    degree_ = std::clamp(degree_ + (up ? step : -step), 0.0f, 1.0f);
}

bool UIScrollbar::canMouseWheelScroll() const {
    // UIScrollbarStandard: el puntero sobre la zona que desplaza (o sobre la propia barra).
    if (wheelAnywhere_) return true;
    const MouseState& m = mouse();
    if (target_ && m.x >= 0 && target_->containsPoint(m.x, m.y)) return true;
    return getHover();
}

void UIScrollbar::updateMouseInteraction() {
    UIElement::updateMouseInteraction();
    const MouseState& m = mouse();
    const float py = static_cast<float>(m.y);
    const int downY = scrollDownButtonY();
    wheelScrollable_ = canMouseWheelScroll();
    if (wheelScrollable_ && m.wheel > 0) {
        scrollDownByIncrement();
    } else if (wheelScrollable_ && m.wheel < 0) {
        scrollUpByIncrement();
    } else if (py > static_cast<float>(downY)) {
        if (leftUp_) scrollDownByIncrement();
    } else if (py < static_cast<float>(downY - scrollableHeight())) {
        if (leftUp_) scrollUpByIncrement();
    } else if (getHover() && leftDown_) {
        degree_ = std::fabs((py - static_cast<float>(downY)) / static_cast<float>(scrollableHeight()));
    }
}

uint32_t UIScrollbar::visualKey() const {
    uint32_t bits = 0;
    static_assert(sizeof(float) == sizeof(uint32_t), "float de 32 bits");
    std::memcpy(&bits, &degree_, sizeof(bits));
    return bits ^ static_cast<uint32_t>(increment_) * 2654435761u ^ (wheelScrollable_ ? 0x80000000u : 0u);
}

void UIScrollbar::draw(Image& target) {
    if (hidden) return;
    bar_.drawOnto(target, padding.left + x(), y() - padding.top - bar_.height());
    const Image& head = wheelScrollable_ ? headLight_ : head_;
    const int travel = static_cast<int>(std::nearbyint(static_cast<float>(scrollableHeight() - (head.height() + 2)) * degree_));
    head.drawOnto(target, padding.left + x() + 1, scrollDownButtonY() - (padding.top + head.height() + travel));
    downButton_.drawOnto(target, padding.left + x() + 1, scrollDownButtonY());
    upButton_.drawOnto(target, padding.left + x() + 1, scrollUpButtonY());
}

}  // namespace skald::ui
