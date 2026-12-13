#include "game/CharacterSheets.h"

#include "game/Character.h"
#include "game/Game.h"

namespace skald {

// ---------------------------------------------------------------------------------------------
// SheetEntry

SheetEntry::SheetEntry(Assets& assets, const Font& font, int width) {
    stretchVertical = true;
    auto buttons = std::make_unique<ui::ListButtons>(assets, font, width, 0);
    buttons->stretchVertical = true;
    buttons->stretchHorizontal = true;
    buttons_ = addNew(std::move(buttons));
    padding.bottom = 10;
    padding.right = 5;
}

const DataListEntry* SheetEntry::update(const DataList& data, bool changed) {
    const ui::ButtonPresses presses = buttons_->update();
    if (changed) {
        std::vector<std::string> names;
        names.reserve(data.size());
        for (const DataListEntry& e : data.entries()) names.push_back(e.listName);
        buttons_->setButtons(names);
    }
    if (presses.left >= 0 && presses.left < static_cast<int>(data.size())) return &data.entries()[static_cast<size_t>(presses.left)];
    return nullptr;
}

// ---------------------------------------------------------------------------------------------
// EditorSheetEntry

EditorSheetEntry::EditorSheetEntry(Assets& assets, const GameData& data) : assets_(assets) {
    stretchVertical = true;
    padding.bottom = 10;
    padding.right = 5;
    auto columns = std::make_unique<ui::UICanvasHorizontal>();
    columns->stretchVertical = true;
    auto buttonColumn = std::make_unique<ui::UICanvasVertical>();
    buttonColumn->stretchVertical = buttonColumn->stretchHorizontal = true;
    buttonColumn->padding.right = 4;
    auto list = std::make_unique<ui::ListButtons>(assets, data.font("FON_TinyFont"), 80, 0);
    list->stretchVertical = true;
    buttons_ = buttonColumn->addNew(std::move(list));
    columns->add(std::move(buttonColumn));
    auto minusColumn = std::make_unique<ui::UICanvasVertical>();
    minusColumn->stretchVertical = minusColumn->stretchHorizontal = true;
    minusColumn->padding.right = 3;
    // pointBlock = new UITextBlock(0, 7): letra pequeña amarilla.
    const ColorDef* yellow = data.color("COL_Yellow");
    auto points = std::make_unique<ui::UITextBlock>(assets, 0, 0, 0, 7, yellow ? yellow->color : Color32{237, 241, 113, 255},
                                                    data.font("FON_TinyFont"));
    points->padding.left = 9;
    points->padding.bottom = 3;
    points_ = minusColumn->addNew(std::move(points));
    minusButtons_ = minusColumn->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, 9, 6));
    columns->add(std::move(minusColumn));
    auto plusColumn = std::make_unique<ui::UICanvasVertical>();
    plusColumn->stretchVertical = plusColumn->stretchHorizontal = true;
    plusColumn->padding.top = 10;
    plusButtons_ = plusColumn->addNew(std::make_unique<ui::UICanvasVertical>(0, 0, 9, 6));
    columns->add(std::move(plusColumn));
    add(std::move(columns));
}

void EditorSheetEntry::ensureArrows(size_t count) {
    // ImageButtonControl.setButtons: una flecha por entrada sin contar la cabecera (nunca se quitan).
    auto make = [&](const char* image) {
        auto button = std::make_unique<ui::UIElement>(0, 0, 9, 9);
        const std::string base = std::string("images/guiicons/") + image;
        button->backgroundTexture = assets_.image(base);
        button->backgroundTextureHover = assets_.image(base + "hover");
        button->backgroundTexturePressed = assets_.image(base + "pressed");
        button->padding.bottom = 2;
        button->setAllowDoubleClick(false);
        return button;
    };
    while (minusButtons_->elements().size() < count) minusButtons_->add(make("statarrowleft"));
    while (plusButtons_->elements().size() < count) plusButtons_->add(make("statarrowright"));
}

