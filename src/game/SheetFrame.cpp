#include "game/SheetFrame.h"

#include <cmath>

#include "game/Settings.h"
#include "game/TextStyle.h"
#include "game/TextTools.h"
#include "ui/Glyphs.h"

namespace skald {

namespace {

Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

// Qué botón de la Vita va con cada índice: 0 = ○, 1 = ✕, 2 = □, 3 = △.
int padGlyph(SheetFrame::PadMap map, int index) {
    static const int kBAXY[4] = {0, 1, 2, 3};
    static const int kABXY[4] = {1, 0, 2, 3};
    static const int kAXBY[4] = {1, 2, 0, 3};
    if (index < 0 || index >= 4) return -1;
    switch (map) {
        case SheetFrame::PadMap::ABXY: return kABXY[index];
        case SheetFrame::PadMap::AXBY: return kAXBY[index];
        default: return kBAXY[index];
    }
}

// SkaldOptionGlyphPrinter.printOptionGlyph* con los botones de la Vita: ○ ✕ □ △ en sus colores.
std::string buttonPrefix(int index, bool glyphs, SheetFrame::PadMap map) {
    if (!glyphs) return std::to_string(index + 1) + ") ";
    static const char32_t kGlyphs[4] = {ui::kGlyphCircle, ui::kGlyphCross, ui::kGlyphSquare, ui::kGlyphTriangle};
    static const char* const kColors[4] = {tags::kRedLight, tags::kBlueLight, tags::kViolet, tags::kGreenLight};
    const int g = padGlyph(map, index);
    if (g < 0) return "";
    return std::string(kColors[g]) + ui::glyphText(kGlyphs[g]) + tags::kClose + ") ";
}

}  // namespace

SheetFrame::SheetFrame(Assets& assets, const GameData& data, const std::string& background, bool controllerGlyphs, Layout layout)
    : assets_(assets), data_(data), controllerGlyphs_(controllerGlyphs), layout_(layout) {
    const Color32 yellow = colorOf(data_, "COL_Yellow", Color32{237, 241, 113, 255});
    const Color32 black = colorOf(data_, "COL_Black", kBlack);

    // createBackground (con el fondo de texto de los ajustes: "…Brown", "…Black") + setPosition(15, 0) +
    // setToScrollIn: sube hasta y = 15 + alto del fondo.
    root_ = std::make_unique<ui::UICanvasVertical>();
    backgroundPath_ = "images/guiicons/" + background;
    const Image* bg = background.empty() ? nullptr : textstyle::background(assets_, backgroundPath_);
    root_->backgroundTexture = bg;
    root_->setWidth(bg ? bg->width() : 359);
    root_->setPosition(15, 0);
    root_->setTargetDimensions(15, 15 + (bg ? bg->height() : 233), 0, 0);
    const int width = root_->baseWidth();

    // UISheetTabButtonControl: pestañas centradas de 16 px de alto.
    auto tabs = std::make_unique<ui::UICanvasHorizontal>(0, 0, width, 16);
    tabs->alignments.horizontal = ui::HAlign::Center;
    tabRow_ = root_->addNew(std::move(tabs));

    // MediumHeader amarilla, alineada a la izquierda.
    auto header = std::make_unique<ui::UITextBlock>(assets_, 0, 0, width, 21, yellow, data_.font("FON_MediumFont"));
    header->alignments.horizontal = ui::HAlign::Left;
    header->foregroundColors.shadowMain = black;
    header->padding.top = 3;
    header->padding.bottom = 2;
    header->padding.left = 8;
    header_ = root_->addNew(std::move(header));
    if (layout_ == Layout::ExtraRow) {
        // UIHorizontalMenuButtons(ancho, 21): una fila centrada de botones de texto.
        auto row = std::make_unique<ui::UICanvasHorizontal>(0, 0, width, 21);
        row->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        horizontal_ = root_->addNew(std::move(row));
    }

    auto mainRow = std::make_unique<ui::UICanvasHorizontal>(0, 0, width, 0);
    mainRow->padding.left = 3;  // (el original le pone fondo violeta, pero con alto 0 no se ve)
    mainRow_ = root_->addNew(std::move(mainRow));

    if (layout_ == Layout::LeftHeavy) {
        // SheetComplexLeftHeavy: izquierda = 2/3 - 17, derecha = 1/3 (márgenes 0 y 5).
        const int leftWidth = width / 3 * 2 - 0 - 17;
        const int rightWidth = width / 3 - 5 + 5;
        leftColumn_ = mainRow_->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, leftWidth, 0));
        createRightColumn(rightWidth, 5, 154, 48);
        auto scrollbar = std::make_unique<ui::UIScrollbar>(13, 154, description_);
        scrollbar->padding.top = -1;
        scrollbar_ = mainRow_->addNew(std::move(scrollbar));
    } else if (layout_ == Layout::Wide) {
        // SheetComplexPartyManagement: sin columna derecha ni barra; los botones (SheetButtonControl) van debajo.
        auto left = std::make_unique<ui::UICanvasVertical>(0, 0, width - 6, 0);
        left->padding.left = 3;
        leftColumn_ = mainRow_->addNew(std::move(left));
        auto bottom = std::make_unique<ui::UICanvasVertical>(0, 0, width, 0);
        bottom->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        bottom->padding.top = 180;  // numericButtons.setPaddingTop(180), por debajo de lo de la columna
        rightColumn_ = root_->addNew(std::move(bottom));
        createButtons(width - 12, 20, false);
    } else if (layout_ == Layout::Bare) {
        // CreditsSheetComplex.initialize: nada propio (ni fondo, ni pestañas, ni descripción) y sin deslizarse.
        root_->setPosition(0, 270);
        root_->setTargetDimensions(0, 270, 0, 0);
        leftColumn_ = mainRow_->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, 0, 0));
        rightColumn_ = mainRow_->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, 0, 0));
        createButtons(0, 0, false);
    } else if (layout_ == Layout::Settings) {
        // SheetComplexSettings: en (43, 0) y sube hasta 4 + alto; izquierda 149 - 5 (215 de alto, la llenan los
        // deslizadores) con su barra; derecha 218 - 6 con la descripción y los botones.
        root_->setPosition(43, 0);
        root_->setTargetDimensions(43, 4 + (bg ? bg->height() : 233), 0, 0);
        auto left = std::make_unique<ui::UICanvasVertical>(0, 0, 149 - 5, 215);
        left->padding.left = 5;
        leftColumn_ = mainRow_->addNew(std::move(left));
        auto leftScroll = std::make_unique<ui::UIScrollbar>(13, 215 + 5, leftColumn_);
        leftScroll->padding.top = -1;
        leftScrollbar_ = mainRow_->addNew(std::move(leftScroll));
        createRightColumn(218 - 6, 6, 154, 48);
        auto scrollbar = std::make_unique<ui::UIScrollbar>(13, 154, description_);
        scrollbar->padding.top = -1;
        scrollbar_ = mainRow_->addNew(std::move(scrollbar));
    } else if (layout_ == Layout::Appearance) {
        // ApperanceEditorSheetComplex: izquierda 138 - 5; a la derecha el muñeco y el retrato, la descripción
        // (85 px, sin recortar) y los botones arriba; sin barras.
        auto left = std::make_unique<ui::UICanvasVertical>(0, 0, 138 - 5, 0);
        left->padding.left = 5;
        leftColumn_ = mainRow_->addNew(std::move(left));
        const int rightWidth = 218 - 6 - 11;
        rightColumn_ = mainRow_->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, rightWidth - 20, 0));
        auto portraits = std::make_unique<ui::UICanvasHorizontal>(0, 0, rightWidth - 20, 66);
        portraits->alignments.horizontal = ui::HAlign::Center;
        auto model = std::make_unique<ui::UIElement>(0, 0, 40, 40);
        model->padding = ui::Padding{0, 0, -5, 5};
        modelImage_ = portraits->addNew(std::move(model));
        auto portrait = std::make_unique<ui::UIElement>(0, 0, 40, 40);
        portrait->padding.top = 15;
        portrait->padding.left = 30;
        portrait->padding.bottom = 8;
        portraitImage_ = portraits->addNew(std::move(portrait));
        rightColumn_->add(std::move(portraits));
        auto description = std::make_unique<ui::UITextBlock>(assets_, 0, 0, rightWidth, 85, textstyle::textColor(data_),
                                                             textstyle::descriptionFont(data_));
        description->foregroundColors.shadowMain = textstyle::shadowColor(data_);
        description->setTabWidth(60);
        description->padding.left = 6;
        description->setHighlightQuotes(true);
        description->setTooltips(ui::rulesTooltips());
        description_ = rightColumn_->addNew(std::move(description));
        createButtons(rightWidth, 50, false);
    } else {
        // SheetComplexList: izquierda 125 - 5 con la lista (20 botones) y su barra; derecha 218 - 6 - 11.
        const bool extra = layout_ == Layout::ExtraRow;
        const int listHeight = extra ? 188 - 21 : 188;
        const int descriptionHeight = extra ? 130 : 154;
        auto left = std::make_unique<ui::UICanvasVertical>(0, 0, 125 - 5, 0);
        left->padding.left = 5;
        leftColumn_ = mainRow_->addNew(std::move(left));
        auto list = std::make_unique<ui::ListButtons>(assets_, data_.font("FON_TinyFont"), 125 - 5 - 6, listHeight);
        list->padding.top = 10;
        list->setTabWidth(80);
        list_ = leftColumn_->addNew(std::move(list));
        list_->setButtons(std::vector<std::string>(20, " "), false);
        auto leftScroll = std::make_unique<ui::UIScrollbar>(13, listHeight + 5, list_);
        leftScroll->padding.top = -1;
        leftScrollbar_ = mainRow_->addNew(std::move(leftScroll));
        createRightColumn(218 - 6 - 11, 6, descriptionHeight, 60);
        auto scrollbar = std::make_unique<ui::UIScrollbar>(13, descriptionHeight, description_);
        scrollbar->padding.top = -1;
        scrollbar_ = mainRow_->addNew(std::move(scrollbar));
    }
    root_->alignElements();
}

