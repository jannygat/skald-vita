#include "game/SaveScreens.h"

#include <algorithm>
#include <ctime>

#include "game/DataList.h"
#include "game/Game.h"
#include "game/PopUps.h"
#include "game/TextTools.h"

namespace skald {

SaveLoadScreen::SaveLoadScreen(Game& game, SheetTab tab) : SheetScreen(game, tab) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetlistbackground", controller(), SheetFrame::Layout::List);
    frame_->setPadMap(SheetFrame::PadMap::ABXY);  // setNumericButtonsAsABXY
    allowQuickButtons_ = false;
    setList();
    setGuiData();
}

void SaveLoadScreen::setList() {
    // SkaldSaveControl.getSavePathContent: una SkaldObjectList ordenada por nombre. Queda elegida la última
    // guardada; si no está, la última añadida (la última de la carpeta).
    slots_ = saves::list(game_.saveDirectory());
    std::stable_sort(slots_.begin(), slots_.end(), [](const saves::Slot& a, const saves::Slot& b) { return text::cultureLess(a.name, b.name); });
    current_ = slots_.empty() ? -1 : static_cast<int>(slots_.size()) - 1;
    const std::string last = saves::lastSaved(game_.saveDirectory());
    for (size_t i = 0; i < slots_.size(); ++i) {
        if (slots_[i].name == last) current_ = static_cast<int>(i);
    }
    if (current_ >= 0) setCurrent(current_);
}

void SaveLoadScreen::setCurrent(int index) {
    current_ = index;
    if (current_ >= 0 && current_ < static_cast<int>(slots_.size())) {
        const saves::Slot& s = slots_[static_cast<size_t>(current_)];
        text_ = DataList::fullDescription(s.name, s.header);  // getFullDescriptionAndHeader
    }
}

void SaveLoadScreen::save(const std::string& name) {
    Game* g = &game_;
    if (name.empty()) {
        // PopUpCreateSave con el nombre propuesto: "SaveN <protagonista> MM.dd.yy HH.mm.ss" (printSaveName).
        char stamp[32] = {};
        const std::time_t now = std::time(nullptr);
        if (const std::tm* t = std::localtime(&now)) std::strftime(stamp, sizeof(stamp), "%m.%d.%y %H.%M.%S", t);
        const Character* main = g->party().mainCharacter();
        const std::string proposed =
            "Save" + std::to_string(slots_.size() + 1) + " " + (main ? main->name() : std::string()) + " " + stamp;
        PopUpSaveName::Hooks hooks;
        hooks.popUpOK = [g](const std::string& text) { g->addPopUpOK(text); };
        hooks.textInput = [g](bool on) { g->requestTextInput(on); };
        hooks.screenKeyboard = game_.screenKeyboard();
        hooks.validName = [](const std::string& n) { return saves::isValidName(n); };
        hooks.done = [this, g](const std::string& n) {  // SaveMenuState.createSave
            g->saveGame(n);
            exit_ = true;
        };
        addPopUp(std::make_unique<PopUpSaveName>(game_.assets(), game_.data(), proposed, false, hooks));
        return;
    }
    // PopUpSaveOverwrite
    const std::string text = "Are you sure you want to overwrite the following save:\n\n" + std::string(tags::kCyan) + name + "</color>";
    addPopUp(std::make_unique<PopUpYesNo>(game_.assets(), game_.data(), text, [this, g, name](bool yes) {
        if (!yes) return;
        g->saveGame(name);  // LoadSaveBaseMenuState.overwrite
        exit_ = true;
    }));
}

void SaveLoadScreen::load() {
    // LoadMenuState.load (DataControl.gameLoad: aquí se crea un juego nuevo que la carga).
    if (current_ < 0 || current_ >= static_cast<int>(slots_.size())) return;
    game_.requestLoad(slots_[static_cast<size_t>(current_)].name);
}

