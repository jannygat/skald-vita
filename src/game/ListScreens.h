#pragma once

#include <string>
#include <vector>

#include "game/Quests.h"
#include "game/SheetScreen.h"

namespace skald {

// CombatLogState (ListSheetBaseState con GUIControlLog): el registro del combate. A la izquierda la lista de
// entradas (20 por página, la elegida en amarillo) con su barra; a la derecha el texto de la elegida; botones
// "Exit" y "Clear Log". Se abre con el botón 8 del combate.
class CombatLogScreen : public SheetScreen {
public:
    explicit CombatLogScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    bool usesTabCarousel() const override { return false; }

private:
    void setGuiData();
    void setScrollIndex(int index);  // SkaldObjectList.setScrollIndex
    int current_ = -1;  // la entrada elegida (SkaldObjectList.currentObject; -1 = la primera)
    int scroll_ = 0;
};

// JournalInfoState (JournalState, QuestState, FactionsState): el diario, las misiones y las facciones. A la
// izquierda la lista (20 por página, la elegida en amarillo) con su barra; a la derecha el texto de la elegida;
// pestañas Journal / Quests / Factions. Se abre con J o START (getPressedJournalKey) y con el botón 5 de la fila
// de acciones (siempre en las misiones).
class StoryListScreen : public SheetScreen {
public:
    StoryListScreen(Game& game, SheetTab tab);
    Result update(const InputState& input) override;
    const std::vector<SheetTab>& tabSet() const override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;

private:
    void setGuiData();
    StoryList* list();  // la de las facciones es del juego (FactionControl: se conserva la elegida)
    StoryList own_;
};

}  // namespace skald
