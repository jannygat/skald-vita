#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Input.h"
#include "game/SheetFrame.h"
#include "ui/ListButtons.h"

namespace skald {

class Game;
class Gui;
class Character;

// Las pestañas de las fichas del personaje (CharacterInfoStates.setStateSelector), en su orden, y después los
// pasos de la creación de personaje (CharacterBuilderBaseState.setStateSelector).
enum class SheetTab {
    None = -1,
    Character = 0, Attributes, Inventory, Feats, Spells, Abilities,
    Difficulty, ClassEditor, BackgroundEditor, StatsEditor, FeatsCreation, AppearanceEditor,
    CombatLog,  // las listas sueltas (ListSheetBaseState): sin pestañas
    Journal, Quests, Factions,  // JournalInfoState: diario, misiones y facciones, con sus propias pestañas
    SaveMenu, LoadMenu,         // LoadSaveBaseMenuState: guardar y cargar (sobre el fondo de los menús)
    Container,                  // ContainerState: el grupo y un contenedor (o el suelo)
    Trade,                      // TradeState: el grupo y una tienda
    Camp,                       // CampActivityState: actividades, comida y descanso
    PartyManagement,            // PartyManagementState: quién va en el grupo y quién se queda en el campamento
    // SettingsBaseState: los ajustes (sobre el fondo de los menús), con sus propias pestañas
    SettingsGameplay, SettingsDifficulty, SettingsDisplay, SettingsAudio, SettingsControls, SettingsFonts,
    Credits,  // CreditsState: los créditos (sobre el fondo de los menús)
    Crafting  // CraftingState: una mesa de trabajo (recetas, ingredientes y fabricar)
};

// InfoBaseState + StateBase: lo común de las fichas. Cada pestaña es una ficha distinta (como cada estado del
// original), así que al cambiar de pestaña se crea otra, que vuelve a entrar deslizándose desde abajo.
class SheetScreen {
public:
    struct Result {
        enum class Kind {
            Stay, Close, Container, Tab,
            StartGame,      // CharacterCreatorUseCaseMain.ventureForth: empieza la partida
            AbortCreation   // abandonar la creación (getExitState: el menú principal)
        };
        Kind kind = Kind::Stay;
        SheetTab tab = SheetTab::None;
        static Result stay() { return {}; }
        static Result close() { return {Kind::Close, SheetTab::None}; }
        static Result to(SheetTab tab) { return {Kind::Tab, tab}; }
    };

    SheetScreen(Game& game, SheetTab id);
    virtual ~SheetScreen();
    virtual Result update(const InputState& input) = 0;
    ui::UIElement& root() { return frame_->root(); }
    SheetTab id() const { return id_; }
    // StateBase.isCharacterSwapAllowed (las dotes, con rangos sin confirmar, avisan y no dejan).
    virtual bool characterSwapAllowed() { return true; }
    bool stateChangeAllowedPublic() const { return stateChangeAllowed(); }
    // Cambia si algo visible de la ficha ha cambiado desde el tick anterior (para no recomponerla sin motivo).
    uint64_t signature() const { return ui::visualSignature(frame_->root()) ^ (imagesVersion_ * 0x9E3779B97F4A7C15ull); }

    // Las pestañas de la fila de arriba (StateSelector): las del personaje o las del diario.
    virtual const std::vector<SheetTab>& tabSet() const;
    // La pestaña que se ve elegida (el stateId del original: el contenedor es "Inventory").
    virtual SheetTab tabId() const { return id_; }
    static const char* tabName(SheetTab tab);
    static bool isMenuSheet(SheetTab tab);      // las que van sobre el fondo de los menús (guardar, cargar, ajustes...)
    static bool isSettingsSheet(SheetTab tab);  // las de los ajustes

protected:
    // InfoBaseState.testExit + update (con StateBase.update y updateSheetQuickButtons): salir, botones de la
    // ficha, pestañas, teclas rápidas, cambio de personaje y la cruceta del mando. Devuelve false si la ficha
    // se cierra o cambia (con 'result' ya puesto).
    bool updateBase(const InputState& input, Result& result);
    // GUIControl.setMouseToClosestOptionBelow/Above y controllerScrollSideways*: con mando, la cruceta lleva
    // el cursor de opción en opción (las de controllerElements()).
    virtual void navigate(int dRow, int dColumn);
    virtual void collectControllerElements(std::vector<ui::UIElement*>& out) { (void)out; }
    virtual void controllerSideways(int direction) { (void)direction; }  // SheetComplex.controllerScrollSideways*
    virtual void scrollList(bool towardsEnd) { (void)towardsEnd; }      // SheetComplex.scrollLeftBar*
    // La ficha atiende ella la cruceta izquierda/derecha como "filtro anterior/siguiente" (el inventario).
    virtual bool usesFilterKeys() const { return false; }
    // StateBase.setTargetState / clearAndGoToOverland y updateSheetQuickButtons: una ficha puede impedir
    // cerrarse o cambiar de pestaña (las dotes, con rangos sin confirmar) y desactivar las teclas rápidas.
    virtual bool stateChangeAllowed() const { return true; }
    // Las fichas del personaje tienen la fila de pestañas (CharacterInfoStates); las listas sueltas no.
    virtual bool usesTabCarousel() const { return true; }
    virtual bool quickButtonsAllowed() const { return true; }
    // InfoBaseState.testExit: lo que se hace antes de salir con Esc / ○.
    virtual void beforeEscape() {}
    void setMouseToSelectedOption();  // GUIControl.setMouseToSelectedOption: el cursor a (x + 2, y - 6)
    // InfoBaseState.setGUIData: caja marrón (getBuffer), título del mapa y retratos.
    void setBaseGuiData();
    // InfoBaseState.setButtons: "Exit" + opciones y la fila de pestañas.
    void setButtons(const std::vector<std::string>& options, const std::string& exitPrompt = "Exit");

    // Acceso a lo del juego que usan las fichas (DataControl).
    Gui& gui();
    bool controller() const;
    Character* currentPC();
    void changePC(int step);  // DataControl.changePC
    void addPopUp(std::unique_ptr<class PopUp> popUp);

    Game& game_;
    SheetTab id_;
    std::unique_ptr<SheetFrame> frame_;
    int numeric_ = -1;               // botón de la ficha pulsado en este tick (0 = salir)
    int tabPressed_ = -1;            // pestaña pulsada en este tick
    int snapOffsetX_ = 2, snapOffsetY_ = -6;  // dónde se pone el cursor sobre la opción elegida con el mando
    ui::ControllerSelection selection_;
    uint64_t imagesVersion_ = 0;     // súbelo al cambiar el contenido de una imagen propia
    bool allowQuickButtons_ = true;
};

// Crea la ficha de una pestaña.
std::unique_ptr<SheetScreen> makeSheetScreen(Game& game, SheetTab tab);

}  // namespace skald