SheetScreen::Result SaveLoadScreen::update(const InputState& input) {
    if (exit_) return Result::close();
    frame_->update(input);
    numeric_ = frame_->buttonPressed();
    // BaseMenuState: con la cruceta, el cursor de opción en opción.
    if (controller()) {
        if (input.isPressed(Action::Down)) navigate(1, 0);
        else if (input.isPressed(Action::Up)) navigate(-1, 0);
    }
    // NestedMenuState.update: Esc / ○ sale.
    if (input.isPressed(Action::Cancel) && numeric_ < 0) return Result::close();
    const bool hasCurrent = current_ >= 0 && current_ < static_cast<int>(slots_.size());
    const std::string currentName = hasCurrent ? slots_[static_cast<size_t>(current_)].name : "";
    const std::string dir = game_.saveDirectory();
    // LoadSaveBaseMenuState.update
    if (numeric_ == 1) return Result::close();
    if (numeric_ == 2 && hasCurrent) {
        saves::copy(dir, currentName);
        setList();
    } else if (numeric_ == 3 && hasCurrent) {
        Game* g = &game_;
        PopUpSaveName::Hooks hooks;
        hooks.popUpOK = [g](const std::string& text) { g->addPopUpOK(text); };
        hooks.textInput = [g](bool on) { g->requestTextInput(on); };
        hooks.screenKeyboard = game_.screenKeyboard();
        hooks.validName = [](const std::string& n) { return saves::isValidName(n); };
        hooks.done = [this, dir, currentName](const std::string& n) {  // PopUpSaveRename
            saves::rename(dir, currentName, n);
            setList();
        };
        addPopUp(std::make_unique<PopUpSaveName>(game_.assets(), game_.data(), currentName, true, hooks));
    } else if (numeric_ == 4 && hasCurrent) {
        // PopUpSaveDelete (con la etiqueta de cierre de color mal escrita, como en el original).
        const std::string text = "Are you sure you want to delete the following save:\n\n" + std::string(tags::kCyan) + currentName + " </ color > ";
        addPopUp(std::make_unique<PopUpYesNo>(game_.assets(), game_.data(), text, [this, dir, currentName](bool yes) {
            if (!yes) return;
            saves::remove(dir, currentName);  // LoadSaveBaseMenuState.delete
            setList();
        }));
    }
    // SaveMenuState / LoadMenuState: la lista y el primer botón.
    const int pressed = frame_->listButtonPressed();
    const int count = static_cast<int>(slots_.size());
    if (pressed != -1 && pressed < kSlots) {
        if (saving()) {
            if (pressed >= count) save("");
            else if (pressed == current_) save(slots_[static_cast<size_t>(pressed)].name);
            else setCurrent(pressed);
        } else if (pressed < count) {
            if (pressed == current_) load();
            else setCurrent(pressed);
        } else {
            text_ = "An empty save-slot.";
        }
    } else if (numeric_ == 0) {
        if (saving()) save(hasCurrent ? currentName : "");
        else load();
    }
    setGuiData();
    return Result::stay();
}

void SaveLoadScreen::setGuiData() {
    // LoadSaveBaseMenuState.setGUIData: descripción, botones, lista (20 huecos) y la cabecera.
    frame_->setDescription(text_);
    const bool hasCurrent = current_ >= 0 && current_ < static_cast<int>(slots_.size());
    if (saving()) frame_->setButtons({hasCurrent ? "OVERWRITE" : "SAVE", "Back", "Copy", "Rename", "Delete"});
    else frame_->setButtons({"LOAD", "Back", "Copy", "Rename", "Delete"});
    frame_->setTabs({}, -1);
    std::vector<std::string> names;  // buildOptionList: getScrolledStringList y "--empty--" hasta 20
    for (int i = 0; i < static_cast<int>(slots_.size()) && i < kSlots; ++i) {
        const std::string& name = slots_[static_cast<size_t>(i)].name;
        names.push_back(i == current_ ? std::string(tags::kYellow) + name + tags::kClose : name);
    }
    while (static_cast<int>(names.size()) < kSlots) names.push_back("--empty--");
    frame_->setListButtons(names);
    frame_->setHeader(saving() ? "Save Game" : "Load Game");
}

void SaveLoadScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    if (ui::ListButtons* buttons = frame_->listButtons()) buttons->collectScrollable(out);
}

}  // namespace skald
