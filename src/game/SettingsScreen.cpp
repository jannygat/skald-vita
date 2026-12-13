#include "game/SettingsScreen.h"

#include <cmath>

#include "game/Audio.h"
#include "game/DataList.h"
#include "game/Game.h"
#include "game/Settings.h"
#include "game/TextSlider.h"
#include "game/TextTools.h"
#include "ui/Glyphs.h"

namespace skald {

namespace {

constexpr int kPageSize = 11;  // SettingsBaseListState: list.setMaxPageSize(11)

const std::vector<SheetTab>& settingsTabs() {
    // SettingsBaseState.setStateSelector
    static const std::vector<SheetTab> tabs = {SheetTab::SettingsGameplay, SheetTab::SettingsDifficulty, SheetTab::SettingsDisplay,
                                               SheetTab::SettingsAudio,    SheetTab::SettingsControls,   SheetTab::SettingsFonts};
    return tabs;
}

// CarouselSetting / NumericCarouselSetting.boundState: da la vuelta.
int wrap(int value, int min, int max) {
    if (value > max) return min;
    if (value < min) return max;
    return value;
}

// VolumeControl.printVolumeString
std::string printVolume(float volume) {
    const int percent = static_cast<int>(std::nearbyint(volume * 100.0f));
    return percent <= 0 ? std::string("Muted") : std::to_string(percent) + "%";
}

// VolumeControl.adjustVolume: ±0,2 sin salirse de 0-1, y el clic.
void adjustVolume(float& volume, int step) {
    volume += step < 0 ? -0.2f : 0.2f;
    if (volume < 0.0f) volume = 0.0f;
    else if (volume > 1.0f) volume = 1.0f;
    audio::playButtonClick();
}

void applyVolumes() {
    if (AudioControl* a = audio::control()) {
        a->setMusicVolume(settings().audio.music);
        a->setSoundVolume(settings().audio.sound);
    }
}

}  // namespace

std::string SettingsScreen::Item::fullDescription() const {
    return DataList::fullDescription(name, extra ? description + "\n" + extra() : description);
}

SettingsScreen::SettingsScreen(Game& game, SheetTab tab) : SheetScreen(game, tab) {
    // GUIControlSettings: SheetComplexSettings con el fondo según el color de fondo del texto.
    static const char* const kBackgrounds[3] = {"settingsbackgroundlight", "settingsbackgroundbrown", "settingsbackgroundblack"};
    const int background = settings().fonts.textBackground;
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), kBackgrounds[background >= 0 && background < 3 ? background : 0],
                                          controller(), SheetFrame::Layout::Settings);
    snapOffsetX_ = 4;  // GUIControlSettings.setMouseToSelectedOption
    snapOffsetY_ = -4;
    allowQuickButtons_ = false;
    buildItems();
    setList();
    setGuiData();
}

const std::vector<SheetTab>& SettingsScreen::tabSet() const { return settingsTabs(); }

