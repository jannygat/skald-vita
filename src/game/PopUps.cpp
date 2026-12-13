#include "game/PopUps.h"

#include "game/Settings.h"
#include "game/TextSlider.h"
#include "game/TextStyle.h"

#include "game/Audio.h"

#include <algorithm>
#include <cstdio>
#include <cmath>

#include "game/Abilities.h"
#include "game/AbilityGrid.h"
#include "game/Character.h"
#include "game/Descriptions.h"
#include "game/TextTools.h"

namespace skald {

// ---------------------------------------------------------------------------------------------
// PopUp (PopUpBase / PopUpUIBase)

Color32 PopUp::color(const char* id, Color32 fallback) const {
    const ColorDef* c = data_.color(id);
    return c ? c->color : fallback;
}

void PopUp::createFrame(int x, int y, const char* background) {
    // PopUpUIBase.setBackgroundAndSize: ancho = fondo - 2 * 12, alto = fondo, márgenes (20, 12, 10, 12).
    ui_ = std::make_unique<ui::UICanvasVertical>();
    const Image* bg = assets_.image(std::string("images/guiicons/") + background);
    ui_->backgroundTexture = bg;
    ui_->setPosition(x, y);
    ui_->setWidth(bg ? bg->width() - 24 : 0);
    ui_->setHeight(bg ? bg->height() : 0);
    ui_->padding = ui::Padding{20, 12, 10, 12};
}

ui::UITextBlock* PopUp::addText(const std::string& text, Color32 textColor, const Font& font, bool centered) {
    auto block = std::make_unique<ui::UITextBlock>(assets_, 0, 0, ui_->baseWidth() - 2, 0, textColor, font);
    if (centered) block->alignments.horizontal = ui::HAlign::Center;
    block->foregroundColors.shadowMain = color("COL_Black", kBlack);
    block->padding = ui::Padding{3, 0, 3, 3};  // textBoxPadding
    block->setContent(text);
    return ui_->addNew(std::move(block));
}

void PopUp::addButtons(const std::vector<std::string>& labels) {
    // PopUpUIBase.setButtons -> UIPopUpButtonControl(x + izquierda + 1, y - alto + 32, ancho, 32): fila centrada.
    auto row = std::make_unique<ui::UICanvasHorizontal>(ui_->x() + ui_->padding.left + 1, ui_->y() - ui_->height() + 32,
                                                        ui_->baseWidth(), 32);
    row->alignments.horizontal = ui::HAlign::Center;
    row->fixedPosition = true;
    const Image* bg = assets_.image("images/guiicons/technicalbuttonmedium");
    for (const std::string& label : labels) {
        // UITextButtonControlHorizontalBase.createButton
        auto button = std::make_unique<ui::UITextBlock>(assets_, 0, 0, 0, 0, color("COL_Cyan", Color32{117, 206, 200, 255}),
                                                        data_.font("FON_TinyFont"));
        button->foregroundColors.hover = color("COL_Yellow", Color32{237, 241, 113, 255});
        button->foregroundColors.shadowMain = color("COL_Black", kBlack);
        button->backgroundTexture = bg;
        button->setWidth(bg ? bg->width() : 63);
        button->padding.top = 3;
        button->padding.left = 1;
        button->padding.right = 0;
        button->alignments = ui::Alignments{ui::VAlign::Center, ui::HAlign::Center};
        button->setContent(label);
        row->add(std::move(button));
    }
    buttons_ = ui_->addNew(std::move(row));
    selected_ = 0;  // buttons.clearCurrentSelectedButton: con mando, el puntero empieza en el primero
    updateHover();
}

void PopUp::addStandardTexts(const std::string& main, const std::vector<std::string>& buttons) {
    const Font& tiny = data_.font("FON_TinyFont");
    main_ = addText(main, color("COL_White", kWhite), tiny, true);
    secondary_ = addText("", color("COL_White", kWhite), tiny, false);
    tertiary_ = addText("", color("COL_GrayLight", Color32{178, 178, 178, 255}), tiny, false);
    addButtons(buttons);
    ui_->alignElements();
}

void PopUp::setMainText(const std::string& text) {
    if (!main_ || main_->content() == text) return;
    main_->setContent(text);
    ui_->alignElements();
}

void PopUp::setSecondaryText(const std::string& text) {
    if (!secondary_ || secondary_->content() == text) return;
    secondary_->setContent(text);
    if (!text.empty()) {
        secondary_->backgroundTexture = assets_.image("images/guiicons/popuptextbackground");
        secondary_->padding.top = 5;
    }
    ui_->alignElements();
}

void PopUp::setTertiaryText(const std::string& text) {
    if (!tertiary_ || tertiary_->content() == text) return;
    tertiary_->setContent(text);
    ui_->alignElements();
}

void PopUp::setButtonsText(const std::vector<std::string>& labels) {
    if (!buttons_) return;
    auto& list = buttons_->elements();
    // UIPopUpButtonControl.setButtonText: con menos textos que botones, la fila se rehace solo con los necesarios.
    if (labels.size() < list.size()) {
        list.resize(labels.size());
        if (selected_ >= static_cast<int>(list.size())) selected_ = std::max(0, static_cast<int>(list.size()) - 1);
        updateHover();
    }
    for (size_t i = 0; i < list.size(); ++i) {
        auto* button = static_cast<ui::UITextBlock*>(list[i].get());
        button->setContent(i < labels.size() && !labels[i].empty() ? labels[i] : " ");
    }
    buttons_->alignElements();
}

std::string PopUp::textSnapshot() const {
    std::string s = (main_ ? main_->content() : "") + "|" + (secondary_ ? secondary_->content() : "") + "|" +
                    (tertiary_ ? tertiary_->content() : "");
    if (buttons_) {
        for (const auto& e : buttons_->elements()) s += "|" + static_cast<const ui::UITextBlock*>(e.get())->content();
    }
    return s;
}

bool PopUp::moveSelection(const InputState& input) {
    const int count = buttons_ ? static_cast<int>(buttons_->elements().size()) : 0;
    bool changed = false;
    if (input.isPressed(Action::Up) || input.isPressed(Action::Left)) {
        if (selected_ > 0) {
            --selected_;
            changed = true;
        }
    } else if (input.isPressed(Action::Down) || input.isPressed(Action::Right)) {
        if (selected_ < count - 1) {
            ++selected_;
            changed = true;
        }
    }
    if (changed) updateHover();
    return changed;
}

void PopUp::updateHover() {
    if (!buttons_) return;
    auto& list = buttons_->elements();
    for (size_t i = 0; i < list.size(); ++i) list[i]->setHover(static_cast<int>(i) == selected_);
}

int PopUp::updateMouseButtons(bool& changed) {
    if (!buttons_ || ui::mouse().x < 0) return -1;
    auto& list = buttons_->elements();
    int pressed = -1, hovered = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        const bool wasHover = list[i]->isHover();
        list[i]->updateMouseInteraction();
        if (list[i]->getHover()) hovered = static_cast<int>(i);
        if (list[i]->getLeftUp()) pressed = static_cast<int>(i);
        if (list[i]->isHover() != wasHover || list[i]->getLeftDown()) changed = true;
    }
    // El resaltado del mando/teclado sigue al ratón; si el ratón no está encima de ninguno, se conserva.
    if (hovered >= 0) selected_ = hovered;
    updateHover();
    return pressed;
}

bool PopUp::handle(const InputState& input) {
    if (handled_) return false;
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    if (clicked >= 0) {
        onButton(clicked);
        return true;
    }
    changed = moveSelection(input) || changed;
    const int count = buttons_ ? static_cast<int>(buttons_->elements().size()) : 0;
    if (input.isPressed(Action::Confirm)) {
        if (confirmClosesDirectly_ || count > 0) onButton(confirmClosesDirectly_ ? 0 : selected_);
        changed = true;
    }
    return changed;
}

// ---------------------------------------------------------------------------------------------
// PopUpOK