const DataListEntry* EditorSheetEntry::update(const DataList& data, bool changed) {
    const DataListEntry* current = SheetEntry::update(data, changed);
    plus_ = minus_ = nullptr;
    const auto& entries = data.entries();
    const size_t arrows = entries.empty() ? 0 : entries.size() - 1;
    ensureArrows(arrows);
    if (changed) {
        minusButtons_->alignElements();
        plusButtons_->alignElements();
    }
    auto check = [&](ui::UICanvasVertical& column, const DataListEntry*& pressed) {
        int hover = -1, press = -1;
        auto& list = column.elements();
        for (size_t i = 0; i < list.size(); ++i) {
            list[i]->updateMouseInteraction();
            if (list[i]->getHover()) hover = static_cast<int>(i);
            if (list[i]->getLeftUp()) press = static_cast<int>(i);
        }
        if (hover >= 0 && static_cast<size_t>(hover) + 1 < entries.size()) current = &entries[static_cast<size_t>(hover) + 1];
        if (press >= 0 && static_cast<size_t>(press) + 1 < entries.size()) {
            pressed = &entries[static_cast<size_t>(press) + 1];
            current = pressed;
        }
    };
    check(*minusButtons_, minus_);
    check(*plusButtons_, plus_);
    return current;
}

void EditorSheetEntry::setPointValue(int value) { points_->setContent(std::to_string(value)); }

void EditorSheetEntry::collectScrollable(std::vector<ui::UIElement*>& out) const {
    for (const auto& e : (toPlus_ ? plusButtons_ : minusButtons_)->elements()) out.push_back(e.get());
}

// ---------------------------------------------------------------------------------------------
// CharacterSheetPanel

CharacterSheetPanel::CharacterSheetPanel(Assets& assets, const GameData& data, Kind kind) : kind_(kind) {
    const Font& tiny = data.font("FON_TinyFont");
    // UIBaseCharacterSheet.addColumns
    auto left = std::make_unique<ui::UICanvasVertical>();
    left->setWidth(116);
    left->padding.left = 4;
    left_ = addNew(std::move(left));
    right_ = addNew(std::make_unique<ui::UICanvasVertical>());

    if (kind == Kind::Character) {
        // UICharacterSheet.addEntries: retrato, la lista de rasgos (centrada) y, a la derecha, los estados.
        left_->padding.top = -1;
        left_->setWidth(90);
        alignElements();
        auto portrait = std::make_unique<ui::UIElement>();
        portrait->setHeight(48);
        portrait->padding.left = 20;
        portrait_ = left_->addNew(std::move(portrait));
        auto entry1 = std::make_unique<SheetEntry>(assets, tiny, 78);
        entry1->setHeight(126);
        entry1->buttons().setCenterText();
        entry1->buttons().setTabWidth(58);
        entry1->buttons().setShadowColor(kBlack);  // C64Color.SmallTextShadowColorDarkBackground
        entry1->padding.top = 13;
        entry1->padding.left = 2;
        entry1->stretchVertical = false;
        entries_.push_back(left_->addNew(std::move(entry1)));
        entries_.push_back(right_->addNew(std::make_unique<SheetEntry>(assets, tiny, 120)));
    } else if (kind == Kind::Spells) {
        // UISpellBookSheet.addEntries: atributos mágicos (alto fijo) y escuelas; la rejilla la pone la ficha.
        auto entry1 = std::make_unique<SheetEntry>(assets, tiny, 107);
        entry1->stretchVertical = false;
        entry1->setHeight(51);
        entry1->buttons().setTabWidth(78);
        entries_.push_back(left_->addNew(std::move(entry1)));
        auto entry2 = std::make_unique<SheetEntry>(assets, tiny, 96);
        entry2->buttons().setTabWidth(88);
        entries_.push_back(right_->addNew(std::move(entry2)));
    } else if (kind == Kind::AttributeEditor) {
        // UIAttributeEditorSheet.addEntries: atributos principales y habilidades con flechas; a la derecha, igual.
        entries_.push_back(left_->addNew(std::make_unique<EditorSheetEntry>(assets, data)));
        entries_.push_back(left_->addNew(std::make_unique<EditorSheetEntry>(assets, data)));
        for (int i = 0; i < 3; ++i) entries_.push_back(right_->addNew(std::make_unique<SheetEntry>(assets, tiny, 95)));
    } else if (kind == Kind::Abilities) {
        // UIAbilitySheet: sin listas (las rejillas las pone la ficha).
    } else {
        // UIAttributeSheet.addEntries
        entries_.push_back(left_->addNew(std::make_unique<SheetEntry>(assets, tiny)));
        entries_.push_back(left_->addNew(std::make_unique<SheetEntry>(assets, tiny)));
        for (int i = 0; i < 3; ++i) entries_.push_back(right_->addNew(std::make_unique<SheetEntry>(assets, tiny, 95)));
    }
    alignElements();
}

void CharacterSheetPanel::setPortrait(const Image* image) {
    if (portrait_) portrait_->foregroundTexture = image;
}