void SettingsScreen::buildItems() {
    // GlobalSettings.*.initialize: los ajustes de cada colección, en su orden.
    items_.clear();
    Settings& s = settings();
    auto boolItem = [&](const char* name, const char* description, bool& value) {
        bool* v = &value;
        items_.push_back({name, description, [v] { return std::string(*v ? "Enabled" : "Disabled"); }, [v](int) { *v = !*v; }, nullptr});
    };
    auto carousel = [&](const char* name, const char* description, int& value, std::vector<std::string> alternatives) {
        int* v = &value;
        const int last = static_cast<int>(alternatives.size()) - 1;
        items_.push_back({name, description,
                          [v, alternatives] {
                              return *v >= 0 && *v < static_cast<int>(alternatives.size()) ? alternatives[static_cast<size_t>(*v)] : "";
                          },
                          [v, last](int i) { *v = wrap(*v + i, 0, last); }, nullptr});
    };
    auto numbered = [&](const char* name, const char* description, int& value, int count, const char* prefix) {
        int* v = &value;  // ColorSetting ("Color N") / FontTypeSetting ("Font N")
        const std::string p = prefix;
        items_.push_back({name, description, [v, p] { return p + " " + std::to_string(*v + 1); },
                          [v, count](int i) { *v = wrap(*v + i, 0, count - 1); }, nullptr});
    };
    auto numeric = [&](const char* name, const char* description, int& value, int max, int min) {
        int* v = &value;
        items_.push_back({name, description, [v] { return std::to_string(*v); }, [v, min, max](int i) { *v = wrap(*v + i, min, max); },
                          nullptr});
    };

    switch (id_) {
        case SheetTab::SettingsGameplay: {
            Settings::Gameplay& g = s.gameplay;
            boolItem("Enter Map Auto Save", "The game will auto save whenever you enter a new map.", g.autoSaveOnEnterMap);
            boolItem("Rest Auto Save", "The game will auto save whenever you make camp.", g.autoSaveOnRest);
            boolItem("Tactical Icons Always On",
                     "The degree to which the game shows tactical symbols and a grid during combat.\n\nIf set to true, the game will "
                     "automatically show tactical icons during the planning state.\n\nIf set to false, the tactical icons will only "
                     "show when holding down SHIFT.",
                     g.tacticalIcons);
            boolItem("Tactical Grid", "Whether or not the game shows a grid along with the tactical icons when activated during combat.",
                     g.tacticalGrid);
            boolItem("Show Stealth Info",
                     "Setting this to Enabled will show a tooltip box containing info on light levels and stealth modifiers for tiles "
                     "when you right click them.",
                     g.stealthInfo);
            carousel("Combat Pop-Up Length",
                     "This adjusts how long the on-screen combat pop-up text lingers.\n\nNote that a turn does not progress until all "
                     "the character’s pop-up text is gone, so adjusting this number will also adjust how quickly combat turns pass.",
                     g.combatPopUp, {"Fast", "Normal", "Slow", "Very Slow"});
            carousel("Tutorials", "The degree to which you want the game to offer gameplay tutorials during play.", g.tutorials,
                     {"None", "Some", "Extensive"});
            numeric("Controller Sensitivity", "The sensitivity of the joystick used for moving the cursor when using a controller.",
                    g.controllerSensitivity, 4, 1);
            if (game_.data().isDeluxeEdition()) {
                carousel("DELUXE: Dice Animation", "The skin of the dice being rolled during skill-tests.", g.diceAnimation,
                         {"White - Pips", "White - Roman", "Blue - Pips", "Blue - Roman", "Red - Pips", "Red - Roman"});
            }
            break;
        }
        case SheetTab::SettingsDifficulty: {
            // DifficultySelection: CUSTOM y las de los datos (empieza en Normal).
            Game* g = &game_;
            items_.push_back({"Difficulty", "The current difficulty of the game.",
                              [g] {
                                  const DifficultyDef* d = g->difficulty();
                                  return d ? d->title : std::string("CUSTOM");
                              },
                              [g](int i) { g->setDifficultyLevel(g->difficultyLevel() + i); },
                              [g] {
                                  const DifficultyDef* d = g->difficulty();
                                  return d ? d->description : std::string("Custom difficulty.");
                              }});
            // Difficulty*Setting: muestran el valor de la dificultad en juego; cambiarlos pasa a la personalizada
            // (DifficultySelection.forceCustomDifficulty) y cambia el valor de esta.
            auto forceCustom = [g] {
                if (g->difficultyLevel() != 0) {
                    g->addPopUpOK(
                        "You're trying to edit the difficulty so the difficulty options are now being set to the ‘CUSTOM’ "
                        "values.\n\nThe custom difficulty will be saved and you can toggle back and forth between ‘CUSTOM’ "
                        "difficulty and the pre-set difficulties any time. ");
                    g->setDifficultyLevel(0);
                }
            };
            for (const DifficultySettingDef& def : difficultySettingDefs()) {
                Item item;
                item.name = def.name;
                item.description = def.description;
                if (def.boolean) {
                    bool DifficultyDef::*flag = def.flag;
                    item.print = [g, flag] { return std::string(settings().difficultyValues(g->data()).*flag ? "Enabled" : "Disabled"); };
                    item.increment = [forceCustom, flag](int) {
                        forceCustom();
                        bool& v = settings().difficulty.custom.*flag;
                        v = !v;
                    };
                } else {
                    int DifficultyDef::*number = def.number;
                    item.print = [g, number] { return std::to_string(settings().difficultyValues(g->data()).*number); };
                    item.increment = [forceCustom, number](int i) {
                        forceCustom();
                        int& v = settings().difficulty.custom.*number;
                        v = wrap(v + i, -10, 10);
                    };
                }
                items_.push_back(std::move(item));
            }
            break;
        }
        case SheetTab::SettingsDisplay: {
            Settings::Display& d = s.display;
#ifndef __vita__
            // ScreenModeSettings, WindowScaleSetting y VSyncSettings: los aplica la plataforma del PC.
            items_.push_back({"Screen Mode", "Allows the game to be played in full screen or windowed mode.",
                              [&d] { return std::string(d.fullScreen ? "Full" : "Windowed"); }, [&d](int) { d.fullScreen = !d.fullScreen; },
                              nullptr});
            numeric("Windowed Mode Scale", "The scale of the window when run in Window mode.", d.windowScale, 4, 1);
            items_.push_back({"VSync", "VSync prevents artifacts such as screen tearing.", [&d] { return std::string(d.vsync ? "On" : "Off"); },
                              [&d](int) { d.vsync = !d.vsync; }, nullptr});
#endif
            boolItem("Fancy Lighting",
                     "If enabled it will use the game’s blended lighting system. This is the intended experience.\n\nThis feature "
                     "should only be disabled if you experience performance issues.",
                     d.fancyLighting);
            boolItem("Weather Effects",
                     "If enabled the game will render weather effects like fog and rain.\n\nDisabling this option may increase "
                     "performance.",
                     d.weatherEffects);
            boolItem("Screen Shaking", "Whether or not to allow the screen-shake visual effect.", d.screenShake);
            break;
        }
        case SheetTab::SettingsAudio: {
            Settings::Audio& a = s.audio;
            items_.push_back({"Music Volume", "The volume of the soundtrack.", [&a] { return printVolume(a.music); },
                              [&a](int i) {
                                  adjustVolume(a.music, i);
                                  applyVolumes();
                              },
                              nullptr});
            items_.push_back({"Sound FX Volume", "The volume of the sound effects.", [&a] { return printVolume(a.sound); },
                              [&a](int i) {
                                  adjustVolume(a.sound, i);
                                  applyVolumes();
                              },
                              nullptr});
            break;
        }
        case SheetTab::SettingsFonts: {
            Settings::Fonts& f = s.fonts;
            const char* sample = "\n\n”This is what a quote looks like.”";
            static std::string descriptions[6];
            descriptions[0] = std::string("The font used for most descriptions.") + sample;
            descriptions[1] = std::string("The color of the main descriptive text.") + sample;
            descriptions[2] = std::string("The color of the main descriptive text that is displayed in quotation marks.") + sample;
            descriptions[3] = std::string("The color of the main descriptive text's drop-down shadow.") + sample;
            descriptions[4] = std::string("Draws an outline around the letters instead of a drop-down shadow.") + sample;
            descriptions[5] = std::string("The color of certain UI-elements behind text. Adjust this to increase the contrast between "
                                          "text and background.") + sample;
            const int fontColors = static_cast<int>(game_.data().colorIds("font").size());
            const int shadowColors = static_cast<int>(game_.data().colorIds("fontShadow").size());
            numbered("Description Font", descriptions[0].c_str(), f.descriptionFont, 4, "Font");
            numbered("Description Color", descriptions[1].c_str(), f.descriptionColor, fontColors, "Color");
            numbered("Quote Color", descriptions[2].c_str(), f.quoteColor, fontColors, "Color");
            numbered("Description Shadow", descriptions[3].c_str(), f.shadowColor, shadowColors, "Color");
            boolItem("Draw Outline", descriptions[4].c_str(), f.outlineShadow);
            carousel("Text Background Color", descriptions[5].c_str(), f.textBackground, {"Classic", "Dark", "Black"});
            break;
        }
        default: break;
    }
}