PopUpOK::PopUpOK(Assets& assets, const GameData& data, const std::string& text) : PopUp(assets, data) {
    // PopUpUIBase.createUI con la posición (90, 175) y el fondo "TextBoxPopup".
    createFrame(90, 175, "TextBoxPopup");
    const Font& tiny = data_.font("FON_TinyFont");
    addText(text, color("COL_White", kWhite), tiny, true);
    addText("", color("COL_White", kWhite), tiny, false);
    addText("", color("COL_GrayLight", Color32{178, 178, 178, 255}), tiny, false);
    addButtons({"Continue"});
    ui_->alignElements();
    confirmClosesDirectly_ = true;  // PopUpOK.handle: la tecla de acción principal también cierra
}

void PopUpOK::onButton(int index) {
    (void)index;
    setHandled();
}

// ---------------------------------------------------------------------------------------------
// PopUpBook

PopUpBook::PopUpBook(Assets& assets, const GameData& data, const std::string& content) : PopUp(assets, data) {
    // ItemBook.getContent: las páginas separadas por "*" (sin espacios a los lados), en número par.
    if (!content.empty()) {
        size_t start = 0;
        while (true) {
            const size_t end = content.find('*', start);
            std::string page = content.substr(start, end == std::string::npos ? std::string::npos : end - start);
            const size_t a = page.find_first_not_of(" \t\r\n"), b = page.find_last_not_of(" \t\r\n");
            pages_.push_back(a == std::string::npos ? "" : page.substr(a, b - a + 1));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (pages_.size() % 2 != 0) pages_.push_back(" ");
    }
    while (pages_.size() < 2) pages_.push_back("");
    createFrame(67, 225, "PopUpBook");
    // PopUpUIBook.createUI: una fila con las dos páginas (gris claro, márgenes 5 y 3) y los botones.
    auto pages = std::make_unique<ui::UICanvasHorizontal>(0, 0, ui_->baseWidth(), ui_->baseHeight());
    auto makePage = [&]() {
        auto page = std::make_unique<ui::UITextBlock>(assets_, 0, 0, ui_->baseWidth() / 2 - 3, ui_->baseHeight(),
                                                      color("COL_GrayLight", Color32{178, 178, 178, 255}), data_.font("FON_TinyFont"));
        page->foregroundColors.shadowMain = textstyle::shadowColor(data_);  // C64Color.SmallTextShadowColor
        page->padding.left = 5;
        page->padding.right = 3;
        return page;
    };
    left_ = pages->addNew(makePage());
    right_ = pages->addNew(makePage());
    ui_->add(std::move(pages));
    addButtons({"1) ...", "2) Leave", "3) ..."});
    ui_->alignElements();
    refresh();
}

void PopUpBook::refresh() {
    left_->setContent(pages_[static_cast<size_t>(page_)]);
    right_->setContent(pages_[static_cast<size_t>(page_ + 1)]);
    setButtonsText({std::string("1) ") + (page_ > 1 ? "Prev." : "..."), "2) Leave",
                    std::string("3) ") + (page_ < static_cast<int>(pages_.size()) - 2 ? "Next" : "...")});
    ui_->alignElements();
}

void PopUpBook::onButton(int index) {
    if (index == 0 && page_ > 1) {  // flipPageBack (sic: solo desde la tercera página)
        page_ -= 2;
        audio::playPaperSound();
    } else if (index == 1) {
        setHandled();
    } else if (index == 2 && page_ < static_cast<int>(pages_.size()) - 2) {  // flipPage
        page_ += 2;
        audio::playPaperSound();
    }
}

bool PopUpBook::handle(const InputState& input) {
    if (handled()) return false;
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    changed = moveSelection(input) || changed;
    const int before = page_;
    if (clicked >= 0) onButton(clicked);
    else if (input.isPressed(Action::Cancel)) onButton(1);
    else if (input.isPressed(Action::Confirm)) onButton(2);  // getPressedMainInteractKey: la página siguiente
    if (handled()) return true;
    if (page_ != before) {
        refresh();
        changed = true;
    }
    return changed || clicked >= 0;
}

// ---------------------------------------------------------------------------------------------
// PopUpYesNo

PopUpYesNo::PopUpYesNo(Assets& assets, const GameData& data, const std::string& text, std::function<void(bool)> done,
                       std::vector<std::string> buttons)
    : PopUp(assets, data), done_(std::move(done)) {
    createFrame(90, 175, "TextBoxPopup");
    addStandardTexts(text, buttons);
}

void PopUpYesNo::onButton(int index) {
    setHandled();
    if (done_) done_(index == 0);
}

bool PopUpYesNo::handle(const InputState& input) {
    if (handled()) return false;
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    changed = moveSelection(input) || changed;
    if (input.isPressed(Action::Confirm) || clicked == 0) {
        onButton(0);
        return true;
    }
    if (input.isPressed(Action::Cancel) || clicked == 1) {
        onButton(1);
        return true;
    }
    return changed;
}

// ---------------------------------------------------------------------------------------------
// PopUpVisualStyle

PopUpVisualStyle::PopUpVisualStyle(Assets& assets, const GameData& data, std::function<void()> changed, std::function<void(bool)> done)
    : PopUp(assets, data), changed_(std::move(changed)), done_(std::move(done)) {
    // PopUpUISimple con setPosition(90, 210), el fondo "TextBoxPopupOptions" y márgenes (15, 12, 10, 12).
    createFrame(90, 210, "TextBoxPopupOptions");
    ui_->padding.top = 15;
    const Font& tiny = data_.font("FON_TinyFont");
    main_ = addText("", color("COL_White", kWhite), tiny, true);
    // setSecondaryTextContent (sin el fondo de las normales): centrado arriba, 16 px por debajo.
    secondary_ = addText("Choose a visual style. DEFAULT is recommended. This can also be customized in the SETTINGS menu.\n",
                         color("COL_White", kWhite), tiny, false);
    secondary_->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    secondary_->padding.bottom = 16;
    // setTertiaryDescription: UITextSliderControl (118 px, a 16 px) con los ajustes de la letra.
    auto control = std::make_unique<ui::UICanvasVertical>(0, 0, 118, 0);
    control->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    control->padding.left = 16;
    control->stretchVertical = true;
    Settings::Fonts& f = settings().fonts;
    const int fontColors = static_cast<int>(data_.colorIds("font").size());
    auto wrap = [](int v, int count) { return v >= count ? 0 : (v < 0 ? count - 1 : v); };
    auto add = [&](const char* title, std::function<std::string()> print, std::function<void(int)> increment) {
        auto slider = std::make_unique<TextSlider>(assets_, data_, title, std::vector<std::string>{}, control->baseWidth(), "", 0);
        slider->setValueText(print());
        sliders_.push_back({control->addNew(std::move(slider)), std::move(print), std::move(increment)});
    };
    add("Description Font", [&f] { return "Font " + std::to_string(f.descriptionFont + 1); },
        [&f, wrap](int i) { f.descriptionFont = wrap(f.descriptionFont + i, 4); });
    add("Description Color", [&f] { return "Color " + std::to_string(f.descriptionColor + 1); },
        [&f, wrap, fontColors](int i) { f.descriptionColor = wrap(f.descriptionColor + i, fontColors); });
    add("Text Background Color",
        [&f] {
            static const char* const kNames[3] = {"Classic", "Dark", "Black"};
            return std::string(kNames[f.textBackground >= 0 && f.textBackground < 3 ? f.textBackground : 0]);
        },
        [&f, wrap](int i) { f.textBackground = wrap(f.textBackground + i, 3); });
    ui_->add(std::move(control));
    addButtons({"Default", "Continue", "Cancel"});
    applyStyle();
    ui_->alignElements();
}

void PopUpVisualStyle::applyStyle() {
    // PopUpUIVisualStyle.update: el texto con la letra y los colores de los ajustes (rehecho si cambian) y el
    // fondo con el del texto ("…Brown", "…Black").
    const Color32 text = textstyle::textColor(data_), shadow = textstyle::shadowColor(data_);
    const Font& font = textstyle::descriptionFont(data_);
    char key[96];
    std::snprintf(key, sizeof(key), "%p/%u,%u,%u,%u/%u,%u,%u,%u/%s", static_cast<const void*>(&font), text.r, text.g, text.b, text.a,
                  shadow.r, shadow.g, shadow.b, shadow.a, textstyle::backgroundSuffix());
    if (styleKey_ == key) return;
    styleKey_ = key;
    secondary_->foregroundColors.main = text;
    secondary_->foregroundColors.shadowMain = shadow;
    secondary_->setFont(font);  // forceSetContent
    if (const Image* bg = textstyle::background(assets_, "images/guiicons/textboxpopupoptions")) ui_->backgroundTexture = bg;
    ui_->alignElements();
}

void PopUpVisualStyle::onButton(int index) {
    // PopUpVisualStyle.handle: "Default" deja la letra de fábrica; "Default" y "Continue" empiezan la partida.
    setHandled();
    if (index == 0) {
        settings().resetFonts();
        if (changed_) changed_();
    }
    if (done_) done_(index == 0 || index == 1);
}

bool PopUpVisualStyle::handle(const InputState& input) {
    if (handled()) return false;
    bool changed = false;
    // textSliderControl.update: las flechas con el ratón (y, con la cruceta, el deslizador elegido).
    for (size_t i = 0; i < sliders_.size(); ++i) {
        int step = sliders_[i].slider->updateStep();
        if (static_cast<int>(i) == focus_) {
            if (input.isPressed(Action::Left)) step = -1;
            else if (input.isPressed(Action::Right)) step = 1;
        }
        if (step != 0) {
            sliders_[i].increment(step);
            if (changed_) changed_();
            changed = true;
        }
        sliders_[i].slider->setValueText(sliders_[i].print());
    }
    applyStyle();
    // (Mando) arriba/abajo entre los deslizadores y la fila de botones.
    const int count = static_cast<int>(sliders_.size());
    if (input.isPressed(Action::Up)) {
        focus_ = focus_ < 0 ? count - 1 : std::max(0, focus_ - 1);
        changed = true;
    } else if (input.isPressed(Action::Down) && focus_ >= 0) {
        focus_ = focus_ + 1 < count ? focus_ + 1 : -1;
        changed = true;
    }
    for (int i = 0; i < count; ++i) sliders_[static_cast<size_t>(i)].slider->setHighlighted(i == focus_);
    const int clicked = updateMouseButtons(changed);
    if (focus_ < 0 && (input.isPressed(Action::Left) || input.isPressed(Action::Right))) changed = moveSelection(input) || changed;
    if (clicked >= 0) {
        onButton(clicked);
        return true;
    }
    if (input.isPressed(Action::Confirm)) {  // SkaldIO.getPressedMainInteractKey: el botón resaltado ("Default" al abrir)
        onButton(selected_);
        return true;
    }
    if (input.isPressed(Action::Cancel)) {
        onButton(2);
        return true;
    }
    return changed;
}

// ---------------------------------------------------------------------------------------------
// PopUpName

namespace {
constexpr int kMinNameLength = 3, kMaxNameLength = 10;
}

PopUpName::PopUpName(Assets& assets, const GameData& data, Character& character, Hooks hooks)
    : PopUp(assets, data), character_(character), hooks_(std::move(hooks)) {
    caution_ = "Name must be between " + std::to_string(kMinNameLength) + " and " + std::to_string(kMaxNameLength) +
               " characters long and may only contain standard English letters (A-Z).";
    createFrame(90, 175, "TextBoxPopup");
    addStandardTexts("", {"Continue"});
    setMainText("Type a name and press 'Continue'! " + caution_);
    if (hooks_.textInput) hooks_.textInput(true);
}

bool PopUpName::isNameValid() const {
    if (input_.size() < static_cast<size_t>(kMinNameLength) || input_.size() > static_cast<size_t>(kMaxNameLength)) return false;
    for (char c : input_) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    return true;
}

void PopUpName::tryConfirm() {
    if (isNameValid()) {
        character_.setName(input_);
        if (hooks_.textInput) hooks_.textInput(false);
        setHandled();
    } else {
        if (hooks_.popUpOK) hooks_.popUpOK(caution_);
        // (Añadido) En la Vita, el teclado se vuelve a abrir para escribirlo de nuevo, pero cuando se cierre el
        // aviso: si se abriera ya, lo escrito le llegaría al aviso, que es la ventana de encima.
        reopenKeyboard_ = true;
    }
}

void PopUpName::onButton(int index) {
    if (index == 0) tryConfirm();
}

bool PopUpName::handle(const InputState& input) {
    if (handled()) return false;
    if (reopenKeyboard_) {
        reopenKeyboard_ = false;
        if (hooks_.textInput) hooks_.textInput(true);
    }
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    const std::string before = textSnapshot();
    if (--blink_ <= 0) {
        blink_ = 30;
        cursorVisible_ = !cursorVisible_;
    }
    // Lo escrito, antes que la confirmación: el teclado en pantalla de la Vita entrega el texto y su Intro en el
    // mismo tick. Con ese teclado, lo escrito es el nombre entero (se abre vacío), así que sustituye al anterior.
    if (input.text == "\b") {
        if (!input_.empty()) input_.pop_back();
    } else if (!input.text.empty()) {
        std::string typed;
        for (char c : input.text) {
            if (c != '\b') typed += c;
        }
        if (hooks_.screenKeyboard) input_ = typed;
        else if (static_cast<int>(input_.size()) < kMaxNameLength) input_ += typed;
    }
    setTertiaryText("            Name: " + input_ + (cursorVisible_ ? "_" : ""));
    // getPressedEnterKey: Intro o ✕ (la barra espaciadora no: se está escribiendo).
    const bool enter = input.isPressed(Action::Confirm) && input.text.find(' ') == std::string::npos;
    if (enter || clicked == 0) tryConfirm();
    return changed || handled() || textSnapshot() != before;  // (el cursor parpadea cada 30 ticks)
}

// ---------------------------------------------------------------------------------------------
// PopUpLock (PopUpUITestLockPick)

PopUpLock::PopUpLock(Assets& assets, const GameData& data, Random& random, Hooks hooks)
    : PopUp(assets, data), hooks_(std::move(hooks)), dice_(assets, random, data.isDeluxeEdition()) {
    createFrame(90, 175, "TextBoxPopupTest");
    const Font& tiny = data_.font("FON_TinyFont");
    main_ = addText(hooks_.description ? hooks_.description() : "", color("COL_White", kWhite), tiny, true);
    main_->padding.bottom = 6;
    // addHealthBar: una barra de 3 px de alto, un tercio del ancho, centrada.
    auto bar = std::make_unique<ui::UICanvasHorizontal>(0, 0, ui_->baseWidth(), 3);
    bar->padding.left = bar->width() / 3;
    bar->padding.bottom = 5;
    bar->padding.top = 2;
    healthImage_ = Image(bar->width() / 3, 3);
    healthBar_ = ui_->addNew(std::move(bar));
    secondary_ = addText("", color("COL_White", kWhite), tiny, false);
    tertiary_ = addText("", color("COL_GrayLight", Color32{178, 178, 178, 255}), tiny, false);
    addButtons({"1) Pick", "2) Force", "3) Leave"});
    ui_->add(dice_.build(ui_->x() + ui_->padding.left + 2, ui_->y() - ui_->height() + 19, ui_->baseWidth()));
    setTertiaryText("Pick or force the lock until its HP reaches zero." + (hooks_.lockpickCount ? hooks_.lockpickCount() : ""));
    drawHealth();
    ui_->alignElements();
}

void PopUpLock::drawHealth() {
    // adjustHealthBar: fondo negro y TextureTools.drawSingleStatusBar(0, 1) en verde, con el último píxel amarillo.
    const std::pair<int, int> health = hooks_.health ? hooks_.health() : std::make_pair(0, 0);
    if (health == shownHealth_) return;
    shownHealth_ = health;
    healthImage_.clear(color("COL_Black", kBlack));
    const int width = healthImage_.width();
    const float fraction = health.second == 0 ? 1.0f : static_cast<float>(health.first) / static_cast<float>(health.second);
    const Color32 green = color("COL_Green", Color32{86, 172, 77, 255});
    float end = static_cast<float>(width) * fraction;
    int i = 1;
    if (fraction == 0.0f) end = static_cast<float>(i + 1);
    for (; static_cast<float>(i) < end && i < width; ++i) healthImage_.at(i, 1) = green;
    if (i - 1 >= 0 && i - 1 < width) healthImage_.at(i - 1, 1) = color("COL_Yellow", Color32{237, 241, 113, 255});
    healthBar_->foregroundTexture = &healthImage_;
}

void PopUpLock::run(AttributeTest test) {
    test_ = std::move(test);
    hasTest_ = true;
    loadString_.clear();  // resetLoadString
    loadTicks_ = 0;
    dice_.roll(test_);
}

void PopUpLock::onButton(int index) {
    if (index == 0 && hooks_.pick) run(hooks_.pick());
    else if (index == 1 && hooks_.force) run(hooks_.force());
    else if (index == 2) setHandled();
}

bool PopUpLock::handle(const InputState& input) {
    if (handled()) return false;
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    changed = moveSelection(input) || changed;
    const auto look0 = dice_.look(0), look1 = dice_.look(1);
    const std::string before = textSnapshot();
    dice_.update();
    if (dice_.rolling()) {
        if (loadTicks_ == 0) loadString_ += "*";  // getLoadString
        loadTicks_ = (loadTicks_ + 1) % 15;
        setTertiaryText(loadString_);
    } else {
        if (hooks_.description) setMainText(hooks_.description());
        if (hooks_.lockDescription) setSecondaryText(hooks_.lockDescription());
        const auto health = shownHealth_;
        drawHealth();
        changed = changed || health != shownHealth_;
        if (hasTest_) setTertiaryText(test_.text + (hooks_.lockpickCount ? hooks_.lockpickCount() : ""));
        if (hooks_.locked && !hooks_.locked()) {
            setHandled();  // ya abierta: se cierra
            return true;
        }
        if (clicked >= 0) onButton(clicked);
        else if (input.isPressed(Action::Confirm)) onButton(selected_);
        else if (input.isPressed(Action::Cancel)) setHandled();
        if (handled()) return true;
    }
    changed = changed || look0 != dice_.look(0) || look1 != dice_.look(1);
    return changed || textSnapshot() != before;
}

// ---------------------------------------------------------------------------------------------
// PopUpRest (PopUpUIResting)

PopUpRest::PopUpRest(Assets& assets, const GameData& data, const std::string& imagePath, std::vector<std::string> summary,
                     std::function<void()> done)
    : PopUp(assets, data), summary_(std::move(summary)), done_(std::move(done)) {
    createFrame(45, 226, "TextBoxPopUpRest");
    if (!imagePath.empty()) {  // setSecondaryDescription: la imagen centrada
        auto row = std::make_unique<ui::UICanvasHorizontal>(0, 0, ui_->baseWidth(), 0);
        row->stretchVertical = true;
        row->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        row->add(std::make_unique<ui::UIImage>(assets_.image("images/sceneimages/" + imagePath)));
        ui_->add(std::move(row));
    }
    // setTertiaryDescription: gris claro, centrado arriba, 8 px por encima.
    tertiary_ = addText("", color("COL_GrayLight", Color32{178, 178, 178, 255}), data_.font("FON_TinyFont"), false);
    tertiary_->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    tertiary_->padding.top = 8;
    ui_->alignElements();
}

bool PopUpRest::handle(const InputState& input) {
    (void)input;
    if (handled()) return false;
    const std::string before = textSnapshot();
    // CountDownClock.tick (en bucle): al llegar a cero pasa a la siguiente línea; al acabarlas, se cierra.
    bool zero = false;
    if (clock_ <= 0) clock_ = 75;
    else if (--clock_ <= 0) zero = true;
    if (zero && ++seconds_ == static_cast<int>(summary_.size())) {
        setHandled();
        if (done_) done_();
        return true;
    }
    if (seconds_ < static_cast<int>(summary_.size())) setTertiaryText(summary_[static_cast<size_t>(seconds_)]);
    return textSnapshot() != before;
}

// ---------------------------------------------------------------------------------------------
// PopUpCreateSave / PopUpSaveRename

PopUpSaveName::PopUpSaveName(Assets& assets, const GameData& data, const std::string& name, bool rename, Hooks hooks)
    : PopUp(assets, data), hooks_(std::move(hooks)), rename_(rename), input_(name), eraseAll_(!rename) {
    caution_ = "\n\nName must be between 3 and 60 characters long and must be a valid file-name.";
    createFrame(90, 175, "TextBoxPopup");
    if (rename_) addStandardTexts("", {"OK"});
    else addStandardTexts("", {"Save", "Cancel"});
    setMainText((rename_ ? "Type a name and press 'OK'! " : "Type a name and press 'Save'! ") + caution_);
    if (hooks_.textInput) hooks_.textInput(true);
}

bool PopUpSaveName::isNameValid() const {
    if (input_.size() > 60 || input_.size() < 3) return false;
    return !hooks_.validName || hooks_.validName(input_);
}

void PopUpSaveName::close() {
    if (hooks_.textInput) hooks_.textInput(false);
    setHandled();
}

void PopUpSaveName::tryConfirm() {
    if (isNameValid()) {
        close();
        if (hooks_.done) hooks_.done(input_);
    } else {
        if (hooks_.popUpOK) hooks_.popUpOK(caution_);
        reopenKeyboard_ = true;
    }
}

void PopUpSaveName::onButton(int index) {
    if (index == 0) tryConfirm();
    else close();
}

bool PopUpSaveName::handle(const InputState& input) {
    if (handled()) return false;
    if (reopenKeyboard_) {
        reopenKeyboard_ = false;
        if (hooks_.textInput) hooks_.textInput(true);
    }
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    const std::string before = textSnapshot();
    if (--blink_ <= 0) {
        blink_ = 30;
        cursorVisible_ = !cursorVisible_;
    }
    // Lo escrito antes que la confirmación (el teclado de la Vita entrega el texto y su Intro a la vez; con él,
    // lo escrito es el nombre entero).
    if (input.text == "\b") {
        if (!input_.empty()) {
            if (eraseAll_) input_.clear();
            else input_.pop_back();
            eraseAll_ = false;
        }
    } else if (!input.text.empty()) {
        std::string typed;
        for (char c : input.text) {
            if (c != '\b') typed += c;
        }
        if (hooks_.screenKeyboard) input_ = typed;
        else if (input_.size() < 60) input_ += typed;
        if (input_.size() > 60) input_.resize(60);
    }
    setTertiaryText(std::string("<color=#75CEC8>") + input_ + (cursorVisible_ ? "_" : "") + "</color>");
    const bool enter = input.isPressed(Action::Confirm) && input.text.find(' ') == std::string::npos;
    if (enter || clicked == 0) {
        tryConfirm();
    } else if ((input.isPressed(Action::Cancel) && !rename_ && input.text.find('\b') == std::string::npos) || clicked == 1) {
        // (en el PC el borrado también es Cancel: aquí solo borra)
        close();
    }
    return changed || handled() || textSnapshot() != before;
}

// ---------------------------------------------------------------------------------------------
// PopUpLevelUp (PopupUILevelUp)

PopUpLevelUp::PopUpLevelUp(Assets& assets, const GameData& data, Character& character) : PopUp(assets, data) {
    const std::string description = character.levelUp();
    createFrame(90, 210, "TextBoxPopupLevelUp");
    ui_->padding = ui::Padding{15, 12, 10, 12};
    // setMainDescription: letra mediana amarilla, centrada y sin margen arriba.
    main_ = addText("", color("COL_Yellow", Color32{237, 241, 113, 255}), data_.font("FON_MediumFont"), true);
    main_->padding.top = 0;
    // setSecondaryDescription: letra pequeña blanca y centrada (sin el fondo de las otras ventanas).
    secondary_ = addText(description, color("COL_White", kWhite), data_.font("FON_TinyFont"), true);
    tertiary_ = addText("", color("COL_GrayLight", Color32{178, 178, 178, 255}), data_.font("FON_TinyFont"), false);
    addButtons({"Continue"});
    ui_->alignElements();
    setMainText(character.name() + " reaches Level " + std::to_string(character.level()));
    confirmClosesDirectly_ = true;  // es un PopUpOK
}

void PopUpLevelUp::onButton(int index) {
    (void)index;
    setHandled();
}

// ---------------------------------------------------------------------------------------------
// PopUpSpellSelector (PopUpUISpellSelector)

PopUpSpellSelector::PopUpSpellSelector(Assets& assets, const GameData& data, Character& character, const std::string& school,
                                       int tier, int number, bool controller, Hooks hooks)
    : PopUp(assets, data), character_(character), school_(school), tier_(tier), number_(number), controller_(controller),
      hooks_(std::move(hooks)) {}

std::vector<const AbilityDef*> PopUpSpellSelector::legalSpells() const {
    // getLegalSpells: los de la escuela que aún no conoce, por niveles (1-4).
    std::vector<const AbilityDef*> byTier[4];
    for (const AbilityDef* spell : data_.allSpells()) {
        if (std::find(spell->school.begin(), spell->school.end(), school_) == spell->school.end()) continue;
        if (character_.hasSpell(spell->id)) continue;
        if (spell->tier >= 1 && spell->tier <= 4) byTier[spell->tier - 1].push_back(spell);
    }
    std::vector<const AbilityDef*> list;
    for (auto& tier : byTier) list.insert(list.end(), tier.begin(), tier.end());
    return list;
}

std::vector<Image> PopUpSpellSelector::icons(const std::vector<const AbilityDef*>& spells) const {
    // createButtonDataList: candado si no puede usarlo o es de más nivel; marca si está elegido.
    std::vector<Image> list;
    const Image* locked = assets_.image("images/guiicons/abilityicons/abilitylocked");
    const Image* mark = assets_.image("images/guiicons/combatmenubuttons/selectedspell");
    for (const AbilityDef* spell : spells) {
        Image icon;
        if (spell->tier > tier_ || !abilities::canUse(data_, character_, *spell).success) {
            icon = locked ? *locked : Image(16, 16);
        } else {
            icon = abilities::gridIcon(assets_, data_, *spell);
        }
        if (spell->tier <= tier_ && std::find(selected_.begin(), selected_.end(), spell->id) != selected_.end() && mark) {
            mark->drawOnto(icon, 0, 0);
        }
        list.push_back(std::move(icon));
    }
    return list;
}

void PopUpSpellSelector::initialize() {
    const std::vector<const AbilityDef*> spells = legalSpells();
    if (number_ > static_cast<int>(spells.size())) number_ = static_cast<int>(spells.size());
    createFrame(90, 175, "TextBoxPopup");
    ui_->alignments.horizontal = ui::HAlign::Center;
    ui_->padding.top = 12;
    // setMainDescription: una línea fija de 16 px, centrada.
    auto main = std::make_unique<ui::UITextBlock>(assets_, 0, 0, ui_->baseWidth() - 2, 16, color("COL_White", kWhite),
                                                  data_.font("FON_TinyFont"));
    main->stretchVertical = false;
    main->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    main->foregroundColors.shadowMain = color("COL_Black", kBlack);
    main->padding = ui::Padding{3, 0, 3, 3};
    main_ = ui_->addNew(std::move(main));
    auto grid = std::make_unique<AbilityGrid>(assets_, 10, AbilityGrid::Style::NewSpells);
    grid->setButtons(icons(spells));
    grid->padding.left = 1;
    grid->padding.top = 4;
    grid_ = ui_->addNew(std::move(grid));
    tertiary_ = addText("...", color("COL_GrayLight", Color32{178, 178, 178, 255}), data_.font("FON_TinyFont"), false);
    addButtons({"Confirm"});
    ui_->alignElements();
    updateText();
}

void PopUpSpellSelector::updateText() {
    const int left = number_ - static_cast<int>(selected_.size());
    const std::string school = describe::attributeName(data_, school_);
    if (number_ == 0) {
        setMainText(std::string(tags::kGreenLight) + "There are no more spells left to select for this tier." + tags::kClose);
    } else if (left == 0) {
        setMainText(std::string(tags::kGreenLight) + "You have selected the required spells and can proceed!" + tags::kClose);
    } else if (left == 1) {
        setMainText("Pick 1 new " + school + " " + std::to_string(tier_) + " spell to learn.");
    } else {
        setMainText("Pick " + std::to_string(left) + " new " + school + " " + std::to_string(tier_) + " spells to learn.");
    }
}

void PopUpSpellSelector::select(const AbilityDef& spell) {
    if (spell.tier > tier_) {
        hooks_.popUpOK("This spell has too high Tier (" + std::to_string(spell.tier) + ") for you to learn it yet.");
        return;
    }
    auto it = std::find(selected_.begin(), selected_.end(), spell.id);
    if (it != selected_.end()) selected_.erase(it);
    else if (static_cast<int>(selected_.size()) < number_) selected_.push_back(spell.id);
}

void PopUpSpellSelector::confirm() {
    if (static_cast<int>(selected_.size()) == number_) {
        for (const std::string& id : selected_) character_.addSpell(id);
        setHandled();
    } else if (number_ == 1) {
        hooks_.popUpOK("You must select 1 spell before proceeding!\n\nLeft-click to select spells\nRight-click to examine them.");
    } else {
        hooks_.popUpOK("You must select " + std::to_string(number_) +
                       " spells before proceeding!\n\nLeft-click to select spells\nRight-click to examine them.");
    }
}

void PopUpSpellSelector::onButton(int index) {
    if (index == 0) confirm();
}

std::vector<ui::UIElement*> PopUpSpellSelector::buttonElements() const {
    std::vector<ui::UIElement*> list;
    if (!buttons_) return list;
    for (const auto& e : buttons_->elements()) {
        if (e->useableAsScrollableElement()) list.push_back(e.get());
    }
    return list;
}

void PopUpSpellSelector::navigate(int dRow, int dColumn) {
    std::vector<ui::UIElement*> cells;
    grid_->collectScrollable(cells);
    const std::vector<ui::UIElement*> buttons = buttonElements();
    const int columns = grid_->columns();
    const int count = static_cast<int>(cells.size());
    if (dRow < 0) {  // setMouseToClosestButtonAbove
        if (inGrid_ ? gridSelection_.index() >= columns : buttonSelection_.canMoveTowardsEnd(buttons)) {
            if (inGrid_) gridSelection_.setIndex(gridSelection_.index() - columns);
            else buttonSelection_.decrement(buttons);
        } else {
            inGrid_ = true;
        }
    } else if (dRow > 0) {  // setMouseToClosestButtonBelow
        if (inGrid_ ? gridSelection_.index() + count % columns < count : buttonSelection_.canMoveTowardsStart()) {
            if (inGrid_) gridSelection_.setIndex(gridSelection_.index() + columns);
            else buttonSelection_.increment(buttons);
        } else {
            inGrid_ = false;
        }
    } else if (dColumn != 0) {  // controllerScrollSideways*: siempre en la rejilla
        inGrid_ = true;
        if (dColumn > 0) gridSelection_.increment(cells);
        else gridSelection_.decrement(cells);
    }
    // setMouseToSelectedButton: el cursor a (x + 8, y - 8) del elegido.
    ui::UIElement* target = inGrid_ ? gridSelection_.current(cells) : buttonSelection_.current(buttons);
    if (target && hooks_.warpPointer) hooks_.warpPointer(target->x() + 8, target->y() - 8);
}

bool PopUpSpellSelector::handle(const InputState& input) {
    if (!ui_) initialize();
    if (handled()) return false;
    // updateControllerScrolling
    if (controller_) {
        if (input.isPressed(Action::Up)) navigate(-1, 0);
        else if (input.isPressed(Action::Down)) navigate(1, 0);
        else if (input.isPressed(Action::Left)) navigate(0, -1);
        else if (input.isPressed(Action::Right)) navigate(0, 1);
    }
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    const std::vector<const AbilityDef*> spells = legalSpells();
    grid_->update();
    const int hover = grid_->hoverIndex(), right = grid_->rightClickIndex(), left = grid_->leftClickIndex();
    if (hover >= 0 && hover < static_cast<int>(spells.size())) setTertiaryText(abilities::name(*spells[static_cast<size_t>(hover)]));
    if (right >= 0 && right < static_cast<int>(spells.size()) && hooks_.examine) {
        hooks_.examine(abilities::fullDescriptionAndHeader(data_, *spells[static_cast<size_t>(right)]));
    }
    if (left >= 0 && left < static_cast<int>(spells.size())) {
        select(*spells[static_cast<size_t>(left)]);
        grid_->updateTextures(icons(spells));  // updateMainGridImage
    }
    updateText();
    if (input.isPressed(Action::Confirm) || clicked == 0) confirm();
    // Lo que se ve: resaltados, iconos, textos.
    const uint64_t signature = ui::visualSignature(*ui_) ^ grid_->version() * 0x9E3779B97F4A7C15ull;
    if (signature != shownSignature_) {
        shownSignature_ = signature;
        changed = true;
    }
    return changed || handled();
}

// ---------------------------------------------------------------------------------------------
// PopUpLoot (PopUpUISystemInventory)

PopUpLoot::PopUpLoot(Assets& assets, const GameData& data, Inventory& inventory, const std::string& propName,
                     const Character* character, Actions actions)
    : PopUp(assets, data), inventory_(inventory), character_(character), actions_(std::move(actions)) {
    inventory_.checkIntegrity();
    createFrame(90, 175, "TextBoxPopupLoot");
    ui_->padding.top = 15;
    const Font& tiny = data_.font("FON_TinyFont");
    main_ = addText(inventory_.name(), color("COL_White", kWhite), tiny, true);
    // UIGridInventory(10, 2) con los recuadros grises, margen izquierdo 1 y superior 5.
    auto grid = std::make_unique<ui::UICanvasVertical>();
    grid->stretchHorizontal = grid->stretchVertical = true;
    grid->padding.left = 1;
    grid->padding.top = 5;
    const Image* box = assets_.image("images/guiicons/inventoryui/menubarboxgray");
    const int cellW = box ? box->width() - 1 : 19, cellH = box ? box->height() - 1 : 19;
    cellImages_.resize(20);
    for (int row = 0; row < 2; ++row) {
        auto line = std::make_unique<ui::UICanvasHorizontal>();
        line->stretchHorizontal = line->stretchVertical = true;
        for (int col = 0; col < 10; ++col) {
            auto cell = std::make_unique<ui::UIElement>(0, 0, cellW, cellH);
            cells_.push_back(cell.get());
            line->add(std::move(cell));
        }
        grid->add(std::move(line));
    }
    ui_->add(std::move(grid));
    tertiary_ = addText("...", color("COL_GrayLight", Color32{178, 178, 178, 255}), tiny, false);
    addButtons({"1) Loot", "2) Inv.", "3) Leave"});
    if (!propName.empty()) main_->setContent(propName);  // setMainTextContent(prop.getName())
    refreshGrid();
    ui_->alignElements();
}

bool PopUpLoot::refreshGrid() {
    // UIGridLists.update(inventory, personaje): los objetos en orden, el actual con su contorno.
    std::vector<std::pair<const Item*, int>> now;
    for (const auto& item : inventory_.items()) now.emplace_back(item.get(), item->count());
    const Item* current = inventory_.current();
    std::vector<int> cellStates;
    for (ui::UIElement* cell : cells_) cellStates.push_back((cell->isHover() ? 1 : 0) | (cell->getLeftDown() || cell->getRightDown() ? 2 : 0));
    if (now == shown_ && current == shownCurrent_ && cellStates == shownCells_ && !shown_.empty()) return false;
    shown_ = now;
    shownCurrent_ = current;
    shownCells_ = cellStates;
    GridCellStyle style{"images/guiicons/inventoryui/menubarboxgray", "images/guiicons/inventoryui/menubarboxhovergray",
                        "images/guiicons/inventoryui/menubarboxrightclickgray"};
    for (size_t i = 0; i < cells_.size(); ++i) {
        const Item* item = i < now.size() ? now[i].first : nullptr;
        // (la comprobación de "se puede equipar" usa al protagonista, como el original)
        const bool illegal = item && character_ && !character_->isItemLegalToEquip(*item, false).success;
        cellImages_[i] = itemGridCell(assets_, data_, style, item, item && item == current, illegal, (cellStates[i] & 1) != 0,
                                      (cellStates[i] & 2) != 0);
        cells_[i]->backgroundTexture = &cellImages_[i];
    }
    setTertiaryText(inventory_.currentItemNameAndAmount());
    return true;
}

bool PopUpLoot::handle(const InputState& input) {
    if (handled()) return false;
    // PopUpLoot.handle: el ratón sobre una casilla la hace el objeto actual; un clic coge ese montón y
    // el derecho mostraría su ficha (las fichas emergentes, "tooltips", llegarán con los menús).
    bool hoverChanged = false;
    if (ui::mouse().x >= 0) {
        for (size_t i = 0; i < cells_.size(); ++i) {
            ui::UIElement* cell = cells_[i];
            const bool wasHover = cell->isHover();
            cell->updateMouseInteraction();
            if (cell->isHover() != wasHover) hoverChanged = true;
            if (!cell->isHover()) continue;
            if (static_cast<int>(i) < inventory_.size()) inventory_.selectByIndex(static_cast<int>(i));
            if (cell->getLeftUp() && static_cast<int>(i) < inventory_.size()) {
                if (actions_.take) actions_.take(inventory_.removeCurrentItemStack());
                if (inventory_.empty()) {
                    setHandled();
                    return true;
                }
            }
        }
    }
    bool changed = refreshGrid() || hoverChanged;
    if (input.isPressed(Action::Cancel)) {
        onButton(2);
        return true;
    }
    return PopUp::handle(input) || changed;
}

void PopUpLoot::onButton(int index) {
    if (index == 0) {
        if (!inventory_.empty() && actions_.lootAll) actions_.lootAll();
        setHandled();
    } else if (index == 1) {
        if (actions_.openContainer) actions_.openContainer(inventory_);
        setHandled();
    } else {
        setHandled();
    }
}

// ---------------------------------------------------------------------------------------------
// PopUpTutorial

PopUpTutorial::PopUpTutorial(Assets& assets, const GameData& data, const TutorialData& tutorial, bool controller,
                             std::function<void(const std::string&)> next, std::function<void()> disable)
    : PopUp(assets, data), nextTutorial_(tutorial.nextTutorial), next_(std::move(next)), disable_(std::move(disable)) {
    createFrame(45, 254, "TextBoxPopUpTutorial");
    // Título: MediumFont en el color de cabecera (cian), centrado.
    auto header = std::make_unique<ui::UITextBlock>(assets_, 0, 0, ui_->baseWidth(), 15, color("COL_Cyan", Color32{117, 206, 200, 255}),
                                                    data_.font("FON_MediumFont"));
    header->alignments.horizontal = ui::HAlign::Center;
    header->foregroundColors.shadowMain = color("COL_Black", kBlack);
    header->padding.top = 4;
    header->setContent(tutorial.title);
    ui_->add(std::move(header));
    // Texto principal sin color propio (la hoja de la fuente ya tiene el suyo), centrado.
    const bool mainForPad = controller && !tutorial.descriptionController.empty();
    addText(mainForPad ? tutorial.descriptionController : tutorial.description, kTransparent, textstyle::descriptionFont(data_), true);
    if (!tutorial.imagePath.empty()) {
        auto row = std::make_unique<ui::UICanvasHorizontal>(0, 0, ui_->baseWidth(), 0);
        row->stretchVertical = true;
        row->alignments.horizontal = ui::HAlign::Center;
        row->add(std::make_unique<ui::UIImage>(assets_.image("images/tutorials/" + tutorial.imagePath)));
        ui_->add(std::move(row));
    }
    const bool secondaryForPad = controller && !tutorial.secondaryDescriptionController.empty();
    addText(secondaryForPad ? tutorial.secondaryDescriptionController : tutorial.secondaryDescription, color("COL_White", kWhite),
            data_.font("FON_TinyFont"), true);
    addButtons({"Continue", "Skip", "Disable"});
    ui_->alignElements();
}

void PopUpTutorial::onButton(int index) {
    setHandled();
    if (index == 0 && !nextTutorial_.empty() && next_) next_(nextTutorial_);
    else if (index == 2 && disable_) disable_();
}

// ---------------------------------------------------------------------------------------------
// Pruebas de atributo (SkaldTestGreaterThan, SkaldTestRandomVsStatic, DicePoolStandard)

namespace {
constexpr const char* kWhiteTag = "<color=#ffffff>";  // ATTRIBUTE_VALUE_TAG
constexpr const char* kGreenTag = "<color=#A9FF9F>";  // GREEN_LIGHT_TAG
constexpr const char* kRedTag = "<color=#BB776D>";    // RED_LIGHT_TAG
constexpr const char* kYellowTag = "<color=#EDF171>";
constexpr const char* kCyanTag = "<color=#75CEC8>";
constexpr const char* kGrayTag = "<color=#B2B2B2>";   // ATTRIBUTE_NAME_TAG

std::string upperText(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    }
    return s;
}
}  // namespace

