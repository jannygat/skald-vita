#include "ui/UIElement.h"

namespace skald::ui {

namespace {
inline void mix(uint64_t& h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
}
inline uint64_t colorBits(Color32 c) { return uint64_t(c.r) | uint64_t(c.g) << 8 | uint64_t(c.b) << 16 | uint64_t(c.a) << 24; }
void signatureOf(const UIElement& e, uint64_t& h) {
    mix(h, static_cast<uint64_t>(static_cast<uint32_t>(e.x())) | static_cast<uint64_t>(static_cast<uint32_t>(e.y())) << 32);
    mix(h, static_cast<uint64_t>(static_cast<uint32_t>(e.width())) | static_cast<uint64_t>(static_cast<uint32_t>(e.height())) << 32);
    mix(h, uint64_t(e.getHover()) | uint64_t(e.getLeftDown()) << 1 | uint64_t(e.getRightDown()) << 2 | uint64_t(e.hidden) << 3 |
               uint64_t(e.isRevealed()) << 4);
    mix(h, reinterpret_cast<uintptr_t>(e.backgroundTexture));
    mix(h, reinterpret_cast<uintptr_t>(e.foregroundTexture));
    mix(h, colorBits(e.foregroundColors.main) | colorBits(e.foregroundColors.outlineMain) << 32);
    mix(h, colorBits(e.backgroundColors.main) | uint64_t(static_cast<uint32_t>(e.padding.top)) << 32);
    mix(h, e.visualKey());
    if (const auto* canvas = dynamic_cast<const UICanvas*>(&e)) {
        mix(h, canvas->elements().size());
        for (const auto& child : canvas->elements()) signatureOf(*child, h);
    }
}
}  // namespace

uint64_t visualSignature(const UIElement& element) {
    uint64_t h = 1469598103934665603ull;
    signatureOf(element, h);
    return h;
}

namespace {
void (*g_clickSound)() = nullptr;
}
void setClickSound(void (*sound)()) { g_clickSound = sound; }

MouseState& mouse() {
    static MouseState state;
    return state;
}

// ---------------------------------------------------------------------------------------------
// UIElement

int UIElement::width() const {
    int w = 0;
    if (stretchHorizontal) {
        if (backgroundTexture) w = backgroundTexture->width();
        if (foregroundTexture && foregroundTexture->width() > w) w = foregroundTexture->width();
        w += horizontalPadding();
    }
    return w > width_ ? w : width_;
}

int UIElement::height() const {
    if (hidden) return 0;
    int h = 0;
    if (backgroundTexture) h = backgroundTexture->height();
    if (foregroundTexture && foregroundTexture->height() > h) h = foregroundTexture->height();
    h += verticalPadding();
    return h > height_ ? h : height_;
}

void UIElement::setTargetDimensions(int x, int y, int w, int h) {
    (void)w;  // el original guarda ancho y alto de destino, pero solo anima la posición
    (void)h;
    hasTarget_ = true;
    targetX_ = x;
    targetY_ = y;
}

bool UIElement::hasArrived() const { return !hasTarget_ || (x_ == targetX_ && y_ == targetY_); }

void UIElement::arrive() {
    constexpr int kStep = 10;
    int dx = 0, dy = 0;
    if (x_ < targetX_) dx = kStep;
    else if (x_ > targetX_) dx = -kStep;
    if (y_ < targetY_) dy = kStep;
    else if (y_ > targetY_) dy = -kStep;
    x_ += dx;
    y_ += dy;
    if (x_ >= targetX_ - kStep && x_ <= targetX_ + kStep) x_ = targetX_;
    if (y_ >= targetY_ - kStep && y_ <= targetY_ + kStep) y_ = targetY_;
    alignElements();
}

void UIElement::drawColorBackground(Color32 color, Image& target) {
    if (!colorBackground_ || colorBackground_->width() != width() || colorBackground_->height() != height()) {
        colorBackground_ = std::make_unique<Image>(width(), height());
    }
    colorBackground_->clear(color);
    colorBackground_->drawOnto(target, x_, y_ - colorBackground_->height());
}

void UIElement::drawForegroundShadow(Image& target, int x, int y) {
    if (isSet(foregroundColors.shadowMain)) foregroundTexture->drawOntoTinted(target, x - 1, y - 1, foregroundColors.shadowMain);
}

void UIElement::draw(Image& target) {
    if (hidden) return;
    if (!hasArrived()) arrive();
    if (leftDown_ && isSet(backgroundColors.leftClicked)) drawColorBackground(backgroundColors.leftClicked, target);
    else if (hover && isSet(backgroundColors.hover)) drawColorBackground(backgroundColors.hover, target);
    else if (isSet(backgroundColors.main)) drawColorBackground(backgroundColors.main, target);
    if (backgroundTexture) {
        const Image* bg = backgroundTexture;
        if (leftDown_ && backgroundTexturePressed) bg = backgroundTexturePressed;
        else if (hover && backgroundTextureHover) bg = backgroundTextureHover;
        bg->drawOnto(target, x_, y_ - backgroundTexture->height());
    }
    if (isRevealed() && foregroundTexture) {
        const int fx = x_ + padding.left;
        const int fy = y_ - height() + padding.top;
        drawForegroundShadow(target, fx, fy);
        if (leftDown_ && isSet(foregroundColors.leftClicked)) foregroundTexture->drawOntoTinted(target, fx, fy, foregroundColors.leftClicked);
        else if (hover && isSet(foregroundColors.hover)) foregroundTexture->drawOntoTinted(target, fx, fy, foregroundColors.hover);
        else if (isSet(foregroundColors.main)) foregroundTexture->drawOntoTinted(target, fx, fy, foregroundColors.main);
        else foregroundTexture->drawOnto(target, fx, fy);
        Color32 outline = foregroundColors.outlineMain;
        if (leftDown_ && isSet(foregroundColors.outlineClicked)) outline = foregroundColors.outlineClicked;
        else if (hover && isSet(foregroundColors.outlineHover)) outline = foregroundColors.outlineHover;
        if (isSet(outline)) foregroundTexture->outline(outline).drawOnto(target, fx - 1, fy - 1);
    }
}

void UIElement::updateMouseInteraction() {
    const MouseState& m = mouse();
    bool isHover = false, isLeftDown = false, isRightDown = false, isLeftUp = false, isRightUp = false, isDouble = false;
    if (mouseTimer_ >= 0) {
        if (mouseTimer_ == 0) mouseTimer_ = -1;
        else --mouseTimer_;
    }
    const bool covered = yieldToTooltips && m.overTooltip;  // una descripción emergente lo tapa
    if (isRevealed() && !covered && m.x >= 0 && containsPoint(m.x, m.y)) {
        isHover = true;
        if (m.up[0] && focus_) {
            if (allowDoubleClick_ && doubleClickCooldown_) {
                doubleClickCooldown_ = false;  // la segunda pulsación del doble clic no cuenta como clic
            } else {
                focus_ = true;
                isLeftUp = true;
            }
        } else if (m.up[1] && focus_) {
            isRightUp = true;
        } else if (m.pressed[0] || m.pressed[1]) {
            focus_ = true;
            if (g_clickSound) g_clickSound();
            if (m.pressed[0] && allowDoubleClick_) {
                if (mouseTimer_ < 0) {
                    mouseTimer_ = 30;
                    doubleClickCooldown_ = false;
                } else if (mouseTimer_ > 0) {
                    isDouble = true;
                    doubleClickCooldown_ = true;
                    mouseTimer_ = -1;
                }
            }
        } else if (m.held[0]) {
            isLeftDown = true;
        } else if (m.held[1]) {
            isRightDown = true;
        }
    }
    if (m.anyKeyUp) focus_ = false;
    setMouseInteraction(isHover, isLeftDown, isRightDown, isLeftUp, isRightUp, isDouble);
}

void UIElement::setMouseInteraction(bool hoverValue, bool leftDown, bool rightDown, bool leftUp, bool rightUp, bool doubleClick) {
    hover = hoverValue;
    leftDown_ = leftDown;
    rightDown_ = rightDown;
    leftUp_ = leftUp;
    rightUp_ = rightUp;
    doubleClick_ = doubleClick;
}

// ---------------------------------------------------------------------------------------------
// UICanvas

UIElement* UICanvas::add(std::unique_ptr<UIElement> element) {
    if (!element) return nullptr;
    element->setReveal(isRevealed());
    elements_.push_back(std::move(element));
    alignElements();
    return elements_.back().get();
}

void UICanvas::removeLastElement() {
    if (elements_.empty()) return;
    elements_.pop_back();
    alignElements();
}

int UICanvas::drawXAnchor() const {
    if (alignments.horizontal == HAlign::Center) return x() + padding.left + baseWidth() / 2;
    if (alignments.horizontal == HAlign::Right) return x() + width();
    return x();
}

void UICanvas::draw(Image& target) {
    UIElement::draw(target);
    if (!revealed) return;
    for (auto& e : elements_) e->draw(target);
}

void UICanvas::reveal() {
    // Descubre como mucho dos hijos sin descubrir por llamada (recursivo): el texto aparece poco a poco.
    UIElement::reveal();
    int count = 0;
    for (auto& e : elements_) {
        if (e->isRevealed()) continue;
        e->reveal();
        if (++count >= 2) break;
    }
}

void UICanvas::setReveal(bool value) {
    UIElement::setReveal(value);
    for (auto& e : elements_) e->setReveal(value);
}

bool UICanvas::isRevealed() const {
    if (!UIElement::isRevealed()) return false;
    for (const auto& e : elements_) {
        if (!e->isRevealed()) return false;
    }
    return revealed;
}

void UICanvas::alignElements() {
    for (auto& e : elements_) e->alignElements();
}

void UICanvas::setMouseInteraction(bool hoverValue, bool leftDown, bool rightDown, bool leftUp, bool rightUp, bool doubleClick) {
    UIElement::setMouseInteraction(hoverValue, leftDown, rightDown, leftUp, rightUp, doubleClick);
    for (auto& e : elements_) e->setMouseInteraction(hoverValue, leftDown, rightDown, leftUp, rightUp, doubleClick);
}

// ---------------------------------------------------------------------------------------------
// UICanvasVertical

int UICanvasVertical::width() const {
    int w = baseWidth() + horizontalPadding();
    if (!stretchHorizontal) return w;
    for (const auto& e : elements()) {
        if (e->width() + horizontalPadding() > w) w = e->width() + horizontalPadding();
    }
    return w;
}

int UICanvasVertical::height() const {
    if (hidden) return 0;
    if (!stretchVertical) return baseHeight();
    int h = 0;
    for (const auto& e : elements()) h += e->height();
    h += verticalPadding();
    return h > baseHeight() ? h : baseHeight();
}

void UICanvasVertical::alignElements() {
    int cursor = y() - padding.top;
    int shift = 0;
    if (alignments.vertical == VAlign::Bottom) {
        for (const auto& e : elements()) shift += e->height();
    }
    for (auto& e : elements()) {
        if (!e->fixedPosition) {
            if (alignments.horizontal == HAlign::Center) e->setX(drawXAnchor() - e->width() / 2);
            else e->setX(x() + padding.left);
            e->setY(cursor + shift);
            cursor -= e->height();
        }
        e->alignElements();
    }
}

// ---------------------------------------------------------------------------------------------
// UICanvasHorizontal

int UICanvasHorizontal::width() const {
    if (!stretchHorizontal) return baseWidth();
    int w = 0;
    for (const auto& e : elements()) w += e->width();
    w += horizontalPadding();
    return w > baseWidth() ? w : baseWidth();
}

int UICanvasHorizontal::height() const {
    if (hidden) return 0;
    if (!stretchVertical) return baseHeight();
    int h = baseHeight();
    for (const auto& e : elements()) {
        if (e->height() > h) h = e->height() + verticalPadding();  // sic: como el original
    }
    return h;
}

void UICanvasHorizontal::alignElements() {
    if (alignments.horizontal == HAlign::Center) {
        int total = 0;
        for (const auto& e : elements()) {
            if (!e->fixedPosition) total += e->width();
        }
        int offset = 0;
        for (auto& e : elements()) {
            if (!e->fixedPosition) {
                e->setX(drawXAnchor() - total / 2 + offset);
                e->setY(y() + padding.top);
                offset += e->width();
            }
            e->alignElements();
        }
        return;
    }
    int cursor = x() + padding.left;
    for (auto& e : elements()) {
        if (!e->fixedPosition) {
            e->setX(cursor);
            e->setY(y() + padding.top);
            cursor += e->width();
        }
        e->alignElements();
    }
}

}  // namespace skald::ui
