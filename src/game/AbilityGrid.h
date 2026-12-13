#pragma once

#include <memory>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "ui/UIElement.h"
#include "ui/UITextBlock.h"

namespace skald {

// UIAbilitySelectorGrid: iconos de habilidades en filas de 'columns', cada uno sobre el recuadro de la fila de
// acciones (MenuBarBox, más claro con el puntero encima). Lo usan el grimorio, la pestaña de habilidades y la
// ventana de elegir hechizos nuevos.
class AbilityGrid : public ui::UICanvasVertical {
public:
    enum class Style {
        Sheet,     // UIAbilitySheetGrid / UISpellbookSelectorGrid: alto fijo ('height' + 3), margen izquierdo 3
        NewSpells,  // UINewSpellSelectorGrid: alto según las filas, márgenes izquierdo 3 e inferior 4
        Combat      // UICombatAbilitySelectorGrid: sin márgenes, crece hacia arriba desde su 'y'
    };
    AbilityGrid(Assets& assets, int columns, Style style, int height = 0);

    // setButtons: rehace la rejilla con estos iconos (el "texture" de cada ButtonData).
    virtual void setButtons(const std::vector<Image>& icons);
    // updateMainGridImage: cambia los iconos de los botones que ya hay (sin rehacerlos).
    void updateTextures(const std::vector<Image>& icons);
    // update: el ratón sobre los botones.
    void update();
    int leftClickIndex() const { return leftClick_; }
    int rightClickIndex() const { return rightClick_; }
    int hoverIndex() const { return hover_; }
    int columns() const { return columns_; }
    // getScrollableElements: todos los botones, en orden.
    void collectScrollable(std::vector<ui::UIElement*>& out) const;
    // Sube cuando cambia el contenido de algún icono (para la firma de la ficha).
    uint64_t version() const { return version_; }

protected:
    void addMainGrid(const std::vector<Image>& icons);  // las filas de botones (la primera, aunque no haya)

private:
    class Button;
    void setForeground(Button& button, const Image& icon);

    Assets& assets_;
    int columns_;
    std::vector<Button*> buttons_;
    int leftClick_ = -1, rightClick_ = -1, hover_ = -1;
    uint64_t version_ = 0;
};

// UICombatAbilitySelectorGrid(botones, x): la rejilla de 3 por fila que sale encima de la fila de órdenes en
// (x + 20, 19) para elegir un hechizo, una maniobra o un objeto: arriba un texto ("Select Ability!", "-Empty-"
// o el nombre de lo que se señala) y abajo una flecha que apunta al botón.
class CombatAbilityGrid : public AbilityGrid {
public:
    CombatAbilityGrid(Assets& assets, const GameData& data, const std::vector<Image>& icons, int x);
    void setTextBlock(const std::string& text);
    const std::string& text() const { return text_->content(); }

private:
    ui::UITextBlock* text_ = nullptr;
    std::unique_ptr<ui::UITextBlock> ownedText_;
    const Image* arrow_ = nullptr;
};

}  // namespace skald