AttributeTest testStatic(const std::string& attributeName, int value, int difficulty) {
    // SkaldTestGreaterThan con getCurrentAttributeValueStatic (= valor + 7).
    AttributeTest t;
    const int ability = value + 7;
    t.success = ability >= difficulty;
    t.degree = ability - difficulty;
    if (t.success && t.degree <= 0) t.degree = 1;
    const std::string text = attributeName + " (" + kWhiteTag + std::to_string(ability - 7) + "</color>) + Static Bonus (" +
                             kWhiteTag + "7</color>) = " + kWhiteTag + std::to_string(ability) + "</color>";
    t.text = std::string(t.success ? kGreenTag + std::string("SUCCESS</color>") : kRedTag + std::string("FAILURE</color>")) +
             ": " + text + (t.success ? " beats" : " does not beat") + " Difficulty (" + kWhiteTag + std::to_string(difficulty) +
             "</color>)" + (t.success ? "" : "!");
    return t;
}

AttributeTest testRandom(const std::string& attributeName, int value, int difficulty, int rerolls, Random& random) {
    // DicePoolBase.roll: 2 dados + |repeticiones|; con repeticiones positivas se quitan los más bajos.
    std::vector<int> dice;
    const int extra = rerolls < 0 ? -rerolls : rerolls;
    for (int i = 0; i < 2 + extra; ++i) dice.push_back(random.range(1, 7));
    for (int i = 0; i < extra; ++i) {
        size_t pick = 0;
        for (size_t k = 1; k < dice.size(); ++k) {
            if (rerolls > 0 ? dice[k] < dice[pick] : dice[k] > dice[pick]) pick = k;
        }
        dice.erase(dice.begin() + static_cast<long>(pick));
    }
    int sum = 0;
    for (int d : dice) sum += d;
    AttributeTest t;
    t.dice = dice;
    const int roll = sum + value;
    t.success = roll >= difficulty;
    t.degree = roll - difficulty;
    if (t.success && t.degree <= 0) t.degree = 1;
    // SkaldTestRandomBase.getReturnString
    const std::string rollText = "(" + std::to_string(value) + ") + 2d6 (" + std::to_string(sum) + ") = " + kWhiteTag +
                                 std::to_string(roll) + "</color>";
    t.text = std::string(t.success ? kGreenTag + std::string("SUCCESS</color>") : kRedTag + std::string("FAILURE</color>")) +
             ": " + attributeName + " " + rollText + (t.success ? " beats" : " does not beat") + " Difficulty " + kWhiteTag +
             std::to_string(difficulty) + "</color>";
    return t;
}

