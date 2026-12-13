#pragma once

#include <string>
#include <vector>

#include "core/Image.h"
#include "game/DataList.h"
#include "game/SheetScreen.h"
#include "ui/ListButtons.h"

namespace skald {

// UIBaseCharacterSheet.SheetEntry: una lista de la ficha (la cabecera y sus entradas, cada una un botón).
class SheetEntry : public ui::UICanvasVertical {
public:
    SheetEntry(Assets& assets, const Font& font, int width = 107);
    ui::ListButtons& buttons() { return *buttons_; }
    // SheetEntry.update: el ratón sobre los botones; si cambia la lista ('changed'), sus textos. Devuelve la
    // entrada pulsada en este tick (o nada).
    virtual const DataListEntry* update(const DataList& data, bool changed);
    // getScrollableElements: lo que recorre el mando.
    virtual void collectScrollable(std::vector<ui::UIElement*>& out) const { buttons_->collectScrollable(out); }
    virtual void controllerSideways(int direction) { (void)direction; }

protected:
    SheetEntry() = default;
    ui::ListButtons* buttons_ = nullptr;
};

// UIBaseCharacterSheet.EditorSheetEntry: la lista con una flecha "−" y una "+" por entrada (sin la cabecera) y,
// encima de las "−", los puntos que quedan. Con el puntero sobre una flecha se ve la descripción de su entrada.
class EditorSheetEntry : public SheetEntry {
public:
    EditorSheetEntry(Assets& assets, const GameData& data);
    const DataListEntry* update(const DataList& data, bool changed) override;
    const DataListEntry* plusObject() const { return plus_; }
    const DataListEntry* minusObject() const { return minus_; }
    void setPointValue(int value);
    // El mando recorre las flechas "+" (o las "−", tras ir a la izquierda).
    void collectScrollable(std::vector<ui::UIElement*>& out) const override;
    void controllerSideways(int direction) override { toPlus_ = direction > 0; }

private:
    void ensureArrows(size_t count);

    Assets& assets_;
    ui::UICanvasVertical* minusButtons_ = nullptr;
    ui::UICanvasVertical* plusButtons_ = nullptr;
    ui::UITextBlock* points_ = nullptr;
    const DataListEntry* plus_ = nullptr;
    const DataListEntry* minus_ = nullptr;
    bool toPlus_ = true;
};

// UIBaseCharacterSheet: dos columnas de listas (y, en la de personaje, el retrato). La descripción que se
// enseña es la de la última entrada pulsada; como en el original, se guarda tal como era al pulsarla.
class CharacterSheetPanel : public ui::UICanvasHorizontal {
public:
    enum class Kind { Character, Attributes, Spells, Abilities, AttributeEditor };
    CharacterSheetPanel(Assets& assets, const GameData& data, Kind kind);

    void setPortrait(const Image* image);  // UICharacterSheet.setPortrait
    ui::UICanvasVertical& leftColumn() { return *left_; }
    // Lo elegido fuera de las listas (un hechizo o una habilidad de las rejillas): su descripción.
    void setCurrentDescription(const std::string& text) { description_ = text; }
    void updateEntry(size_t index, const DataList& data, bool changed);
    void clearCurrentObject() {
        description_.clear();
        currentId_.clear();
    }
    // UIAttributeEditorSheet.updateCurrentObject: si lo elegido está en esta lista, su descripción de ahora.
    void refreshCurrent(const DataList& data);
    EditorSheetEntry* editorEntry(size_t index) { return index < entries_.size() ? dynamic_cast<EditorSheetEntry*>(entries_[index]) : nullptr; }
    void controllerSideways(int direction);
    // getCurrentObjectFullDescriptionAndHeader
    std::string description() const { return description_.empty() ? "\n\n\nSelect an entry!" : description_; }
    // UIBaseCharacterSheet.getScrollableElements: los botones con texto de cada lista, en orden.
    void collectScrollable(std::vector<ui::UIElement*>& out) const;

private:
    ui::UICanvasVertical* left_ = nullptr;
    ui::UICanvasVertical* right_ = nullptr;
    ui::UIElement* portrait_ = nullptr;
    std::vector<SheetEntry*> entries_;
    std::string description_;
    std::string currentId_;
    Kind kind_;
};

// CharacterState: retrato, raza, clase, trasfondo, nivel y experiencia, y los estados; "Move Character".
class CharacterScreen : public SheetScreen {
public:
    explicit CharacterScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override { panel_->collectScrollable(out); }

private:
    void setGuiData();

    CharacterSheetPanel* panel_ = nullptr;
    Character* character_ = nullptr;
    const Character* listsOf_ = nullptr;  // de quién son las listas que se enseñan
    DataList descriptors_, conditions_;
    Image portrait_;
    std::string portraitKey_;
    bool dirty_ = true;
};

// AttributeState: atributos principales, habilidades, secundarios, de combate y defensas.
class AttributesScreen : public SheetScreen {
public:
    explicit AttributesScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override { panel_->collectScrollable(out); }

private:
    void setGuiData();

    CharacterSheetPanel* panel_ = nullptr;
    Character* character_ = nullptr;
    const Character* listsOf_ = nullptr;
    std::vector<DataList> lists_;
};

}  // namespace skald
