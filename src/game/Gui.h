#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "core/Input.h"
#include "game/AbilityGrid.h"
#include "game/Barks.h"
#include "game/GameData.h"
#include "game/MapEffects.h"
#include "game/PopUps.h"
#include "game/Tooltip.h"
#include "ui/UITextBlock.h"

namespace skald {

class Character;

// Retrato de un personaje para la columna de la derecha (PortraitTools / Character.getPortrait).
struct PortraitInfo {
    std::string portraitPath;  // images/portraits/<portraitPath> ("Black" si no tiene)
    float vitality = 1.0f, wounds = 1.0f, attunement = 1.0f;  // fracción de cada barra
    std::string icon;  // images/guiicons/portraiticons/<icon> en la esquina ("" = ninguno)
    int subImage = 0;  // Character.getPortrait: 0 normal, 1 herido, 2 dormido, 3 con un estado malo, 4 fuera de combate
    std::vector<std::string> extraIcons;  // iconos de los estados y de la recarga (tras el de subir de nivel)
};

// Botón de la fila de acciones del mapa (UIImageCombatButtonControl.ButtonData).
struct ActionButton {
    std::string icon;  // images/guiicons/combatmenubuttons/<icon>
    std::string hoverText;
};

// La interfaz que rodea al mapa (GUIControl / GUIControlOverland): marco, título, retratos, caja de
// descripción, fila de acciones y botón de menú. Se dibuja encima del mapa ya presentado en pantalla.
class Gui {
public:
    enum class Mode { Overland, Scene, Sheet, Combat, Menu };

    Gui(Assets& assets, const GameData& data);

    // GUIControlOverland o GUIControlScene: qué piezas se dibujan.
    void setMode(Mode mode);
    Mode mode() const { return mode_; }
    // Ventanas emergentes (se dibujan encima de todo). Llamar a markDirty() si cambian.
    void setPopUps(PopUpQueue* popUps) { popUps_ = popUps; }
    // Descripción emergente (se dibuja encima de las ventanas). Llamar a markDirty() si cambia.
    void setTooltip(Tooltip* tooltip) { tooltip_ = tooltip; }
    // Fichas (inventario…): se dibuja tras el marco, se recompone en cada tick y no hay fila de acciones.
    void setSheet(ui::UIElement* sheet) {
        sheet_ = sheet;
        baseDirty_ = true;
        infoBarks_.clear();  // cada ficha del original tiene su propia GUIControl (y su BarkControl)
    }
    // GUIControl.addInfoBark: texto verde que sube desde la casilla de un objeto de la ficha (120 ticks).
    void addInfoBark(const std::string& text, int x, int y);
    // La ficha ha cambiado algo visible: hay que volver a componer su capa.
    void markSheetDirty() { baseDirty_ = true; }
    void markDirty() { topDirty_ = popupDirty_ = true; }
    // Los ajustes de letra y de fondo del texto: el marco ("GUI10…") y la sombra de la caja marrón.
    void applyTextStyle();
    // Solo han cambiado las ventanas emergentes o la descripción emergente (no hace falta recomponer el resto).
    void markPopUpsDirty() { popupDirty_ = true; }

    void setPrimaryHeader(const std::string& text);         // título del mapa en la barra roja
    void setSecondaryDescription(const std::string& text);  // caja marrón de abajo a la derecha
    void setPortraits(const std::vector<PortraitInfo>& party, int current);
    // Character.getPortrait: el retrato de 40x40 (images/portraits/<ruta>, "Black" si no tiene) con el icono
    // de subir de nivel en la esquina (images/guiicons/portraiticons/<icon>; "" = ninguno).
    Image portraitImage(const std::string& portraitPath, const std::string& icon, int subImage = 0,
                        const std::vector<std::string>* extraIcons = nullptr) const;
    void setActionButtons(const std::vector<ActionButton>& buttons);
    // Ratón sobre la fila de acciones: el botón pulsado (-1 si ninguno).
    int updateActionButtons();
    // PortraitContainer.update: el retrato pulsado con el botón izquierdo y con el derecho (-1 si ninguno).
    void updatePortraitMouse(int& left, int& right);

