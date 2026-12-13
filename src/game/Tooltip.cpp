#include "game/Tooltip.h"

#include "game/TextStyle.h"

#include <cmath>

namespace skald {

namespace {
Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}
}  // namespace

void Tooltip::set(const std::string& message, const ui::TooltipCategory* category) {
    if (message.empty()) return;
    clickBuffer_ = true;
    const ui::MouseState& m = ui::mouse();
    std::unique_ptr<ui::UITextBlock> old = std::move(block_);
    scrollbar_.reset();
    // UITooltip: SmallTextColor y la fuente de las descripciones (ajustes de letra), sombra negra, márgenes
    // (7, 7, 7, 9).
    auto block = std::make_unique<ui::UITextBlock>(assets_, m.x, m.y, 0, 0, textstyle::textColor(data_), textstyle::descriptionFont(data_));
    block->setLetterShadowColor(kBlack);
    block->yieldToTooltips = false;
    auto background = [&](const char* name) { return assets_.image(std::string("images/guiicons/") + name); };
    block->backgroundTexture = background("textboxtooltip1");
    if (block->backgroundTexture) block->setWidth(block->backgroundTexture->width());
    block->padding = ui::Padding{7, 7, 7, 9};
    block->setTooltips(category);
    block->stretchVertical = true;
    block->setContent(message);
    const int h = block->height();
    const char* bg = "textboxtooltip8";
    if (h < 30) bg = "textboxtooltip00";
    else if (h < 40) bg = "textboxtooltip0";
    else if (h < 70) bg = "textboxtooltip1";
    else if (h < 90) bg = "textboxtooltip2";
    else if (h < 130) bg = "textboxtooltip3";
    else if (h < 170) bg = "textboxtooltip4";
    else if (h < 210) bg = "textboxtooltip5";
    else if (h <= 260) bg = "textboxtooltip6";
    else if (h <= 285) bg = "textboxtooltip7";
    block->backgroundTexture = background(bg);
    const Image* tex = block->backgroundTexture;
    if (tex && (h > 260)) {
        // Los más largos: más anchos (y el último, con barra de desplazamiento).
        block->setWidth(h <= 285 ? tex->width() : tex->width() - 12);
        block->forceSetContent(message);
        if (h > 285) scrollbar_ = std::make_unique<ui::UIScrollbar>(11, tex->height() - 8, block.get());
    }
    block->stretchVertical = false;
    if (tex) block->setHeight(tex->height());
    if (old) {
        block->setX(old->x());
        block->setY(old->y());
        if (block->y() - block->height() > m.y) block->setY(m.y + block->height() - 10);
        if (block->x() + block->width() < m.x) block->setX(m.x - block->width() / 2);
    } else {
        block->setX(m.x - block->width() / 2);
        block->setY(m.y + block->height() - 10);
    }
    block_ = std::move(block);
    ensureOnScreen();
    block_->alignElements();
    shownSignature_ = 0;
}

void Tooltip::clear() {
    block_.reset();
    scrollbar_.reset();
}

void Tooltip::ensureOnScreen() {
    // UIElement.ensureOnScreen
    ui::UITextBlock& b = *block_;
    if (b.x() < 0) b.setX(0);
    else if (b.x() + b.width() > 480 && b.width() < 480) b.setX(480 - b.width());
    if (b.y() > 270) b.setY(270);
    else if (b.y() - b.height() < 0) b.setY(b.height() > 270 ? 270 : b.height());
}

bool Tooltip::update() {
    bool changed = false;
    if (block_ && !clickBuffer_) {
        block_->updateMouseInteraction();
        block_->updateTooltipWords();  // (el texto de dentro también tiene palabras clave)
        if (scrollbar_) {
            // UITooltip.updateScrollbar
            scrollbar_->setX(block_->x() + (block_->width() - 20));
            scrollbar_->setY(block_->y() - 6);
            scrollbar_->updateMouseInteraction();
            scrollbar_->setIncrement(block_->maxLines());
            block_->setScrollIndex(static_cast<int>(std::nearbyint(static_cast<float>(block_->maxLines()) * scrollbar_->degree())));
            block_->alignElements();
        }
        if (!block_->getHover() || ui::mouse().pressed[1]) {
            clear();
            changed = true;
        }
    }
    clickBuffer_ = false;
    if (block_) {
        const uint64_t signature = ui::visualSignature(*block_) ^ (scrollbar_ ? ui::visualSignature(*scrollbar_) * 31 : 0);
        if (signature != shownSignature_) {
            shownSignature_ = signature;
            changed = true;
        }
    }
    return changed;
}

void Tooltip::draw(Image& target) {
    if (!block_) return;
    block_->draw(target);
    if (scrollbar_) scrollbar_->draw(target);
}

}  // namespace skald