void SettingsScreen::reset() {
    // SettingsCollection.reset -> initialize: los de fábrica (el volumen vuelve a 1 al crear sus ajustes).
    Settings& s = settings();
    switch (id_) {
        case SheetTab::SettingsGameplay: s.resetGameplay(); break;
        case SheetTab::SettingsDifficulty: s.resetDifficulty(); break;
        case SheetTab::SettingsDisplay: s.resetDisplay(); break;
        case SheetTab::SettingsAudio:
            s.resetAudio();
            applyVolumes();
            break;
        case SheetTab::SettingsFonts: s.resetFonts(); break;
        default: break;
    }
    game_.settingsChanged();
}

std::string SettingsScreen::listName() const {
    // SettingsCollection.getName (DifficultySettings.getListName: con el nombre de la dificultad).
    switch (id_) {
        case SheetTab::SettingsGameplay: return "Gameplay Settings";
        case SheetTab::SettingsDifficulty: {
            const DifficultyDef* d = game_.difficulty();
            return "Difficulty Settings: " + (d ? d->title : std::string("CUSTOM"));
        }
        case SheetTab::SettingsDisplay: return "Display Settings";
        case SheetTab::SettingsAudio: return "Audio Settings";
        case SheetTab::SettingsFonts: return "Font Settings";
        default: return "";
    }
}