// ---------------------------------------------------------------------------------------------
// PopUpSceneTestStatic

PopUpSceneTestStatic::PopUpSceneTestStatic(Assets& assets, const GameData& data, const TestSubject& subject,
                                           const std::string& attributeName, int difficulty, std::function<void(bool)> done)
    : PopUp(assets, data), done_(std::move(done)) {
    createFrame(90, 175, "TextBoxPopup");
    addStandardTexts("", {"Continue"});
    test_ = testStatic(attributeName, subject.attributeValue, difficulty);
    const std::string name = upperText(attributeName);
    setSecondaryText("A " + name + " score of " + std::to_string(difficulty - 7) + " or higher is required to succeed.");
    setMainText(std::string(kYellowTag) + "STATIC TEST</color>");
    if (test_.success) {
        setTertiaryText(std::string(kGreenTag) + "SUCCESS:</color> " + subject.name + " has a " + name + " score of " +
                        std::to_string(subject.attributeValue));
    } else {
        setTertiaryText(std::string(kRedTag) + "FAILURE:</color> " + subject.name + " only has a " + name + " score of " +
                        std::to_string(subject.attributeValue));
    }
}

bool PopUpSceneTestStatic::handle(const InputState& input) {
    if (handled()) return false;
    const bool changed = moveSelection(input);
    if (input.isPressed(Action::Confirm)) {
        onButton(0);
        return true;
    }
    return changed;
}