    // --- Escenas (GUIControlScene) ---
    // SceneBaseState: imagen en negro, panel de texto nuevo (subirá desde abajo) y opciones vacías.
    void startScene();
    void setMainImage(const std::string& path);  // images/sceneimages/<path>; "CLEAR" la quita; "" no hace nada
    void clearMainImage();
    bool mainImageIsSet() const { return mainImage_ != nullptr; }
    void setSceneDescription(const std::string& text);
    void setNumericButtons(const std::vector<std::string>& options);
    void resetSelectedOption();
    // Un tick (GUIControl.update + la selección de SceneBaseState): coloca el panel, descubre el texto poco a
    // poco y mueve la opción resaltada. Devuelve la opción elegida con ✕ (-1 si ninguna).
    int updateScene(const InputState& input, bool popupOpen);

    // --- Combate (GUIControlCombat = ButtonRowClass; GuiCombat.cpp) ---
    // LargeHeader en (62, 141): "Steel Thyself!", "Victory!"… (se descubre poco a poco). "" lo quita.
    void setBigHeader(const std::string& text);
    // UIImageCombatButtonControl(107, 200, 16, 9): la fila de órdenes. Los botones que no se dan conservan su
    // icono (como el original); resetCombatButtons la quita (cada estado de combate nuevo empieza sin ella).
    void setCombatButtons(const std::vector<ActionButton>& list);
    void resetCombatButtons();
    int updateCombatButtons();  // botón pulsado con el ratón (-1 si ninguno)
    std::string combatButtonHoverText() const;
    bool hoveringOverCombatTabs() const;
    // UIActionCounter(364, 14): ataques y movimientos que le quedan al personaje (nulo = no se dibuja). Con
    // una habilidad elegida, parpadean los que gastaría ('timeCost': 0 Free, 1 MoveEquivalent, 2 FullRound).
    void setActionCounter(const Character* c, int timeCost = 0);
    // GUIControlCombatEffectTargeting.setBigHeader: el texto de apuntar (188, 40, MediumFont). "" lo quita.
    void setTargetingHeader(const std::string& text);
    // UICombatAbilitySelectorGrid (nulo = se quita). updateAbilitySelectorGrid = GUIControl.update (el ratón).
    void setAbilitySelectorGrid(std::unique_ptr<CombatAbilityGrid> grid);
    CombatAbilityGrid* abilitySelectorGrid() { return abilityGrid_.get(); }
    void updateAbilitySelectorGrid();
    void setAbilitySelectorGridText(const std::string& text);  // UICombatAbilitySelectorGrid.setTextBlock
    void markCombatDirty() { topDirty_ = true; }
    // UIInitiativeList: el orden de los turnos a la izquierda; asoma al pasar el ratón por encima.
    void setInitiativeList(const std::vector<Character*>& list, const Character* current);
    void clearInitiativeList();
    const Character* initiativeHoverCharacter() const { return initiativeHover_; }  // UIInitiativeList.getCurrentCharacter
    // UIContextualButton en (133, 20) ("Begin Combat!"…). "" lo quita.
    void setContextualButton(const std::string& text);
    void setContextualButton(const std::string& text, int y);  // GUIControlOverlandEffectTargeting: en y = 108
    // UIPartyEffectSelector: "Select a target!" y los retratos (con el marco "SelectorFull" los elegidos). Con
    // 'allowFullParty' se pueden elegir varios (empiezan todos); si no, uno (empieza el primero).
    void setEffectSelector(const std::vector<Image>& portraits, bool allowFullParty);
    void clearEffectSelector();
    bool hasEffectSelector() const { return effectSelector_ != nullptr; }
    void updateEffectSelector(int step);  // el ratón (y, añadido nuestro, la cruceta en los de uno: -1 / +1)
    std::vector<int> effectSelectorSelection() const;
    bool updateContextualButton();  // ¿se ha pulsado con el ratón en este tick?
    bool contextualButtonHover() const;
    // El puntero está sobre la fila de acciones, el botón "Main Menu" o la rejilla de hechizos (al explorar).
    bool pointerOverOverlandControls() const;
    // UIWeaponSwapControl(60, 19): cuerpo a cuerpo / distancia (solo con arma a distancia). Devuelve el botón
    // pulsado (0 o 1; -1 ninguno). Nulo = no se dibuja.
    int updateWeaponSwap(Character* c);
    // HoverElementControl: avisos encima del mapa (si no hay imagen de escena). Tres listas que se muestran a la
    // vez, cada una de uno en uno: avisos ("Quest Started:", en (16, 250), 180 ticks; en rojo 240), textos
    // tácticos parpadeantes ("Critical Hit!", 60 ticks) y las imágenes de ayuda.
    void addHoverText(const std::string& header, const std::string& description, bool red = false);
    // HoverElementControl.addHoverImage: una imagen de Images/GUIIcons abajo a la izquierda (240 ticks).
    void addHoverImage(const std::string& path);
    void addTacticalText(const std::string& text, int x, int y);
    bool hasTacticalText() const { return !hoverLists_[kHoverTactical].empty(); }
    void setMainMenuButtonVisible(bool value) {
        if (mainMenuVisible_ == value) return;
        mainMenuVisible_ = value;
        topDirty_ = true;
    }
    // GUIControl.mainMenuButtonWasPressed: el botón "Main Menu" (con borde blanco al pasar el ratón).
    bool mainMenuButtonPressed();