void SheetFrame::createRightColumn(int rightWidth, int padding, int descriptionHeight, int tabWidth) {
    // SheetComplex.createRightColumn: la descripción (letra pequeña amarilla, recortada) y los botones.
    auto right = std::make_unique<ui::UICanvasVertical>(0, 0, rightWidth, 0);
    right->padding.right = padding - 1;
    rightColumn_ = mainRow_->addNew(std::move(right));
    // (SmallTextColor y la fuente de los ajustes; sombra SmallTextShadowColorDarkBackground = negro)
    auto description = std::make_unique<ui::UITextBlock>(assets_, 0, 0, rightWidth, descriptionHeight, textstyle::textColor(data_),
                                                         textstyle::descriptionFont(data_));
    description->foregroundColors.shadowMain = colorOf(data_, "COL_Black", kBlack);
    description->setEnforceHeight();
    description->setTabWidth(tabWidth);
    description->padding.left = padding;
    description->setHighlightQuotes(true);
    description->setTooltips(ui::rulesTooltips());  // mainDescription.setTooltips(ToolTipControl.getRulesToolTips())
    description->padding.top = 3;
    description_ = rightColumn_->addNew(std::move(description));
    createButtons(rightWidth, 35, true);
}

void SheetFrame::createButtons(int rightWidth, int height, bool bottomAligned) {
    // SheetButtonControl: 6 botones en columna, centrados (en las fichas normales, abajo y con 35 px encima).
    const Color32 yellow = colorOf(data_, "COL_Yellow", Color32{237, 241, 113, 255});
    auto buttons = std::make_unique<ui::UICanvasVertical>(0, 0, rightWidth + 12, height);
    if (bottomAligned) {
        buttons->padding.top = 35;
        buttons->alignments = ui::Alignments{ui::VAlign::Bottom, ui::HAlign::Center};
    } else {
        buttons->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    }
    const Image* buttonBg = assets_.image("images/guiicons/sheetbutton");
    for (int i = 0; i < 6; ++i) {
        auto button = std::make_unique<ui::UITextBlock>(assets_, 20, 100, rightWidth + 12, 0,
                                                        colorOf(data_, "COL_GrayLight", Color32{178, 178, 178, 255}),
                                                        data_.font("FON_TinyFont"));
        button->foregroundColors.hover = yellow;
        button->foregroundColors.leftClicked = colorOf(data_, "COL_White", kWhite);
        button->foregroundColors.shadowMain = colorOf(data_, "COL_Black", kBlack);
        button->backgroundTexture = buttonBg;
        button->backgroundTexturePressed = assets_.image("images/guiicons/sheetbuttondown");
        button->padding.top = 1;
        button->setWidth(buttonBg ? buttonBg->width() : 122);
        button->setHeight(buttonBg ? buttonBg->height() + 1 : 11);
        button->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        button->hidden = true;
        buttons->add(std::move(button));
    }
    buttons_ = rightColumn_->addNew(std::move(buttons));
}