void PopUpSceneTestStatic::onButton(int index) {
    (void)index;
    setHandled();
    if (done_) done_(test_.success);
}

// ---------------------------------------------------------------------------------------------
// PopUpSceneTestRandom

// Un dado de PopUpUITest: se dibuja subido lo que diga su física (PhysicsSystem.getYPos).
class DiceElement : public ui::UIElement {
public:
    int yOffset = 0;
    void draw(Image& target) override {
        if (backgroundTexture) backgroundTexture->drawOnto(target, x(), y() - backgroundTexture->height() + yOffset);
    }
};

DiceRoller::DiceRoller(Assets& assets, Random& random, bool deluxe)
    : assets_(assets), random_(random), diceSheet_(settings().gameplay.dicePath(deluxe)) {}

std::unique_ptr<ui::UICanvasHorizontal> DiceRoller::build(int x, int y, int width) {
    auto roller = std::make_unique<ui::UICanvasHorizontal>(x, y, width, 20);
    roller->fixedPosition = true;
    roller->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    for (Dice& d : dice_) {
        auto element = std::make_unique<DiceElement>();
        element->stretchHorizontal = true;
        element->padding.left = 1;
        element->padding.right = 1;
        d.element = roller->addNew(std::move(element));
        d.frameTick = random_.range(0, 4);  // randomStartingFrame
        setTexture(d);
    }
    roller->alignElements();
    return roller;
}

