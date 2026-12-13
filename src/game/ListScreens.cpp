#include "game/ListScreens.h"

#include <algorithm>

#include "game/Game.h"
#include "game/TextTools.h"

namespace skald {

namespace {
constexpr int kPageSize = 20;  // SkaldObjectList.maxPageSize
}

CombatLogScreen::CombatLogScreen(Game& game) : SheetScreen(game, SheetTab::CombatLog) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetlistbackground", controller(), SheetFrame::Layout::List);
    allowQuickButtons_ = !game.isCombatActive();
    // setLastObjectAsCurrentObject: la última entrada (la barra la vuelve a llevar arriba en el primer tick).
    const int count = static_cast<int>(game.combatLogEntries().entries().size());
    if (count > 0) {
        current_ = count - 1;
        setScrollIndex(count - kPageSize / 2);
    }
    setGuiData();
}

void CombatLogScreen::setScrollIndex(int index) {
    const int count = static_cast<int>(game_.combatLogEntries().entries().size());
    scroll_ = index;
    if (scroll_ < 0) scroll_ = 0;
    else if (scroll_ >= count) scroll_ = count - 1;
}

SheetScreen::Result CombatLogScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;  // (al salir, Game vuelve al turno: CombatPlanning)
    if (!game_.isCombatActive()) return Result::close();
    if (numeric_ == 1) {  // "Clear Log"
        game_.clearCombatLog();
        current_ = -1;
        scroll_ = 0;
    }
    const int count = static_cast<int>(game_.combatLogEntries().entries().size());
    // ListSheetBaseState.update: la entrada pulsada (getObjectByPageIndex) y la barra (que fija la página).
    const int pressed = frame_->listButtonPressed();
    if (pressed != -1 && scroll_ + pressed >= 0 && scroll_ + pressed < count) current_ = scroll_ + pressed;
    const int index = frame_->updateLeftScrollbar(count);
    if (index != -1) setScrollIndex(index);
    setGuiData();
    return Result::stay();
}

void CombatLogScreen::setGuiData() {
    setBaseGuiData();
    setButtons({"Clear Log"});
    const auto& entries = game_.combatLogEntries().entries();
    const int count = static_cast<int>(entries.size());
    const int current = current_ < 0 && count > 0 ? 0 : current_;  // getCurrentObject: la primera si no hay
    std::vector<std::string> names;  // getScrolledStringList (vacía: la página es -1 y el original se salta la lista)
    for (int i = std::max(scroll_, 0); i < scroll_ + kPageSize && i < count; ++i) {
        const std::string& name = entries[static_cast<size_t>(i)].name;
        names.push_back(i == current ? std::string(tags::kYellow) + name + tags::kClose : name);
    }
    frame_->setListButtons(names);
    frame_->setDescription(current >= 0 && current < count ? entries[static_cast<size_t>(current)].content : "");
    frame_->setHeader("Combat Log");
}

void CombatLogScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    if (ui::ListButtons* list = frame_->listButtons()) list->collectScrollable(out);
}

// ---------------------------------------------------------------------------------------------
// JournalInfoState

StoryListScreen::StoryListScreen(Game& game, SheetTab tab) : SheetScreen(game, tab) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetlistbackground", controller(), SheetFrame::Layout::List);
    if (tab == SheetTab::Journal) own_ = game.journal().journalList();
    else if (tab == SheetTab::Quests) own_ = game.quests().questList();
    else game.refreshFactionList();
    setGuiData();
}

const std::vector<SheetTab>& StoryListScreen::tabSet() const {
    static const std::vector<SheetTab> tabs = {SheetTab::Journal, SheetTab::Quests, SheetTab::Factions};
    return tabs;
}

StoryList* StoryListScreen::list() { return id_ == SheetTab::Factions ? &game_.factionList() : &own_; }

SheetScreen::Result StoryListScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    StoryList& l = *list();
    // ListSheetBaseState.update: la entrada pulsada (getObjectByPageIndex) y la barra (que fija la página).
    const int pressed = frame_->listButtonPressed();
    if (pressed != -1 && l.scroll + pressed >= 0 && l.scroll + pressed < l.count()) l.current = l.scroll + pressed;
    const int index = frame_->updateLeftScrollbar(l.count());
    if (index != -1) l.setScrollIndex(index);
    if (id_ == SheetTab::Factions) game_.refreshFactionList();  // (los textos cambian si una se vuelve hostil)
    setGuiData();
    return Result::stay();
}

void StoryListScreen::setGuiData() {
    // JournalInfoState.setGUIData: la lista, solo "Exit" y las pestañas, la cabecera y el texto de la elegida.
    setBaseGuiData();
    StoryList& l = *list();
    const int current = l.currentIndex();
    std::vector<std::string> names;  // getScrolledStringList (vacía: la página es -1 y el original se salta la lista)
    for (int i = std::max(l.scroll, 0); i < l.scroll + kPageSize && i < l.count(); ++i) {
        const std::string& name = l.list.entries()[static_cast<size_t>(i)].listName;
        names.push_back(i == current ? std::string(tags::kYellow) + name + tags::kClose : name);
    }
    frame_->setListButtons(names);
    setButtons({});
    frame_->setHeader(l.name);
    if (l.count() == 0) frame_->setDescription("No entries have been added.");
    else frame_->setDescription(l.list.entries()[static_cast<size_t>(current)].description);
}

void StoryListScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    if (ui::ListButtons* buttons = frame_->listButtons()) buttons->collectScrollable(out);
}

}  // namespace skald