void SheetFrame::setTabs(const std::vector<std::string>& names, int current) {
    const Image* dark = assets_.image("images/guiicons/sheettabdark");
    const Image* light = assets_.image("images/guiicons/sheettablight");
    const Color32 white = colorOf(data_, "COL_White", kWhite);
    const Color32 grayLight = colorOf(data_, "COL_GrayLight", Color32{178, 178, 178, 255});
    while (tabRow_->elements().size() < names.size()) {
        auto tab = std::make_unique<ui::UITextBlock>(assets_, 0, 0, 0, 0, grayLight, data_.font("FON_TinyFont"));
        tab->foregroundColors.hover = colorOf(data_, "COL_Yellow", Color32{237, 241, 113, 255});
        tab->foregroundColors.leftClicked = colorOf(data_, "COL_Gray", Color32{123, 123, 123, 255});
        tab->foregroundColors.shadowMain = colorOf(data_, "COL_Black", kBlack);
        tab->alignments.horizontal = ui::HAlign::Center;
        tab->padding.top = 4;
        tab->padding.left = 2;
        tab->padding.right = 2;
        tab->backgroundTexture = dark;
        tab->setWidth(dark ? dark->width() : 53);
        tabRow_->add(std::move(tab));
    }
    auto& list = tabRow_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        auto* tab = static_cast<ui::UITextBlock*>(list[i].get());
        const bool isCurrent = static_cast<int>(i) == current;
        tab->backgroundTexture = isCurrent ? light : dark;
        tab->foregroundColors.main = isCurrent ? white : grayLight;
        tab->setContent(i < names.size() ? names[i] : "");
        tab->setLetterMainColor(isCurrent ? white : grayLight);
    }
    tabRow_->alignElements();
}

