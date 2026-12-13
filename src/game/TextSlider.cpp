#include "game/TextSlider.h"

#include "game/TextStyle.h"

namespace skald {

namespace {
Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

// UIImageButton: la imagen (con sus versiones "Hover" y "Pressed"), un píxel más ancha que ella.
std::unique_ptr<ui::UIElement> imageButton(Assets& assets, const std::string& name) {
    auto button = std::make_unique<ui::UIElement>();
    const std::string base = "images/guiicons/" + name;
    button->backgroundTexture = assets.image(base);
    if (button->backgroundTexture) {
        button->setDimensions(0, 0, button->backgroundTexture->width() + 1, button->backgroundTexture->height());
    }
    button->backgroundTextureHover = assets.image(base + "hover");
    button->backgroundTexturePressed = assets.image(base + "pressed");
    button->setAllowDoubleClick(false);
    return button;
}
}  // namespace

TextSlider::TextSlider(Assets& assets, const GameData& data, const std::string& title, std::vector<std::string> values, int width,
                       const std::string& prefix, int startingIndex)
    : values_(std::move(values)), prefix_(prefix), pointer_(startingIndex) {
    const Color32 black = colorOf(data, "COL_Black", kBlack);
    stretchVertical = true;
    setWidth(width);
    padding.top = 1;
    auto header = std::make_unique<ui::UITextBlock>(assets, 0, 0, 10, 8, colorOf(data, "COL_Cyan", Color32{117, 206, 200, 255}),
                                                    data.font("FON_TinyFontCapitalized"));
    header->stretchHorizontal = true;
    header->padding.bottom = 1;
    header->padding.left = 3;
    header->setLetterShadowColor(textstyle::shadowColor(data));  // C64Color.SmallTextShadowColor
    header->setContent(title);
    add(std::move(header));
    auto row = std::make_unique<ui::UICanvasHorizontal>();
    row->stretchHorizontal = row->stretchVertical = true;
    auto value = std::make_unique<ui::UITextBlock>(assets, 0, 0, 60, 8, colorOf(data, "COL_GrayLight", Color32{178, 178, 178, 255}),
                                                   data.font("FON_TinyFont"));
    value->stretchHorizontal = true;
    value->foregroundColors.hover = colorOf(data, "COL_White", kWhite);
    value->setLetterShadowColor(textstyle::shadowColor(data));
    value->padding.left = 10;
    value->padding.top = 0;
    value_ = row->addNew(std::move(value));
    auto minus = imageButton(assets, "optionsarrowleft");
    minus->padding.right = 10;
    minus_ = row->addNew(std::move(minus));
    auto plus = imageButton(assets, "optionsarrowright");
    plus->padding.left = 10;
    plus_ = row->addNew(std::move(plus));
    add(std::move(row));
    // La línea de debajo: 1 px de alto en marrón.
    auto line = std::make_unique<ui::UIElement>(0, 0, width, 1);
    line->backgroundColors.main = colorOf(data, "COL_Brown", Color32{92, 71, 0, 255});
    add(std::move(line));
    bound();
    showValue();
}

void TextSlider::bound() {
    const int count = static_cast<int>(values_.size());
    if (count == 0) return;
    if (pointer_ >= count) pointer_ = 0;
    else if (pointer_ < 0) pointer_ = count - 1;
}

void TextSlider::showValue() {
    if (values_.empty()) value_->setContent("--Empty--");
    else if (prefix_.empty()) value_->setContent(values_[static_cast<size_t>(pointer_)]);
    else value_->setContent(prefix_ + " " + std::to_string(pointer_ + 1));
    alignElements();
}

bool TextSlider::update() {
    // UITextCustomSliderButton.update
    updateMouseInteraction();
    minus_->updateMouseInteraction();
    plus_->updateMouseInteraction();
    const int before = pointer_;
    if (plus_->getLeftUp()) ++pointer_;
    if (minus_->getLeftUp()) --pointer_;
    bound();
    if (pointer_ == before) return false;
    showValue();
    return true;
}

int TextSlider::updateStep() {
    updateMouseInteraction();
    minus_->updateMouseInteraction();
    plus_->updateMouseInteraction();
    int step = 0;
    if (plus_->getLeftUp()) ++step;
    if (minus_->getLeftUp()) --step;
    return step;
}

void TextSlider::setValueText(const std::string& text) {
    if (value_->content() == text) return;
    value_->setContent(text);
    alignElements();
}

void TextSlider::setHighlighted(bool on) {
    if (value_->isHover() != on) value_->setHover(on);
}

void TextSlider::randomize(Random& random) {
    if (values_.size() <= 1) return;
    pointer_ = random.range(0, static_cast<int>(values_.size()));
    bound();
    showValue();
}

}  // namespace skald
