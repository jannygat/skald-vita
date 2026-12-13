#include "game/SheetScreen.h"

#include "game/ListScreens.h"

#include "game/AbilitySheets.h"
#include "game/CharacterSheets.h"
#include "game/CreationScreens.h"
#include "game/FeatsScreen.h"
#include "game/Game.h"
#include "game/InventoryScreen.h"
#include "game/SaveScreens.h"
#include "game/SettingsScreen.h"
#include "game/CreditsScreen.h"

namespace skald {

const std::vector<SheetTab>& SheetScreen::tabSet() const {
    // CharacterInfoStates.setStateSelector
    static const std::vector<SheetTab> tabs = {SheetTab::Character, SheetTab::Attributes, SheetTab::Inventory,
                                               SheetTab::Feats, SheetTab::Spells, SheetTab::Abilities};
    return tabs;
}

const char* SheetScreen::tabName(SheetTab tab) {
    switch (tab) {
        case SheetTab::Character: return "Character";
        case SheetTab::Attributes: return "Attributes";
        case SheetTab::Inventory: return "Inventory";
        case SheetTab::Feats: return "Feats";
        case SheetTab::Spells: return "Spells";
        case SheetTab::Abilities: return "Abilities";
        case SheetTab::Journal: return "Journal";
        case SheetTab::Quests: return "Quests";
        case SheetTab::Factions: return "Factions";
        case SheetTab::SettingsGameplay: return "Gameplay";
        case SheetTab::SettingsDifficulty: return "Difficulty";
        case SheetTab::SettingsDisplay: return "Display";
        case SheetTab::SettingsAudio: return "Audio";
        case SheetTab::SettingsControls: return "Controls";
        case SheetTab::SettingsFonts: return "Fonts";
        default: return "";
    }
}

bool SheetScreen::isMenuSheet(SheetTab tab) {
    switch (tab) {
        case SheetTab::SaveMenu:
        case SheetTab::LoadMenu:
        case SheetTab::SettingsGameplay:
        case SheetTab::SettingsDifficulty:
        case SheetTab::SettingsDisplay:
        case SheetTab::SettingsAudio:
        case SheetTab::SettingsControls:
        case SheetTab::SettingsFonts:
        case SheetTab::Credits: return true;
        default: return false;
    }
}

bool SheetScreen::isSettingsSheet(SheetTab tab) {
    return tab == SheetTab::SettingsGameplay || tab == SheetTab::SettingsDifficulty || tab == SheetTab::SettingsDisplay ||
           tab == SheetTab::SettingsAudio || tab == SheetTab::SettingsControls || tab == SheetTab::SettingsFonts;
}

SheetScreen::SheetScreen(Game& game, SheetTab id) : game_(game), id_(id) {}

SheetScreen::~SheetScreen() = default;

Gui& SheetScreen::gui() { return game_.gui_; }
bool SheetScreen::controller() const { return game_.controllerTexts_; }
Character* SheetScreen::currentPC() { return game_.party_.current(); }
void SheetScreen::changePC(int step) { game_.changePC(step); }
void SheetScreen::addPopUp(std::unique_ptr<PopUp> popUp) { game_.addPopUp(std::move(popUp)); }

bool SheetScreen::updateBase(const InputState& input, Result& result) {
    // InfoBaseState.testExit: Esc (o ○) cierra la ficha.
    if (input.isPressed(Action::Cancel)) {
        beforeEscape();
        if (stateChangeAllowed()) {
            result = Result::close();
            return false;
        }
    }
    // GUIControl.update: el ratón sobre las pestañas, los botones y la barra; los botones del mando.
    frame_->update(input);
    numeric_ = frame_->buttonPressed();
    tabPressed_ = frame_->tabPressed();
    const bool pad = controller();

    // StateBase.setTargetState: si la ficha no deja cambiar, no pasa nada (y se sigue con lo demás).
    auto target = [&](SheetTab tab) {
        if (!stateChangeAllowed()) return true;
        result = tab == SheetTab::None ? Result::close() : Result::to(tab);
        return false;
    };
    // StateBase.updateSheetQuickButtons: la misma tecla de la ficha abierta la cierra. Con mando, △ y □ son
    // botones de la ficha (isControllABXYPressActivated), así que solo cuentan las teclas.
    auto quick = [&](SheetTab tab) { return target(tab == id_ ? SheetTab::None : tab); };
    if (allowQuickButtons_ && quickButtonsAllowed()) {
        if (input.isPressed(Action::Spellbook)) {
            if (!quick(SheetTab::Spells)) return false;
        } else if (input.isPressed(Action::Feats)) {
            if (!quick(SheetTab::Feats)) return false;
        } else if (input.isPressed(Action::Journal) || (pad && input.isPressed(Action::Menu))) {
            if (!quick(SheetTab::Quests)) return false;
        } else if (input.isPressed(Action::LevelUp)) {
            if (!quick(SheetTab::Feats)) return false;
        } else if (input.isPressed(Action::NextCharacter)) {
            if (characterSwapAllowed()) changePC(1);
        } else if (!pad && input.isPressed(Action::CharacterSheet)) {
            if (!quick(SheetTab::Character)) return false;
        } else if (!pad && input.isPressed(Action::Inventory)) {
            if (!quick(SheetTab::Inventory)) return false;
        }
    }
    // InfoBaseState.update
    const std::vector<SheetTab>& tabs = tabSet();
    const int count = static_cast<int>(tabs.size());
    int index = 0;
    while (index < count && tabs[static_cast<size_t>(index)] != tabId()) ++index;
    if (index == count) index = 0;
    if (numeric_ == 0) {
        if (!target(SheetTab::None)) return false;
    } else if (tabPressed_ >= 0 && tabPressed_ < count && usesTabCarousel()) {
        if (!target(tabs[static_cast<size_t>(tabPressed_)])) return false;
    } else if (input.isPressed(Action::TabNext) && usesTabCarousel()) {
        // StateCarousel.getNextState: RB (panel trasero derecho / Alt der.) y Alt izq., dando la vuelta.
        if (!target(tabs[static_cast<size_t>((index + 1) % count)])) return false;
    } else if (input.isPressed(Action::TabPrev) && usesTabCarousel()) {
        if (!target(tabs[static_cast<size_t>((index + count - 1) % count)])) return false;
    } else if (pad) {
        // En la Vita, la cruceta izquierda/derecha es también "filtro anterior/siguiente": la ficha que use los
        // filtros (el inventario) los atiende ella y aquí no se mueve el cursor de lado.
        const bool filterMove = usesFilterKeys() && (input.isPressed(Action::FilterPrev) || input.isPressed(Action::FilterNext));
        if (input.isPressed(Action::Down)) navigate(1, 0);
        else if (input.isPressed(Action::Up)) navigate(-1, 0);
        else if (!filterMove && input.isPressed(Action::Right)) navigate(0, 1);
        else if (!filterMove && input.isPressed(Action::Left)) navigate(0, -1);
    }
    return true;
}

void SheetScreen::navigate(int dRow, int dColumn) {
    std::vector<ui::UIElement*> list;
    collectControllerElements(list);
    if (dRow > 0) {
        if (selection_.canMoveTowardsEnd(list)) selection_.increment(list);
        else scrollList(true);
    } else if (dRow < 0) {
        if (selection_.canMoveTowardsStart()) selection_.decrement(list);
        else scrollList(false);
    } else if (dColumn != 0) {
        controllerSideways(dColumn);
    }
    setMouseToSelectedOption();
}

void SheetScreen::setMouseToSelectedOption() {
    if (!controller()) return;
    std::vector<ui::UIElement*> list;
    collectControllerElements(list);
    if (ui::UIElement* element = selection_.current(list)) {
        game_.requestPointerWarp(element->x() + snapOffsetX_, element->y() + snapOffsetY_);
    }
}

void SheetScreen::setBaseGuiData() {
    // InfoBaseState.setGUIData (el mapa se queda como estaba al abrir la ficha).
    gui().setSecondaryDescription(game_.getBuffer());
    Map& map = game_.map();
    gui().setPrimaryHeader(map.meta() ? map.meta()->title : map.id());
    game_.updatePortraits();
}

void SheetScreen::setButtons(const std::vector<std::string>& options, const std::string& exitPrompt) {
    std::vector<std::string> list{exitPrompt};
    list.insert(list.end(), options.begin(), options.end());
    frame_->setButtons(list);
    if (usesTabCarousel()) {
        std::vector<std::string> names;
        int current = -1;
        for (SheetTab tab : tabSet()) {
            if (tab == tabId()) current = static_cast<int>(names.size());
            names.push_back(tabName(tab));
        }
        frame_->setTabs(names, current);
    } else {
        frame_->setTabs({}, -1);
    }
}

std::unique_ptr<SheetScreen> makeSheetScreen(Game& game, SheetTab tab) {
    switch (tab) {
        case SheetTab::Character: return std::make_unique<CharacterScreen>(game);
        case SheetTab::Attributes: return std::make_unique<AttributesScreen>(game);
        case SheetTab::Inventory: return std::make_unique<InventoryScreen>(game);
        case SheetTab::Feats: return std::make_unique<FeatsScreen>(game);
        case SheetTab::Spells: return std::make_unique<SpellsScreen>(game);
        case SheetTab::Abilities: return std::make_unique<AbilitiesScreen>(game);
        case SheetTab::Difficulty: return std::make_unique<DifficultyScreen>(game);
        case SheetTab::ClassEditor:
        case SheetTab::BackgroundEditor: return std::make_unique<FeatureChoiceScreen>(game, tab);
        case SheetTab::StatsEditor: return std::make_unique<StatsScreen>(game);
        case SheetTab::FeatsCreation: return std::make_unique<FeatsCreationScreen>(game);
        case SheetTab::AppearanceEditor: return std::make_unique<AppearanceScreen>(game);
        case SheetTab::CombatLog: return std::make_unique<CombatLogScreen>(game);
        case SheetTab::Journal:
        case SheetTab::Quests:
        case SheetTab::Factions: return std::make_unique<StoryListScreen>(game, tab);
        case SheetTab::SaveMenu:
        case SheetTab::LoadMenu: return std::make_unique<SaveLoadScreen>(game, tab);
        case SheetTab::Container: return std::make_unique<ContainerScreen>(game);
        case SheetTab::Trade: return std::make_unique<TradeScreen>(game);
        case SheetTab::Camp: return std::make_unique<CampScreen>(game);
        case SheetTab::PartyManagement: return std::make_unique<PartyManagementScreen>(game);
        case SheetTab::SettingsGameplay:
        case SheetTab::SettingsDifficulty:
        case SheetTab::SettingsDisplay:
        case SheetTab::SettingsAudio:
        case SheetTab::SettingsFonts: return std::make_unique<SettingsScreen>(game, tab);
        case SheetTab::SettingsControls: return std::make_unique<ControlsScreen>(game);
        case SheetTab::Credits: return std::make_unique<CreditsScreen>(game);
        case SheetTab::Crafting: return std::make_unique<CraftingScreen>(game);
        default: return nullptr;
    }
}

}  // namespace skald