void SheetFrame::setHeader(const std::string& text) { header_->setContent(text); }

bool SheetFrame::settingsOutline() { return settings().fonts.outlineShadow; }

void SheetFrame::updateDescriptionFontData() {
    // SheetComplexSettings.updateMainDescriptionFontData: la descripción y el fondo con los ajustes de ahora.
    // (El original rehace las letras en cada tick con setFont; aquí solo si algo ha cambiado: mismo resultado,
    // también para las citas, que vuelven a tener su color.)
    if (description_) {
        const Font& font = textstyle::descriptionFont(data_);
        const Color32 text = textstyle::textColor(data_), shadow = textstyle::shadowColor(data_);
        const Color32 quote = textstyle::quoteColor(data_);
        auto same = [](Color32 a, Color32 b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; };
        if (description_->font() != &font || !same(description_->foregroundColors.main, text) ||
            !same(description_->foregroundColors.shadowMain, shadow) || !same(quote, lastQuote_) || outline_ != settingsOutline()) {
            lastQuote_ = quote;
            outline_ = settingsOutline();
            description_->foregroundColors.main = text;
            description_->foregroundColors.shadowMain = shadow;
            description_->setFont(font);  // forceSetContent
        }
    }
    if (layout_ == Layout::Bare) return;
    if (const Image* bg = textstyle::background(assets_, backgroundPath_)) root_->backgroundTexture = bg;
}

void SheetFrame::setDescription(const std::string& text) {
    if (!description_) return;
    // SheetComplex.setDescription: con un texto nuevo, la barra vuelve arriba.
    if (scrollbar_ && description_->content() != text) scrollbar_->reset();
    description_->setContent(text);
}

void SheetFrame::setButtons(const std::vector<std::string>& labels) {
    if (labels == buttonLabels_) return;
    buttonLabels_ = labels;
    auto& list = buttons_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        auto* button = static_cast<ui::UITextBlock*>(list[i].get());
        if (i < labels.size() && !labels[i].empty()) {
            button->setContent(buttonPrefix(static_cast<int>(i), controllerGlyphs_, padMap_) + labels[i]);
            button->hidden = false;
        } else {
            button->setContent("");
            button->hidden = true;
        }
    }
    buttons_->alignElements();
    root_->alignElements();
}

