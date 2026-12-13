#include "game/Gui.h"

#include "game/TextStyle.h"

#include <algorithm>
#include <cctype>

#include "core/Log.h"
#include "core/Profile.h"

namespace skald {

namespace {

Color32 paletteColor(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

constexpr int kPortraitCount = 6;
constexpr int kPortraitSize = 40;  // las hojas de retratos tienen 5 de 40x40 (normal, herido, KO, estado, KO herido)

// TextureTools.drawBar: una barra de estado de 1 px de alto con el último píxel amarillo.
void drawBar(Image& target, int x, int y, Color32 color, Color32 end, float fraction) {
    int i = x + 1;
    float limit = static_cast<float>(x) + static_cast<float>(target.width()) * fraction;
    if (fraction == 0.0f) limit = static_cast<float>(i + 1);
    for (; static_cast<float>(i) < limit; ++i) {
        if (i >= 0 && i < target.width() && y >= 0 && y < target.height()) target.at(i, y) = color;
    }
    if (i - 1 >= 0 && i - 1 < target.width() && y >= 0 && y < target.height()) target.at(i - 1, y) = end;
}

}  // namespace

Gui::Gui(Assets& assets, const GameData& data) : assets_(assets), data_(data) {
    const Color32 black = paletteColor(data_, "COL_Black", kBlack);
    // GUIControl.PrimaryHeaderNormal: MediumHeader(122, 272, 145, 10, sin color, MediumFontBlue), centrado.
    primaryHeader_ = std::make_unique<ui::UITextBlock>(assets_, 122, 272, 145, 10, kTransparent, data_.font("FON_MediumFontBlue"));
    primaryHeader_->alignments.horizontal = ui::HAlign::Center;
    primaryHeader_->foregroundColors.shadowMain = black;
    primaryHeader_->padding.top = 3;

    // GUIControl.SecondaryDescription: UITextBlock(388, 84, 82, 73, GrayLight) con la fuente pequeña técnica.
    secondaryDescription_ = std::make_unique<ui::UITextBlock>(assets_, 388, 84, 82, 73,
                                                              paletteColor(data_, "COL_GrayLight", Color32{178, 178, 178, 255}),
                                                              data_.font("FON_TinyFont"));
    secondaryDescription_->setEnforceHeight();

    // GUIControl.PortraitContainer: dos columnas de tres retratos en (385, 258).
    portraitContainer_ = std::make_unique<ui::UICanvasHorizontal>();
    portraitContainer_->setPosition(385, 258);
    portraitContainer_->stretchHorizontal = true;
    portraitContainer_->stretchVertical = true;
    std::vector<ui::UICanvasVertical*> columns;
    for (int c = 0; c < 2; ++c) {
        auto column = std::make_unique<ui::UICanvasVertical>();
        column->stretchHorizontal = true;
        column->stretchVertical = true;
        column->padding.right = 4;
        columns.push_back(portraitContainer_->addNew(std::move(column)));
    }
    for (ui::UICanvasVertical* column : columns) {
        for (int i = 0; i < 3; ++i) {
            auto portrait = std::make_unique<ui::UIElement>();
            portrait->stretchHorizontal = true;
            portrait->stretchVertical = true;
            portrait->padding.bottom = 6;
            portraitSlots_.push_back(column->add(std::move(portrait)));
        }
    }
    portraitImages_.resize(kPortraitCount);

    // GUIControlOverland.setCombatOrderButtonRow -> UIImageCombatButtonControl(129, 200, 16, n): fila en (129, 19).
    buttonRow_ = std::make_unique<ui::UICanvasHorizontal>(129, 19, 200, 16);

    // UIMainMenuButtonNormal en (383, 9).
    mainMenuButton_ = std::make_unique<ui::UIImage>(assets_.image("images/guiicons/mainmenubutton"));
    mainMenuButton_->setPosition(383, 9);
    mainMenuButton_->foregroundColors.outlineHover = kWhite;
    applyTextStyle();
}

void Gui::setPrimaryHeader(const std::string& text) {
    // GUIControl.setPrimaryHeader ignora los textos vacíos.
    if (text.empty() || text == primaryHeader_->content()) return;
    primaryHeader_->setContent(text);
    topDirty_ = true;
}

void Gui::setSecondaryDescription(const std::string& text) {
    if (text == secondaryDescription_->content()) return;
    secondaryDescription_->setContent(text);
    descDirty_ = true;
}

std::unique_ptr<Image> Gui::makePortrait(const PortraitInfo* info, int slot, bool selected) {
    // PortraitTools.makePortraitList: el retrato sobre "Background2", con sus barras; un hueco vacío es
    // "BackgroundFlipped" en la columna izquierda y "Background" en la derecha.
    const Image* background = assets_.image("images/portraits/background");
    auto out = std::make_unique<Image>(background ? background->width() : 40, background ? background->height() : 51);
    if (!info) {
        const Image* empty = assets_.image(slot < 3 ? "images/portraits/backgroundflipped" : "images/portraits/background");
        if (empty) empty->drawOnto(*out, 0, 0);
        return out;
    }
    const Image* back2 = assets_.image("images/portraits/background2");
    Image work = back2 ? *back2 : Image(40, 49);
    portraitImage(info->portraitPath, info->icon, info->subImage, &info->extraIcons).drawOnto(work, 0, 7);
    // TextureTools.drawStatusBars: vitalidad (verde), heridas (violeta) y sintonía (azul).
    const Color32 yellow = paletteColor(data_, "COL_Yellow", Color32{237, 241, 113, 255});
    drawBar(work, 0, 5, paletteColor(data_, "COL_Green", Color32{86, 172, 77, 255}), yellow, info->vitality);
    drawBar(work, 0, 3, paletteColor(data_, "COL_Violet", Color32{142, 60, 151, 255}), yellow, info->wounds);
    drawBar(work, 0, 1, paletteColor(data_, "COL_Blue", Color32{46, 44, 155, 255}), yellow, info->attunement);
    if (selected) {
        if (const Image* selector = assets_.image("images/portraits/selector")) selector->drawOnto(work, 0, 7);
    }
    // backgroundWorkSpace.applyOverlay(retrato): copia por índice lineal (las filas de abajo).
    const int count = std::min(work.width() * work.height(), out->width() * out->height());
    for (int i = 0; i < count; ++i) {
        if (work.data()[i].a != 0) out->data()[i] = work.data()[i];
    }
    return out;
}

Image Gui::portraitImage(const std::string& portraitPath, const std::string& iconName, int subImage,
                         const std::vector<std::string>* extraIcons) const {
    const std::string path = "images/portraits/" + (portraitPath.empty() ? std::string("Black") : portraitPath);
    const Image* sheet = assets_.image(path);
    if (!sheet) {
        logError("Falta el retrato %s", path.c_str());
        return Image(kPortraitSize, kPortraitSize);
    }
    // TextureTools.loadPortrait(n, …): la subimagen n de 40x40 de la tira (sin separación).
    const int columns = sheet->width() / kPortraitSize;
    if (subImage > columns || subImage < 0) subImage = 0;
    const int h = sheet->height() < kPortraitSize ? sheet->height() : kPortraitSize;
    const int x = subImage * kPortraitSize;
    const int w = std::min(kPortraitSize, sheet->width() - x);
    Image portrait = w > 0 ? sheet->region(x, 0, w, h) : Image(kPortraitSize, kPortraitSize);
    // Character.decoratePortrait: iconos de 8 en 8 desde la esquina, 5 por fila.
    std::vector<std::string> icons;
    if (!iconName.empty()) icons.push_back(iconName);
    if (extraIcons) icons.insert(icons.end(), extraIcons->begin(), extraIcons->end());
    for (size_t i = 0; i < icons.size(); ++i) {
        if (const Image* icon = assets_.image("images/guiicons/portraiticons/" + icons[i])) {
            icon->drawOnto(portrait, static_cast<int>(i % 5) * 8, static_cast<int>(i / 5) * 8);
        }
    }
    return portrait;
}

void Gui::setPortraits(const std::vector<PortraitInfo>& party, int current) {
    for (int i = 0; i < kPortraitCount; ++i) {
        const PortraitInfo* info = i < static_cast<int>(party.size()) ? &party[static_cast<size_t>(i)] : nullptr;
        portraitImages_[static_cast<size_t>(i)] = makePortrait(info, i, info && i == current && party.size() > 1);
        portraitSlots_[static_cast<size_t>(i)]->backgroundTexture = portraitImages_[static_cast<size_t>(i)].get();
    }
    portraitContainer_->alignElements();
    baseDirty_ = true;
}

void Gui::setActionButtons(const std::vector<ActionButton>& list) {
    bool changed = false;
    if (buttons_.size() != list.size()) {  // populateButtons
        changed = true;
        buttonRow_->clearElements();
        buttons_.clear();
        buttons_.resize(list.size());
        for (size_t i = 0; i < list.size(); ++i) {
            auto button = std::make_unique<ui::UIImage>(100, 250, 19, 0);
            button->padding.left = 0;
            button->padding.top = 8;
            button->alignments.horizontal = ui::HAlign::Center;
            button->alignments.vertical = ui::VAlign::Center;
            button->backgroundTexture = assets_.image("images/guiicons/combatmenubuttons/menubarbox");
            button->backgroundTextureHover = assets_.image("images/guiicons/combatmenubuttons/menubarboxhover");
            buttons_[i].element = buttonRow_->addNew(std::move(button));
        }
    }
    for (size_t i = 0; i < list.size(); ++i) {
        ButtonSlot& slot = buttons_[i];
        if (slot.foreground && slot.icon == list[i].icon) continue;
        // UIImageButton.setData: icono en (2,2) y número (1-9) en (2,11) sobre "MenuBarBackground".
        const Image* base = assets_.image("images/guiicons/combatmenubuttons/menubarbackground");
        slot.foreground = std::make_unique<Image>(base ? *base : Image(20, 20));
        if (const Image* icon = assets_.image("images/guiicons/combatmenubuttons/" + list[i].icon)) icon->drawOnto(*slot.foreground, 2, 2);
        if (i < 9) {
            if (const Image* digit = assets_.image("images/guiicons/combatmenubuttons/digits/" + std::to_string(i + 1))) {
                digit->drawOnto(*slot.foreground, 2, 11);
            }
        }
        slot.icon = list[i].icon;
        slot.element->foregroundTexture = slot.foreground.get();
        changed = true;
    }
    if (!changed) return;
    buttonRow_->alignElements();
    baseDirty_ = true;
}

void Gui::updatePortraitMouse(int& left, int& right) {
    left = right = -1;
    for (size_t i = 0; i < portraitSlots_.size(); ++i) {
        ui::UIElement* portrait = portraitSlots_[i];
        portrait->setAllowDoubleClick(false);
        portrait->updateMouseInteraction();
        if (portrait->getLeftUp()) left = static_cast<int>(i);
        if (portrait->getRightUp()) right = static_cast<int>(i);
    }
}

bool Gui::mainMenuButtonPressed() {
    if (!mainMenuVisible_ || !mainMenuButton_ || ui::mouse().x < 0) return false;
    const bool wasHover = mainMenuButton_->isHover();
    mainMenuButton_->updateMouseInteraction();
    if (mainMenuButton_->isHover() != wasHover || mainMenuButton_->getLeftDown()) topDirty_ = true;
    return mainMenuButton_->getLeftUp();
}

int Gui::updateActionButtons() {
    // GUIControlOverland: la fila de acciones con el ratón (el original da también una descripción emergente).
    if (!buttonRow_ || ui::mouse().x < 0) return -1;
    int clicked = -1;
    auto& list = buttonRow_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        const bool wasHover = list[i]->isHover();
        list[i]->updateMouseInteraction();
        if (list[i]->isHover() != wasHover || list[i]->getLeftDown()) baseDirty_ = true;
        if (list[i]->getLeftUp()) clicked = static_cast<int>(i);
    }
    return clicked;
}

void Gui::setMode(Mode mode) {
    if (mode_ == mode) return;
    mode_ = mode;
    baseDirty_ = topDirty_ = true;
}

void Gui::applyTextStyle() {
    // StateBase.setBackground(DisplaySettings.getWindowFramePath): "GUI10" con el fondo de texto de los ajustes
    // ("GUI10Brown", "GUI10Black"), y la sombra de la caja marrón (SecondaryDescription: SmallTextShadowColor).
    const Image* frame = textstyle::background(assets_, "images/backgrounds/gui10");
    if (!(frame && frame->width() == 480 && frame->height() == 270)) frame = nullptr;
    if (frame != frame_) {
        frame_ = frame;
        if (frame_) frameSpans_.build(*frame_);
    }
    const Color32 shadow = textstyle::shadowColor(data_);
    secondaryDescription_->foregroundColors.shadowMain = shadow;
    secondaryDescription_->setLetterShadowColor(shadow);
    baseDirty_ = topDirty_ = descDirty_ = popupDirty_ = true;
}

// ---------------------------------------------------------------------------------------------
// Escenas

void Gui::startScene() {
    // GUIControlScene(): panel de texto nuevo en (15, 0); SceneBaseState(): imagen "BlackScreen".
    // SceneDescription: SmallTextColor con FontContainer.getSmallDescriptionFont (los ajustes de letra).
    const Font& font = textstyle::descriptionFont(data_);
    sceneDescription_ = std::make_unique<ui::UITextBlock>(assets_, 15, 0, 100, 0, textstyle::textColor(data_), font);
    sceneDescription_->setTargetDimensions(15, 80, 100, 0);  // SceneDescription.setTargetPosition(0)
    ui::TextColors colors;
    colors.header = paletteColor(data_, "COL_Cyan", Color32{117, 206, 200, 255});
    sceneDescription_->setTextColors(colors);

    // NumericListClass.setNumericButtons -> NumericButtonControl(50, 100, 300, 0) con 8 botones.
    numericButtons_ = std::make_unique<ui::UICanvasVertical>(50, 100, 300, 0);
    numericButtons_->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    numericButtons_->stretchVertical = true;
    optionButtons_.clear();
    for (int i = 0; i < 8; ++i) {
        auto button = std::make_unique<ui::UITextBlock>(assets_, 20, 100, 300, 0, paletteColor(data_, "COL_Cyan", Color32{117, 206, 200, 255}), font);
        button->foregroundColors.hover = paletteColor(data_, "COL_GreenLight", Color32{169, 255, 159, 255});
        button->foregroundColors.shadowMain = paletteColor(data_, "COL_Black", kBlack);
        button->padding.top = 2;
        button->hidden = true;
        optionButtons_.push_back(numericButtons_->addNew(std::move(button)));
    }
    optionCount_ = 0;
    selectedOption_ = 0;
    setMainImage("BlackScreen");
    baseDirty_ = topDirty_ = true;
}

void Gui::setMainImage(const std::string& path) {
    if (path.empty()) return;
    std::string upper = path;
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (upper == "CLEAR") {
        clearMainImage();
        return;
    }
    if (!mainImage_) {
        mainImage_ = std::make_unique<ui::UIElement>();
        mainImage_->setPosition(74, 248);
    }
    const Image* image = assets_.image("images/sceneimages/" + path);
    if (mainImage_->backgroundTexture != image) baseDirty_ = true;
    mainImage_->backgroundTexture = image;
}

void Gui::clearMainImage() {
    if (mainImage_) baseDirty_ = true;
    mainImage_.reset();
}

void Gui::setSceneDescription(const std::string& text) {
    // GUIControl.setSceneDescription: fondo "TextBoxMain", comillas resaltadas, márgenes (9, 20, 5, 48),
    // letra capitular y el ancho del fondo.
    if (!sceneDescription_) return;
    sceneDescription_->backgroundTexture = textstyle::background(assets_, "images/guiicons/textboxmain");  // (Brown / Black)
    sceneDescription_->setHighlightQuotes(true);
    sceneDescription_->padding = ui::Padding{9, 20, 5, 48};
    sceneDescription_->foregroundColors.shadowMain = textstyle::shadowColor(data_);
    sceneDescription_->setIlluminatedFont(&data_.font("FON_IlluminatedFont"));
    sceneDescription_->setUpperCaseTooltipWords(true);  // setUpperCaseTooltipsWords + setTooltipHighlightColor(Cyan)
    sceneDescription_->setTooltipHighlightColor(paletteColor(data_, "COL_Cyan", Color32{117, 206, 200, 255}));
    sceneDescription_->setTooltips(ui::loreTooltips());
    if (sceneDescription_->backgroundTexture) sceneDescription_->setWidth(sceneDescription_->backgroundTexture->width());
    sceneDescription_->setContent(text);
    sceneDescription_->setReveal(false);
    topDirty_ = true;
}

void Gui::setNumericButtons(const std::vector<std::string>& options) {
    // NumericButtonControl.setButtons: "1. texto" con el número en amarillo; las que sobran se ocultan.
    if (!numericButtons_) return;
    numericButtons_->setReveal(false);
    optionCount_ = 0;
    for (size_t i = 0; i < optionButtons_.size(); ++i) {
        ui::UITextBlock* button = optionButtons_[i];
        if (i < options.size() && !options[i].empty()) {
            button->setContent("<color=#EDF171>" + std::to_string(i + 1) + ". </color>" + options[i]);
            button->hidden = false;
            optionCount_ = static_cast<int>(i) + 1;
        } else {
            button->setContent(" ");
            button->hidden = true;
        }
        button->setHover(false);
    }
    numericButtons_->alignElements();
    topDirty_ = true;
}

void Gui::resetSelectedOption() { selectedOption_ = 0; }

void Gui::setMenuButtons(const std::vector<std::string>& options) {
    // MenuButtonControl: 8 UITextButton (MediumFont amarilla; blanca al pasar el ratón, gris al pulsar, sombra
    // negra) en un panel vertical centrado de (60, 150) y 200 de ancho.
    if (!menuButtons_) {
        menuButtons_ = std::make_unique<ui::UICanvasVertical>(60, 150, 200, 100);
        menuButtons_->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        for (int i = 0; i < 8; ++i) {
            auto button = std::make_unique<ui::UITextBlock>(assets_, 100, 100, 0, 12, paletteColor(data_, "COL_Yellow", Color32{237, 241, 113, 255}),
                                                            data_.font("FON_MediumFont"));
            button->foregroundColors.hover = paletteColor(data_, "COL_White", kWhite);
            button->foregroundColors.leftClicked = paletteColor(data_, "COL_Gray", Color32{123, 123, 123, 255});
            button->foregroundColors.shadowMain = paletteColor(data_, "COL_Black", kBlack);
            button->stretchHorizontal = true;
            menuOptions_.push_back(menuButtons_->addNew(std::move(button)));
        }
    }
    menuCount_ = 0;
    for (size_t i = 0; i < menuOptions_.size(); ++i) {
        ui::UITextBlock* button = menuOptions_[i];
        if (i < options.size()) {
            button->setContent(options[i]);
            button->hidden = false;
            menuCount_ = static_cast<int>(i) + 1;
        } else {
            button->setContent(" ");
            button->hidden = true;
        }
    }
    if (menuSelected_ >= menuCount_) menuSelected_ = 0;
    menuButtons_->alignElements();
    topDirty_ = true;
}

int Gui::updateMenuButtons(const InputState& input, bool popupOpen) {
    if (!menuButtons_ || popupOpen) return -1;
    int chosen = -1;
    const int before = menuSelected_;
    if (ui::mouse().x >= 0) {
        for (int i = 0; i < menuCount_; ++i) {
            ui::UITextBlock* option = menuOptions_[static_cast<size_t>(i)];
            option->updateMouseInteraction();
            if (option->getHover()) menuSelected_ = i;
            if (option->getLeftUp()) chosen = i;
        }
    }
    // BaseMenuState.update: con la cruceta, la opción de arriba o de abajo (setMouseToClosestOptionBelow/Above).
    if (chosen < 0) {
        if (input.isPressed(Action::Up) && menuSelected_ > 0) --menuSelected_;
        else if (input.isPressed(Action::Down) && menuSelected_ < menuCount_ - 1) ++menuSelected_;
        else if (input.isPressed(Action::Confirm) && menuSelected_ < menuCount_) chosen = menuSelected_;
    }
    bool hoverChanged = false;
    for (int i = 0; i < static_cast<int>(menuOptions_.size()); ++i) {
        ui::UITextBlock* option = menuOptions_[static_cast<size_t>(i)];
        if (option->isHover() != (i == menuSelected_)) hoverChanged = true;
        option->setHover(i == menuSelected_);
    }
    if (hoverChanged || before != menuSelected_ || chosen >= 0) topDirty_ = true;
    return chosen;
}

int Gui::updateScene(const InputState& input, bool popupOpen) {
    if (!sceneDescription_ || !numericButtons_) return -1;
    // GUIControl.adjustElementsVertically: el panel sube lo justo para que quepan el texto y las opciones, y las
    // opciones van debajo del texto.
    const int target = numericButtons_->height() + sceneDescription_->height() + 20;
    sceneDescription_->setTargetDimensions(15, target > 80 ? target : 80, 100, 0);
    numericButtons_->setPosition(sceneDescription_->x() + sceneDescription_->padding.left + 6,
                                 sceneDescription_->y() - sceneDescription_->height());
    numericButtons_->alignElements();
    if (!popupOpen) sceneDescription_->updateTooltipWords();

    int chosen = -1;
    const bool optionsShown = numericButtons_->isRevealed();
    // Las opciones solo responden si ya estaban a la vista (la pulsación que descubre el texto no elige nada).
    if (!popupOpen && optionsShown && input.isPressed(Action::Confirm) && selectedOption_ < optionCount_) chosen = selectedOption_;
    // Con el ratón (o tocando la pantalla): el puntero resalta una opción y un clic la elige.
    if (!popupOpen && optionsShown && chosen < 0 && ui::mouse().x >= 0) {
        for (int i = 0; i < optionCount_ && i < static_cast<int>(optionButtons_.size()); ++i) {
            ui::UITextBlock* option = optionButtons_[static_cast<size_t>(i)];
            option->updateMouseInteraction();
            if (option->getHover() && selectedOption_ != i) {
                selectedOption_ = i;
                topDirty_ = true;
            }
            if (option->getLeftUp()) chosen = i;
        }
    }

    // GUIControlScene.graduallyRevealText: cualquier tecla lo descubre todo; si no, poco a poco.
    if (!popupOpen) {
        bool anyKey = input.pointer.pressed[0] || input.pointer.pressed[1];
        for (int i = 0; i < InputState::kCount; ++i) {
            if (i != static_cast<int>(Action::ToggleStats) && input.pressed[i]) anyKey = true;
        }
        if (anyKey) {
            sceneDescription_->setReveal(true);
            numericButtons_->setReveal(true);
        } else {
            sceneDescription_->reveal();
            if (sceneDescription_->isRevealed()) numericButtons_->setReveal(true);
        }
    }

    // SceneBaseState.update: arriba/abajo mueven la opción resaltada (con mando, el puntero).
    const int before = selectedOption_;
    if (!popupOpen && chosen < 0 && optionsShown) {
        if (input.isPressed(Action::Up) && selectedOption_ > 0) --selectedOption_;
        else if (input.isPressed(Action::Down) && selectedOption_ < optionCount_ - 1) ++selectedOption_;
    }
    const bool showHover = numericButtons_->isRevealed();
    for (int i = 0; i < static_cast<int>(optionButtons_.size()); ++i) optionButtons_[static_cast<size_t>(i)]->setHover(showHover && i == selectedOption_);
    if (before != selectedOption_ || showHover != optionsShown) topDirty_ = true;
    // Mientras el panel se mueve o el texto aparece, hay que volver a componer la capa.
    if (!sceneDescription_->hasArrived() || !sceneDescription_->isRevealed()) topDirty_ = true;
    return chosen;
}

void Gui::addInfoBark(const std::string& text, int x, int y) {
    // BarkInventory: GreenLight, 120 ticks.
    infoBarks_.addAt(assets_, data_.font("FON_TinyFont"), text, paletteColor(data_, "COL_GreenLight", Color32{169, 255, 159, 255}), x, y,
                     120);
}

void Gui::bake() {
    // GUIControl.update termina con bakeOutputTexture: la interfaz se compone en cada tick de lógica (así los
    // movimientos, como el panel de las escenas que sube 10 px, van a 60 por segundo aunque se dibuje menos).
    // Aquí se compone en dos capas, solo cuando algo cambia, y cada fotograma se copian sus tramos opacos sobre
    // el mapa (mismo resultado: todo se dibuja con "solo píxeles opacos", sin leer lo que hay debajo).
    //  - base: lo que casi nunca cambia (imagen de escena, retratos, marco, caja marrón, fila de acciones);
    //  - encima: lo que se mueve o aparece poco a poco (panel de texto, título, botón de menú, opciones,
    //    ventanas). Las piezas de una y otra capa no se tocan, así que el orden final es el del original.
    const bool scene = mode_ == Mode::Scene;
    const bool sheet = mode_ == Mode::Sheet;
    const bool combat = mode_ == Mode::Combat;
    // GUIControl.graduallyRevealText: el rótulo grande se descubre poco a poco.
    if (bigHeader_ && !bigHeader_->isRevealed()) {
        bigHeader_->reveal();
        topDirty_ = true;
    }
    tickHoverElements();
    if (!infoBarks_.empty()) infoBarks_.tick(visualRandom());  // BarkControl.getBarkSprites
    if (baseDirty_ && menuBackground_) {  // (el fondo lo copia Game::render en vez del mapa: cambia en cada tick)
        prof::Scope profile(prof::Gui);
        baseLayer_.clear();
        if (sheet && sheet_) sheet_->draw(baseLayer_);
        baseSpans_.build(baseLayer_);
        baseDirty_ = false;
    }
    if (baseDirty_) {
        prof::Scope profile(prof::Gui);
        baseLayer_.clear();
        if (scene && mainImage_) mainImage_->draw(baseLayer_);
        portraitContainer_->draw(baseLayer_);
        if (frame_) frameSpans_.drawOnto(*frame_, baseLayer_);
        if (sheet && sheet_) sheet_->draw(baseLayer_);
        // (la caja marrón va en descLayer_, encima de esta capa: lo que se dibuja después de ella en el original,
        // la fila de acciones, no se solapa con su rectángulo)
        if (!scene && !sheet && !combat) buttonRow_->draw(baseLayer_);
        baseSpans_.build(baseLayer_);
        baseDirty_ = false;
    }
    if (descDirty_) {
        prof::Scope profile(prof::Gui);
        descLayer_.fillRect(kDescX, kDescY, kDescW, kDescH, kTransparent);
        if (!menuBackground_) secondaryDescription_->draw(descLayer_);
        descDirty_ = false;
    }
    if (topDirty_ && menuBackground_) {
        prof::Scope profile(prof::Gui);
        topLayer_.clear();
        if (mode_ == Mode::Menu && menuButtons_) menuButtons_->draw(topLayer_);
        topSpans_.build(topLayer_);
        topDirty_ = false;
    }
    if (topDirty_) {
        prof::Scope profile(prof::Gui);
        topLayer_.clear();
        if (scene && sceneDescription_) sceneDescription_->draw(topLayer_);
        primaryHeader_->draw(topLayer_);
        if (combat) drawCombat(topLayer_);  // (las fichas abiertas en combate tienen su propia interfaz)
        else if (mode_ == Mode::Overland) {  // al explorar: la rejilla de hechizos, el selector y su botón
            if (abilityGrid_) abilityGrid_->draw(topLayer_);
            if (effectSelector_) effectSelector_->draw(topLayer_);
            if (contextualButton_) contextualButton_->draw(topLayer_);
        }
        if (mainMenuVisible_) mainMenuButton_->draw(topLayer_);
        if (scene && numericButtons_) numericButtons_->draw(topLayer_);
        topSpans_.build(topLayer_);
        topDirty_ = false;
    }
    // Las ventanas emergentes van en su propia capa: las que se animan (los dados) no obligan a recomponer el
    // texto de la escena en cada tick.
    if (popupDirty_) {
        prof::Scope profile(prof::Gui);
        popupLayer_.clear();
        if (popUps_) popUps_->draw(popupLayer_);
        if (tooltip_) tooltip_->draw(popupLayer_);  // ToolTipPrinter.draw: encima de las ventanas
        // HoverElementControl.draw (si no hay imagen de escena): el primero de cada lista.
        hoverDrawn_ = false;
        if (!mainImage_) {
            for (auto& list : hoverLists_) {
                if (list.empty()) continue;
                HoverElement& e = list.front();
                if (e.hangtime >= e.fadeThreshold) {
                    e.canvas->draw(popupLayer_);
                    hoverDrawn_ = true;
                }
                if (e.hangtime < 1) list.erase(list.begin());
            }
        }
        popupSpans_.build(popupLayer_);
        popupDirty_ = false;
    }
}

void Gui::draw(Image& screen) const {
    baseSpans_.drawOnto(baseLayer_, screen);
    // La caja marrón: solo los píxeles opacos de su rectángulo.
    for (int y = kDescY; y < kDescY + kDescH; ++y) {
        const Color32* src = &descLayer_.at(kDescX, y);
        Color32* dst = &screen.at(kDescX, y);
        for (int x = 0; x < kDescW; ++x) {
            if (src[x].a != 0) dst[x] = src[x];
        }
    }
    topSpans_.drawOnto(topLayer_, screen);
    if (!infoBarks_.empty()) infoBarks_.drawOnScreen(screen);  // tras los botones y antes de las ventanas
    popupSpans_.drawOnto(popupLayer_, screen);
}

}  // namespace skald