void DiceRoller::setTexture(Dice& d) {
    // Dice.setTexture: mientras rueda, fotogramas 6-8 (y una cara al azar en el 9); después, la cara final,
    // alternando con la hoja "Flashing" si se superó la prueba.
    int face = d.target - 1;
    std::string sheet = diceSheet_;  // GamePlaySettings.getDicePath
    if (d.rollTicks > 0) {
        static const int kRollFrames[4] = {6, 7, 8, 9};
        face = kRollFrames[(d.frameTick * 16 / 60) % 4];
        if (face == 9) face = random_.range(0, 6);
    } else if (d.flashTicks > 0 && ((d.frameTick * 8 / 60) % 2) == 0) {
        sheet += "flashing";
    }
    d.element->backgroundTexture = assets_.subImage(sheet, face, 4);
}

void DiceRoller::update() {
    for (Dice& d : dice_) {
        if (d.rollTicks > 0) --d.rollTicks;
        else if (d.flashTicks > 0) --d.flashTicks;
        ++d.frameTick;
        // PhysicsSystem: gravedad 0,2 y rebote del 60 %.
        d.speed -= 0.2f;
        d.y += d.speed;
        if (d.y <= 0.0f) {
            d.y = 0.0f;
            const float s = d.speed < 0 ? -d.speed : d.speed;
            d.speed = s >= 0.01f ? s * 0.6f : 0.0f;
        }
        d.element->yOffset = static_cast<int>(std::nearbyint(d.y));
        setTexture(d);
    }
}