    // --- Menús (GUIControlMenu, y las fichas de los menús: guardar y cargar) ---
    // El fondo de pantalla completa (IntroBackgroundMaker o una imagen de Images/Backgrounds) en vez del mapa, el
    // marco y los retratos: sin ellos, la interfaz solo dibuja la ficha, las opciones del menú y las ventanas.
    // El fondo lo copia Game::render (cambia en cada tick). Nulo = ninguno.
    void setMenuBackground(const Image* background) {
        if (menuBackground_ == background) return;
        menuBackground_ = background;
        baseDirty_ = topDirty_ = descDirty_ = popupDirty_ = true;
    }
    const Image* menuBackground() const { return menuBackground_; }
    // MenuButtonControl(60, 150, 200, 100): opciones una debajo de otra, centradas, amarillas (blancas resaltadas).
    void setMenuButtons(const std::vector<std::string>& options);
    // Un tick: el puntero resalta y un clic elige; arriba/abajo mueven el resaltado y ✕ elige. -1 si ninguna.
    int updateMenuButtons(const InputState& input, bool popupOpen);
    void resetMenuSelection() {
        menuSelected_ = 0;
        topDirty_ = true;
    }

    // Compone la capa de la interfaz si algo ha cambiado (una vez por tick, al final de Game::update).
    void bake();
    // Copia la capa ya compuesta sobre la pantalla.
    void draw(Image& screen) const;

private:
    struct ButtonSlot {
        std::string icon;
        std::unique_ptr<Image> foreground;  // MenuBarBackground + icono + número
        ui::UIImage* element = nullptr;
    };
    std::unique_ptr<Image> makePortrait(const PortraitInfo* info, int slot, bool selected);