void SettingsScreen::setList() {
    // SettingsBaseListState.setList: UITextSliderControl (118 px, centrado arriba) con los de la página.
    ui::UICanvasVertical& left = frame_->leftColumn();
    left.clearElements();
    left.setHeight(215);
    auto control = std::make_unique<ui::UICanvasVertical>(0, 0, 118, 0);
    control->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    control->padding.top = 0;
    sliders_.clear();
    sliderItems_.clear();
    const int count = static_cast<int>(items_.size());
    for (int i = scrollIndex_; i < scrollIndex_ + kPageSize && i < count; ++i) {
        const Item& item = items_[static_cast<size_t>(i)];
        auto slider = std::make_unique<TextSlider>(game_.assets(), game_.data(), item.name, std::vector<std::string>{}, control->baseWidth(),
                                                   "", 0);
        slider->setValueText(item.print());
        sliders_.push_back(control->addNew(std::move(slider)));
        sliderItems_.push_back(i);
    }
    left.add(std::move(control));
    frame_->root().alignElements();
    hovered_ = -1;
    selection_.clear();
}

void SettingsScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    // UITextSliderControl.getScrollableElements: la flecha elegida de cada deslizador.
    for (TextSlider* s : sliders_) out.push_back(s->controllerButton());
}

void SettingsScreen::controllerSideways(int direction) {
    for (TextSlider* s : sliders_) s->setControllerToPlus(direction > 0);
}

SheetScreen::Result SettingsScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;  // Esc / ○ / "Exit" (Game guarda los ajustes) y las pestañas
    // SettingsBaseState.updateScrollBar: la barra elige el primero de la página.
    const int count = static_cast<int>(items_.size());
    const int index = frame_->updateLeftScrollbar(count);
    if (leftScrollIndex_ != index) {
        leftScrollIndex_ = index;
        if (index != -1) {
            scrollIndex_ = index < 0 ? 0 : (index >= count ? count - 1 : index);  // SkaldObjectList.setScrollIndex
            if (scrollIndex_ < 0) scrollIndex_ = 0;
            setList();
        }
    }
    // SettingsBaseListState.update: "Reset" y la descripción del que estaba bajo el puntero.
    if (numeric_ == 1) {
        reset();
        setList();
    }
    if (hovered_ >= 0 && hovered_ < count) text_ = items_[static_cast<size_t>(hovered_)].fullDescription();
    else text_.clear();
    setGuiData();
    // SettingsFontSelectionState / SettingsVideo: la descripción con la letra y el fondo de ahora.
    if (id_ == SheetTab::SettingsFonts || id_ == SheetTab::SettingsDisplay) frame_->updateDescriptionFontData();
    return Result::stay();
}

