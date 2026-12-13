#pragma once

#include <functional>
#include <string>
#include <vector>

#include "game/SheetScreen.h"

namespace skald {

class TextSlider;

// SettingsBaseState + SettingsBaseListState (SettingsGameplayState, SettingsDifficulty, SettingsVideo,
// SettingsAudioState, SettingsFontSelectionState): sobre el fondo de los menús, una ficha con las pestañas
// Gameplay, Difficulty, Display, Audio, Controls y Fonts. Cada ajuste es un deslizador (UITextSliderControl, 11
// por página con su barra) con una flecha a cada lado; la descripción es la del que está bajo el puntero.
// Botones: "Exit" (guarda los ajustes y vuelve) y "Reset" (los de fábrica de la pestaña). Los ajustes de
// sistemas que no están portados (CRT, consola, modo nostalgia) no se muestran, y los de la ventana solo en el PC.
class SettingsScreen : public SheetScreen {
public:
    SettingsScreen(Game& game, SheetTab tab);
    Result update(const InputState& input) override;
    const std::vector<SheetTab>& tabSet() const override;

protected:
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    void controllerSideways(int direction) override;  // UITextSliderControl.controllerScrollSideways*

private:
    // GlobalSettings.SettingsCollection.Setting
    struct Item {
        std::string name, description;
        std::function<std::string()> print;   // printState
        std::function<void(int)> increment;   // incrementState
        std::function<std::string()> extra;   // DifficultySelection.getDescription: + la de la dificultad
        std::string fullDescription() const;  // getFullDescriptionAndHeader
    };
    void buildItems();
    void reset();     // SettingsCollection.reset
    void setList();   // createAndPopulateSliderControls: los de la página
    std::string listName() const;
    void setGuiData();

    std::vector<Item> items_;
    std::vector<TextSlider*> sliders_;
    std::vector<int> sliderItems_;  // el ajuste de cada deslizador
    int scrollIndex_ = 0;           // SkaldObjectList.scrollIndex
    int leftScrollIndex_ = -1;
    int hovered_ = -1;              // UITextSliderControl.hoverButton (el ajuste)
    std::string text_;              // mainTextBuffer
};

// SettingsKeyBindingState: en el port los controles no se pueden cambiar; la pestaña los enseña (los botones de
// la Vita o las teclas del PC).
class ControlsScreen : public SheetScreen {
public:
    explicit ControlsScreen(Game& game);
    Result update(const InputState& input) override;
    const std::vector<SheetTab>& tabSet() const override;

protected:
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;

private:
    ui::ListButtons* list_ = nullptr;
};

}  // namespace skald