    Assets& assets_;
    const GameData& data_;
    const Image* frame_ = nullptr;  // images/backgrounds/gui10
    OpaqueSpans frameSpans_;
    std::unique_ptr<ui::UITextBlock> primaryHeader_;
    std::unique_ptr<ui::UITextBlock> secondaryDescription_;
    std::unique_ptr<ui::UICanvasHorizontal> portraitContainer_;
    std::vector<ui::UIElement*> portraitSlots_;          // 0-2 columna izquierda, 3-5 derecha
    std::vector<std::unique_ptr<Image>> portraitImages_;
    std::unique_ptr<ui::UICanvasHorizontal> buttonRow_;
    std::vector<ButtonSlot> buttons_;
    std::unique_ptr<ui::UIImage> mainMenuButton_;
    Mode mode_ = Mode::Overland;
    std::unique_ptr<ui::UIElement> mainImage_;            // GUIControl.MainImage en (74, 248)
    std::unique_ptr<ui::UITextBlock> sceneDescription_;   // GUIControl.SceneDescription
    std::unique_ptr<ui::UICanvasVertical> numericButtons_;  // NumericButtonControl (8 opciones)
    std::vector<ui::UITextBlock*> optionButtons_;
    int optionCount_ = 0;
    int selectedOption_ = 0;
    const Image* menuBackground_ = nullptr;
    std::unique_ptr<ui::UICanvasVertical> menuButtons_;
    std::vector<ui::UITextBlock*> menuOptions_;
    int menuCount_ = 0, menuSelected_ = 0;
    PopUpQueue* popUps_ = nullptr;
    Tooltip* tooltip_ = nullptr;
    ui::UIElement* sheet_ = nullptr;  // GUIControl.sheetComplex (no es de la Gui)
    Barks infoBarks_;                  // GUIControl.barkControl (se dibujan cada fotograma, sin recomponer capas)
    Image baseLayer_{480, 270};  // interfaz ya compuesta: lo que casi nunca cambia
    OpaqueSpans baseSpans_;
    Image topLayer_{480, 270};   // lo que se mueve o aparece poco a poco
    OpaqueSpans topSpans_;
    // La caja marrón va en su propia capa: su texto cambia en cada paso (hora, posición) y no hace falta
    // recomponer el marco y los retratos por eso. Solo se usa el rectángulo kDesc* de la imagen.
    static constexpr int kDescX = 376, kDescY = 0, kDescW = 104, kDescH = 100;
    Image descLayer_{480, 270};
    bool descDirty_ = true;
    Image popupLayer_{480, 270};  // ventanas emergentes y descripción emergente (encima de todo)
    OpaqueSpans popupSpans_;
    bool baseDirty_ = true;      // hay que volver a componer cada capa
    bool topDirty_ = true;
    bool popupDirty_ = true;
    // Combate
    void drawCombat(Image& target);
    void tickHoverElements();
    std::unique_ptr<ui::UITextBlock> bigHeader_;
    std::unique_ptr<ui::UICanvasHorizontal> combatRow_;
    std::vector<ButtonSlot> combatButtons_;
    std::vector<std::string> combatHoverTexts_;
    std::unique_ptr<ui::UICanvasVertical> actionCounter_;
    uint64_t actionCounterKey_ = 0;
    std::unique_ptr<CombatAbilityGrid> abilityGrid_;
    struct EffectPortrait {
        ui::UIElement* element = nullptr;
        Image selected, notSelected;
        bool toggled = false;
    };
    std::unique_ptr<ui::UICanvasVertical> effectSelector_;
    std::vector<EffectPortrait> effectPortraits_;
    bool effectAllowFull_ = false;
    int abilityGridHover_ = -1;
    int actionBlink_ = 60;  // CountDownClock(60)
    std::unique_ptr<ui::UICanvasVertical> initiativeList_;
    std::vector<const Character*> initiativeShown_;
    const Character* initiativeCurrent_ = nullptr;
    const Character* initiativeHover_ = nullptr;
    int initiativeX_ = -41;  // restingX
    std::unique_ptr<ui::UITextBlock> contextualButton_;
    std::unique_ptr<ui::UICanvasHorizontal> weaponSwap_;
    std::unique_ptr<Image> weaponIcons_[2];
    std::string weaponIconKey_;
    struct HoverElement {
        std::unique_ptr<ui::UICanvasVertical> canvas;
        int hangtime = 180, fadeThreshold = 0;
        bool flashing = false;  // TacticalHoverTextFlashing: cambia de color cada 3 ticks
        int flashTimer = 3, colorIndex = 0;
        std::unique_ptr<Image> image;  // HoverImage: su copia de la imagen (pasa de blanco a gris cada 30 ticks)
    };
    static constexpr int kHoverPrimary = 0, kHoverTactical = 1, kHoverSecondary = 2;
    std::vector<HoverElement> hoverLists_[3];
    bool hoverDrawn_ = false;  // la capa de las ventanas lleva algún aviso dibujado
    bool mainMenuVisible_ = true;
};

}  // namespace skald