void SettingsScreen::setGuiData() {
    // SettingsBaseState.setGUIData + SettingsBaseListState.setGUIData: el texto, la cabecera, las pestañas, los
    // deslizadores (UITextSliderControl.update) y los botones.
    frame_->setDescription(text_);  // (vacío no cambia nada: se queda la última descripción)
    frame_->setHeader(listName());
    hovered_ = -1;
    bool changed = false;
    for (size_t i = 0; i < sliders_.size(); ++i) {
        const Item& item = items_[static_cast<size_t>(sliderItems_[i])];
        if (const int step = sliders_[i]->updateStep(); step != 0) {
            item.increment(step);
            changed = true;
        }
        if (sliders_[i]->getHover()) hovered_ = sliderItems_[i];
    }
    if (changed) game_.settingsChanged();
    for (size_t i = 0; i < sliders_.size(); ++i) sliders_[i]->setValueText(items_[static_cast<size_t>(sliderItems_[i])].print());
    setButtons({"Reset"});
}

// ---------------------------------------------------------------------------------------------
// ControlsScreen (SettingsKeyBindingState)

ControlsScreen::ControlsScreen(Game& game) : SheetScreen(game, SheetTab::SettingsControls) {
    static const char* const kBackgrounds[3] = {"settingsbackgroundlight", "settingsbackgroundbrown", "settingsbackgroundblack"};
    const int background = settings().fonts.textBackground;
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), kBackgrounds[background >= 0 && background < 3 ? background : 0],
                                          controller(), SheetFrame::Layout::Settings);
    allowQuickButtons_ = false;
    // SheetComplexSettings.getListButtons: 25 botones (149 - 5 de ancho, 215 de alto, tabulador a 90).
    auto list = std::make_unique<ui::ListButtons>(game.assets(), game.data().font("FON_TinyFont"), 149 - 5, 215);
    list->padding.top = 10;
    list->setTabWidth(90);
    list_ = frame_->leftColumn().addNew(std::move(list));
    std::vector<std::string> lines;
    auto add = [&](const std::string& action, const std::string& keys) { lines.push_back(action + ":\t" + tags::kWhite + keys + tags::kClose); };
    if (controller()) {
        const std::string cross = ui::glyphText(ui::kGlyphCross), circle = ui::glyphText(ui::kGlyphCircle);
        const std::string square = ui::glyphText(ui::kGlyphSquare), triangle = ui::glyphText(ui::kGlyphTriangle);
        add("Move / Select", "D-Pad");
        add("Move (Alt.)", "L. Stick");
        add("Use / Confirm", cross + " or R");
        add("Back / Menu", circle);
        add("Inventory", square);
        add("Character", triangle);
        add("Journal", "START");
        add("Quick Save", "SELECT");
        add("Statistics", "Hold SELECT");
        add("Cursor", "R. Stick");
        add("Left Click", "L or Tap");
        add("Right Click", "Hold Tap");
        add("Sheet R. Click", "R");
        add("Next Character", "Rear Left");
        add("Next Tab", "Rear Right");
        add("Next Target", "Rear Left");
        add("Inv. Filters", "D-Pad L/R");
    } else {
        add("Move", "Arrows");
        add("Move (Alt.)", "WASD");
        add("Use / Confirm", "Space");
        add("Confirm (Alt.)", "Enter");
        add("Back / Menu", "Escape");
        add("Inventory", "I, E");
        add("Character", "C");
        add("Feats", "F, L");
        add("Spellbook", "G");
        add("Journal", "J");
        add("Next Character", "N, Q");
        add("Next Tab", "Right Alt");
        add("Previous Tab", "Left Alt");
        add("Quick Save", "F5");
        add("Quick Load", "F9");
        add("Statistics", "F3");
    }
    list_->setButtons(lines, false);
    frame_->root().alignElements();
    frame_->setHeader("Key Bindings");
    frame_->setDescription("\n\n\nThe controls of this port cannot be reassigned.\n\n");
    setButtons({});
}

const std::vector<SheetTab>& ControlsScreen::tabSet() const { return settingsTabs(); }

void ControlsScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    if (list_) list_->collectScrollable(out);
}

SheetScreen::Result ControlsScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    if (list_) list_->update();
    return Result::stay();
}

}  // namespace skald
