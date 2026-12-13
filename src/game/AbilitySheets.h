#pragma once

#include <string>
#include <vector>

#include "game/CharacterSheets.h"
#include "game/SheetScreen.h"

namespace skald {

class AbilityGrid;

// SpellsState: el grimorio. Arriba a la izquierda los atributos mágicos (los que no son 0), debajo los
// hechizos que conoce (con candado los que ahora no puede lanzar) y a la derecha sus escuelas de magia.
class SpellsScreen : public SheetScreen {
public:
    explicit SpellsScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override { panel_->collectScrollable(out); }

private:
    void build();  // UISpellBookSheet.addEntries (se rehace al cambiar de personaje)
    void setGuiData();

    CharacterSheetPanel* panel_ = nullptr;
    AbilityGrid* grid_ = nullptr;
    Character* character_ = nullptr;
    const Character* builtFor_ = nullptr;
    const Character* listsOf_ = nullptr;
    std::vector<const AbilityDef*> spells_;
    DataList magic_, schools_;
    const AbilityDef* current_ = nullptr;
};

// AbilitiesState: las habilidades del personaje en tres rejillas: maniobras, activadas y pasivas.
class AbilitiesScreen : public SheetScreen {
public:
    explicit AbilitiesScreen(Game& game);
    Result update(const InputState& input) override;

private:
    void build();  // UIAbilitySheet.addEntries
    void setGuiData();

    CharacterSheetPanel* panel_ = nullptr;
    Character* character_ = nullptr;
    const Character* builtFor_ = nullptr;
    struct Section {
        AbilityGrid* grid = nullptr;
        std::vector<const AbilityDef*> list;
    };
    std::vector<Section> sections_;
    const AbilityDef* current_ = nullptr;
};

}  // namespace skald