void SheetFrame::setListButtons(const std::vector<std::string>& names) {
    if (!list_) return;
    // UIButtonControlVerticalText.setButtons: solo los 20 que hay (sin fondo rojo al pasar por encima).
    std::vector<std::string> texts(list_->elements().size(), " ");
    for (size_t i = 0; i < texts.size() && i < names.size(); ++i) texts[i] = names[i];
    list_->setButtons(texts, false);
}

void SheetFrame::setHorizontalButtons(const std::vector<std::string>& names, int current) {
    if (!horizontal_) return;
    // UIHorizontalMenuButtons.setButtonText: la elegida en blanco.
    while (horizontal_->elements().size() < names.size()) {
        auto button = std::make_unique<ui::UITextBlock>(assets_, 0, 0, 0, 0, colorOf(data_, "COL_Cyan", Color32{117, 206, 200, 255}),
                                                        data_.font("FON_MediumFont"));
        button->foregroundColors.hover = colorOf(data_, "COL_Yellow", Color32{237, 241, 113, 255});
        button->foregroundColors.leftClicked = colorOf(data_, "COL_Gray", Color32{123, 123, 123, 255});
        button->foregroundColors.shadowMain = colorOf(data_, "COL_Black", kBlack);
        button->padding.top = 3;
        button->padding.left = 1;
        button->padding.right = 0;
        button->setWidth(60);
        button->alignments = ui::Alignments{ui::VAlign::Center, ui::HAlign::Center};
        horizontal_->add(std::move(button));
    }
    auto& list = horizontal_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        auto* button = static_cast<ui::UITextBlock*>(list[i].get());
        if (i < names.size() && !names[i].empty()) {
            button->setContent(static_cast<int>(i) == current ? std::string(tags::kWhite) + names[i] + tags::kClose : names[i]);
        } else {
            button->setContent(" ");
        }
    }
    horizontal_->alignElements();
}

void SheetFrame::setAppearanceImages(const Image* model, const Image* portrait) {
    if (modelImage_) modelImage_->foregroundTexture = model;
    if (portraitImage_) portraitImage_->foregroundTexture = portrait;
}

void SheetFrame::update(const InputState& input) {
    if (description_) description_->updateTooltipWords();
    tabPressed_ = ui::updateButtons(tabRow_->elements(), root_->isRevealed(), nullptr).left;
    // ControllerInputControlForButtons*: el botón de la Vita de cada índice (padGlyph).
    auto pad = [&](int i) {
        if (!controllerGlyphs_) return false;  // sin mando, los botones se pulsan con el ratón
        switch (padGlyph(padMap_, i)) {
            case 0: return input.isPressed(Action::Cancel);
            case 1: return input.isPressed(Action::Confirm);
            case 2: return input.isPressed(Action::Inventory);
            case 3: return input.isPressed(Action::CharacterSheet);
            default: return false;
        }
    };
    buttonPressed_ = ui::updateButtons(buttons_->elements(), root_->isRevealed(), pad).left;
    // SheetButtonControl.toggleButtonBackground: el botón pulsado baja un píxel.
    for (auto& element : buttons_->elements()) element->padding.top = element->getLeftDown() ? 2 : 1;
    listPressed_ = list_ ? list_->update().left : -1;
    horizontalPressed_ = horizontal_ ? ui::updateButtons(horizontal_->elements(), root_->isRevealed(), nullptr).left : -1;
    // SheetComplex.updateRightScrollbar: la barra desplaza la descripción línea a línea.
    if (scrollbar_) {
        scrollbar_->updateMouseInteraction();
        scrollbar_->setIncrement(description_->maxLines());
        description_->setScrollIndex(static_cast<int>(std::nearbyint(static_cast<float>(description_->maxLines()) * scrollbar_->degree())));
    }
}

int SheetFrame::updateLeftScrollbar(int listCount) {
    if (!leftScrollbar_) return -1;
    leftScrollbar_->updateMouseInteraction();
    leftScrollbar_->setIncrement(listCount);
    return static_cast<int>(std::nearbyint(static_cast<float>(listCount) * leftScrollbar_->degree()));
}

}  // namespace skald