void DiceRoller::roll(const AttributeTest& test) {
    // DiceRoller.roll: solo si la prueba tiene al menos dos dados (las que fallan solas no los tiran).
    if (test.dice.size() < 2) return;
    for (size_t i = 0; i < 2; ++i) {
        dice_[i].target = test.dice[i];
        dice_[i].rollTicks = random_.range(45, 60);
        dice_[i].speed = random_.rangeFloat(3.0f, 5.0f);
        dice_[i].flashTicks = test.success ? 45 : 0;
        audio::playSound("Dice3");  // Dice.roll (uno por dado)
    }
}

std::pair<const void*, int> DiceRoller::look(int index) const {
    const Dice& d = dice_[index];
    return {d.element->backgroundTexture, d.element->yOffset};
}

PopUpSceneTestRandom::PopUpSceneTestRandom(Assets& assets, const GameData& data, const TestSubject& subject,
                                           const std::string& attributeName, int difficulty, int rerolls, Random& random,
                                           std::function<void(bool)> done)
    : PopUpSceneTestRandom(assets, data, subject, attributeName, difficulty, rerolls, random, std::move(done), Options{}) {}

PopUpSceneTestRandom::PopUpSceneTestRandom(Assets& assets, const GameData& data, const TestSubject& subject,
                                           const std::string& attributeName, int difficulty, int rerolls, Random& random,
                                           std::function<void(bool)> done, Options options)
    : PopUp(assets, data), subject_(subject), attributeName_(attributeName), difficulty_(difficulty), rerolls_(rerolls),
      random_(random), done_(std::move(done)), options_(std::move(options)), dice_(assets, random, data.isDeluxeEdition()) {
    // PopUpUITest: fondo "TextBoxPopupTest" y dos dados en (x + izquierda + 2, y - alto + 19).
    createFrame(90, 175, "TextBoxPopupTest");
    addStandardTexts(options_.description.empty() ? std::string(kYellowTag) + "DICE ROLL TEST</color>" : options_.description,
                     options_.buttons.empty() ? std::vector<std::string>{"Roll Dice"} : options_.buttons);
    ui_->add(dice_.build(ui_->x() + ui_->padding.left + 2, ui_->y() - ui_->height() + 19, ui_->baseWidth()));
    ui_->alignElements();
}

