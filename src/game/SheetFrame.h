#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Input.h"
#include "game/GameData.h"
#include "ui/Controls.h"
#include "ui/ListButtons.h"
#include "ui/UITextBlock.h"

namespace skald {

// GUIControl.SheetComplex: el marco de las fichas (inventario, personaje…), que entra deslizándose desde abajo.
// De arriba abajo: pestañas, cabecera y la fila principal con una columna izquierda (lo propio de cada ficha) y
// una derecha con la descripción, su barra de desplazamiento y los botones (Salir, usar…).
class SheetFrame {
public:
    enum class Layout {
        LeftHeavy,   // SheetComplexLeftHeavy: dos tercios a la izquierda (inventario, fichas del personaje, dotes)
        List,        // SheetComplexList: una lista de 20 botones con su barra a la izquierda (creación)
        ExtraRow,    // ExtraButtonRowSheetComplex: la lista con una fila de botones bajo la cabecera (dificultad)
        Appearance,  // ApperanceEditorSheetComplex: muñeco y retrato a la derecha, sin barras (aspecto)
        Wide,        // SheetComplexPartyManagement: una sola columna a todo lo ancho y los botones debajo
        Settings,    // SheetComplexSettings: los deslizadores de los ajustes a la izquierda (más ancha) con su barra
        Bare         // CreditsSheetComplex: sin fondo ni columnas (la ficha pone lo suyo en posiciones fijas)
    };
    // Qué botón de la Vita pulsa cada botón de la ficha (ControllerInputControlForButtons*).
    enum class PadMap {
        BAXY,  // ○ ✕ □ △ (por defecto)
        ABXY,  // ✕ ○ □ △ (dotes y creación)
        AXBY   // ✕ □ ○ △ (aspecto)
    };

    // 'background': imagen de fondo (images/guiicons/…). 'controllerGlyphs': los botones llevan delante el
    // símbolo del botón de la Vita que los pulsa (○ ✕ □ △); si no, su número ("1) ").
    SheetFrame(Assets& assets, const GameData& data, const std::string& background, bool controllerGlyphs,
               Layout layout = Layout::LeftHeavy);

    ui::UICanvasVertical& root() { return *root_; }
    ui::UICanvasVertical& leftColumn() { return *leftColumn_; }
    ui::UICanvasVertical& rightColumn() { return *rightColumn_; }
    // UISheetTabButtonControl.setButtons: la pestaña actual, clara y en blanco.
    void setTabs(const std::vector<std::string>& names, int current);
    void setHeader(const std::string& text);
    // SheetComplexSettings.updateMainDescriptionFontData: la descripción y el fondo con los ajustes de letra de ahora.
    void updateDescriptionFontData();
    void setDescription(const std::string& text);
    // GUIControl.setNumericButtonsAsABXY / AsAXBY.
    void setPadMap(PadMap map) {
        padMap_ = map;
        buttonLabels_.clear();
    }
    void setABXY() { setPadMap(PadMap::ABXY); }
    // InfoBaseState.setButtons: "Exit" + las opciones; los vacíos se ocultan.
    void setButtons(const std::vector<std::string>& labels);
    // Un tick: el ratón sobre pestañas, botones, listas y barra, y los botones del mando.
    void update(const InputState& input);
    int buttonPressed() const { return buttonPressed_; }
    int tabPressed() const { return tabPressed_; }
    bool arrived() const { return root_->hasArrived(); }

    // --- Listas (Layout::List y ExtraRow) ---
    // GUIControl.setListButtons: el texto de los 20 botones (los que sobran, " ").
    void setListButtons(const std::vector<std::string>& names);
    int listButtonPressed() const { return listPressed_; }  // getListButtonPressIndex
    // SheetComplex.updateLeftScrollbarAndReturnIndex: la barra de la lista (cada tick: redondeo de cuántas
    // entradas × lo bajada que está). -1 si no hay barra.
    int updateLeftScrollbar(int listCount);
    ui::ListButtons* listButtons() { return list_; }
    // --- Fila extra (Layout::ExtraRow): UIHorizontalMenuButtons ---
    void setHorizontalButtons(const std::vector<std::string>& names, int current);
    int horizontalButtonPressed() const { return horizontalPressed_; }
    ui::UICanvasHorizontal* horizontalButtons() { return horizontal_; }
    // --- Aspecto (Layout::Appearance): el muñeco y el retrato ---
    void setAppearanceImages(const Image* model, const Image* portrait);

private:
    void createRightColumn(int rightWidth, int padding, int descriptionHeight, int tabWidth);
    void createButtons(int rightWidth, int height, bool bottomAligned);

    Assets& assets_;
    const GameData& data_;
    std::string backgroundPath_;
    Color32 lastQuote_{255, 255, 255, 255};  // (updateDescriptionFontData: lo que había la última vez)
    bool outline_ = false;
    static bool settingsOutline();
    bool controllerGlyphs_;
    Layout layout_;
    PadMap padMap_ = PadMap::BAXY;
    std::unique_ptr<ui::UICanvasVertical> root_;
    ui::UICanvasHorizontal* tabRow_ = nullptr;
    ui::UITextBlock* header_ = nullptr;
    ui::UICanvasHorizontal* horizontal_ = nullptr;
    ui::UICanvasHorizontal* mainRow_ = nullptr;
    ui::UICanvasVertical* leftColumn_ = nullptr;
    ui::UICanvasVertical* rightColumn_ = nullptr;
    ui::UITextBlock* description_ = nullptr;
    ui::UICanvasVertical* buttons_ = nullptr;
    ui::UIScrollbar* scrollbar_ = nullptr;       // de la descripción
    ui::UIScrollbar* leftScrollbar_ = nullptr;   // de la lista (el original no la actualiza en la creación)
    ui::ListButtons* list_ = nullptr;
    ui::UIElement* modelImage_ = nullptr;
    ui::UIElement* portraitImage_ = nullptr;
    std::vector<std::string> buttonLabels_;
    int buttonPressed_ = -1;
    int tabPressed_ = -1;
    int listPressed_ = -1;
    int horizontalPressed_ = -1;
};

}  // namespace skald