void CharacterSheetPanel::updateEntry(size_t index, const DataList& data, bool changed) {
    if (index >= entries_.size()) return;
    if (const DataListEntry* pressed = entries_[index]->update(data, changed)) {
        description_ = pressed->description;
        currentId_ = pressed->id;
    }
    if (kind_ == Kind::AttributeEditor && index < 2) refreshCurrent(data);
    if (changed) alignElements();
}

void CharacterSheetPanel::refreshCurrent(const DataList& data) {
    if (currentId_.empty()) return;
    if (const DataListEntry* e = data.find(currentId_)) description_ = e->description;
}

void CharacterSheetPanel::collectScrollable(std::vector<ui::UIElement*>& out) const {
    // UIAttributeEditorSheet: solo las dos listas de la izquierda (sus flechas).
    const size_t count = kind_ == Kind::AttributeEditor ? 2 : entries_.size();
    for (size_t i = 0; i < count && i < entries_.size(); ++i) entries_[i]->collectScrollable(out);
}

void CharacterSheetPanel::controllerSideways(int direction) {
    for (SheetEntry* entry : entries_) entry->controllerSideways(direction);
}

// ---------------------------------------------------------------------------------------------
// CharacterScreen

CharacterScreen::CharacterScreen(Game& game) : SheetScreen(game, SheetTab::Character) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetcharacterbackground", controller());
    auto panel = std::make_unique<CharacterSheetPanel>(game.assets(), game.data(), CharacterSheetPanel::Kind::Character);
    panel_ = frame_->leftColumn().addNew(std::move(panel));
    frame_->root().alignElements();
    character_ = currentPC();
    setGuiData();
}

SheetScreen::Result CharacterScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    // CharacterState.update: otro personaje lleva el grupo; "Move Character" lo cambia de sitio en el grupo.
    if (currentPC() != character_) {
        character_ = currentPC();
        panel_->clearCurrentObject();
    }
    if (numeric_ == 1) game_.moveMember();
    setGuiData();
    return Result::stay();
}

void CharacterScreen::setGuiData() {
    setBaseGuiData();
    setButtons({"Move Character"});
    if (!character_) return;
    // Las listas solo cambian con el personaje (mientras la ficha está abierta no pasa el tiempo).
    const bool changed = listsOf_ != character_ || dirty_;
    if (changed) {
        listsOf_ = character_;
        dirty_ = false;
        descriptors_ = character_->infoListOfDescriptors();
        conditions_ = character_->listOfConditions();
    }
    // Character.getPortrait: el retrato con el icono de subir de nivel.
    std::string icon;
    if (character_->canLevelUp()) icon = game_.mapView().animationFrame() <= 1 ? "LevelUp" : "LevelUp2";
    else if (character_->developmentPoints() != 0) icon = "LevelUp";
    const std::string path = game_.data().portraitModel(character_->portraitId());
    if (path + "|" + icon != portraitKey_) {
        portraitKey_ = path + "|" + icon;
        portrait_ = gui().portraitImage(path, icon);
        ++imagesVersion_;
    }
    panel_->setPortrait(&portrait_);
    panel_->updateEntry(0, descriptors_, changed);
    panel_->updateEntry(1, conditions_, changed);
    frame_->setDescription(panel_->description());
    frame_->setHeader(character_->printNameLevelClass());
}

// ---------------------------------------------------------------------------------------------
// AttributesScreen

AttributesScreen::AttributesScreen(Game& game) : SheetScreen(game, SheetTab::Attributes) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetattributebackground", controller());
    auto panel = std::make_unique<CharacterSheetPanel>(game.assets(), game.data(), CharacterSheetPanel::Kind::Attributes);
    panel_ = frame_->leftColumn().addNew(std::move(panel));
    frame_->root().alignElements();
    character_ = currentPC();
    setGuiData();
}

SheetScreen::Result AttributesScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    if (currentPC() != character_) {
        character_ = currentPC();
        panel_->clearCurrentObject();
    }
    setGuiData();
    return Result::stay();
}

void AttributesScreen::setGuiData() {
    setBaseGuiData();
    setButtons({});
    if (!character_) return;
    const bool changed = listsOf_ != character_;
    if (changed) {
        listsOf_ = character_;
        lists_ = {character_->listOfPrimaryAttributes(), character_->listOfSkills(), character_->listOfSecondaryAttributes(),
                  character_->listOfCombatStats(), character_->listOfDefences()};
    }
    for (size_t i = 0; i < lists_.size(); ++i) panel_->updateEntry(i, lists_[i], changed);
    frame_->setDescription(panel_->description());
    frame_->setHeader(character_->name() + ": Attributes");
}

}  // namespace skald
