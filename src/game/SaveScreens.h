#pragma once

#include <string>
#include <vector>

#include "game/SaveGame.h"
#include "game/SheetScreen.h"

namespace skald {

// LoadSaveBaseMenuState (SaveMenuState / LoadMenuState): las partidas de la carpeta en una lista de 20 huecos
// ("--empty--" los libres) sobre el fondo de los menús; a la derecha, la cabecera de la elegida. Un clic elige
// una partida y otro sobre la misma la guarda (encima) o la carga. Botones (✕ ○ □ △): SAVE/OVERWRITE o LOAD,
// Back, Copy, Rename y Delete.
class SaveLoadScreen : public SheetScreen {
public:
    SaveLoadScreen(Game& game, SheetTab tab);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    bool usesTabCarousel() const override { return false; }
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }

private:
    static constexpr int kSlots = 20;
    void setList();                     // getSavePathContent (elegida: la última guardada)
    void setCurrent(int index);         // setCurrentObj
    void save(const std::string& name);  // SaveMenuState.save: crear (nombre propuesto) o sobrescribir
    void load();
    void setGuiData();
    bool saving() const { return id_ == SheetTab::SaveMenu; }

    std::vector<saves::Slot> slots_;
    int current_ = -1;
    std::string text_;  // mainTextBuffer
    bool exit_ = false;
};

}  // namespace skald