void PopUpSceneTestRandom::startRoll() {
    // generateTest: tirada y dados (Dice.roll: 45-60 ticks rodando y un salto).
    test_ = testRandom(attributeName_, subject_.attributeValue, difficulty_, rerolls_, random_);
    rolled_ = true;
    loadString_.clear();
    loadTicks_ = 0;
    dice_.roll(test_);
}

bool PopUpSceneTestRandom::handle(const InputState& input) {
    if (handled()) return false;
    bool changed = false;
    const int clicked = updateMouseButtons(changed);
    changed = moveSelection(input) || changed;
    const auto look0 = dice_.look(0), look1 = dice_.look(1);
    const std::string texts = textSnapshot();
    dice_.update();
    // PopUpSingleAttributeTestBase.handle
    const std::string name = upperText(attributeName_);
    setSecondaryText(std::string(kGrayTag) + name + ":</color> " + kWhiteTag + std::to_string(subject_.attributeValue) +
                     " + 2d6</color>\n" + kGrayTag + "DIFFICULTY:</color> " + kWhiteTag + std::to_string(difficulty_) + "</color>");
    if (dice_.rolling()) {
        if (loadTicks_ == 0) loadString_ += "*";  // PopUpTestBase.getLoadString: un asterisco cada 15 ticks
        loadTicks_ = (loadTicks_ + 1) % 15;
        setTertiaryText(loadString_);
        setButtonsText({"..."});
    } else if (rolled_) {
        setTertiaryText(test_.text);
        setButtonsText({"Continue"});
        if (test_.success) setMainText(options_.successText.empty() ? "You bring glory upon thine Ancestors!" : options_.successText);
        else setMainText(options_.failureText.empty() ? "You have been found wanting..." : options_.failureText);
        if (input.isPressed(Action::Confirm) || clicked == 0) onButton(0);
    } else {
        const int need = difficulty_ - subject_.attributeValue;
        std::string text;
        const std::string who = std::string(kCyanTag) + upperText(subject_.name) + "</color>";
        if (need <= 2) {
            text = who + " will automatically " + kWhiteTag + "SUCCEED</color> this skill check due to having high Skill Score versus the Difficulty.";
        } else if (need == 12) {
            text = who + " must roll " + kWhiteTag + std::to_string(need) + "</color> on 2d6 to succeed on this " + kCyanTag + name +
                   "</color> skill check!";
        } else if (need <= 12) {
            text = who + " must roll " + kWhiteTag + std::to_string(need) + "</color> or above on 2d6 to succeed on this " +
                   kCyanTag + name + "</color> skill check!";
        } else {
            text = who + " will automatically " + kWhiteTag + "FAIL</color> this skill check due to having low Skill Score versus the Difficulty.";
        }
        setTertiaryText(text);
        if (options_.extra && clicked == 2) {  // PopUpTestPropRandom: el objeto que ayuda
            setHandled();
            options_.extra();
            return true;
        }
        if (options_.cancelled && (input.isPressed(Action::Cancel) || clicked == 1)) {
            // PopUpStealing.handle: Esc, "2" o el segundo botón salen sin tirar.
            setHandled();
            options_.cancelled();
            return true;
        }
        if (input.isPressed(Action::Confirm) || clicked == 0) {
            changed = true;
            startRoll();
        }
    }
    // Solo hay que redibujar si se ha movido o cambiado algún dado o algún texto.
    changed = changed || look0 != dice_.look(0) || look1 != dice_.look(1);
    return changed || textSnapshot() != texts;
}

void PopUpSceneTestRandom::onButton(int index) {
    (void)index;
    setHandled();
    if (done_) done_(test_.success);
}

// ---------------------------------------------------------------------------------------------
// PopUpQueue (PopUpControl)

void PopUpQueue::add(std::unique_ptr<PopUp> popUp) {
    // PopUpControl.addPopUp quita antes la actual si ya está atendida; aquí se quita al acabar handle() para
    // no destruir una ventana mientras se ejecuta su botón (que puede abrir otra).
    popUps_.push_back(std::move(popUp));
}

void PopUpQueue::popHandled() {
    popUps_.erase(std::remove_if(popUps_.begin(), popUps_.end(), [](const std::unique_ptr<PopUp>& p) { return p->handled(); }),
                  popUps_.end());
}

bool PopUpQueue::handle(const InputState& input) {
    if (popUps_.empty()) return false;
    PopUp* current = popUps_.back().get();
    const size_t before = popUps_.size();
    bool changed = current->handle(input);
    popHandled();
    return changed || popUps_.size() != before;
}

void PopUpQueue::draw(Image& target) {
    if (!popUps_.empty()) popUps_.back()->draw(target);
}

}  // namespace skald
