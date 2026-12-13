#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "game/ItemData.h"
#include "ui/Controls.h"

namespace skald {

class Character;
class Inventory;
class Item;

// UIGridCharacterInventorySegment: una rejilla de W x H casillas de 19 px (recuadro + icono) con su barra de
// desplazamiento. Muestra lo de un inventario (filtrado por tipos, sin lo que se lleva puesto) a partir de la fila
// que marca la barra. Un clic elige el objeto (setCurrentObject) y lo devuelve; con mando, un segundo clic sobre el
// elegido cuenta como doble clic.
class InventoryGrid {
public:
    InventoryGrid(Assets& assets, const GameData& data, int width, int height);

    // El segmento (rejilla + barra) para añadirlo a la ficha (padding: abajo 3, derecha 2).
    std::unique_ptr<ui::UICanvasHorizontal> build();

    struct Clicks {
        Item* left = nullptr;
        Item* right = nullptr;
        Item* doubleClicked = nullptr;
    };
    // update: la lista, los clics y el dibujo de las casillas (solo las que cambian; sube 'imagesVersion').
    Clicks update(Inventory* inv, const std::vector<ItemType>& types, Character* pc, bool controller, uint64_t& imagesVersion);

    // Mando: lleva el cursor de casilla en casilla (la de partida, la que está bajo el puntero). Devuelve false si
    // el paso lateral se sale por el borde (para pasar a otra rejilla); arriba/abajo en el borde mueven la barra.
    bool navigate(int dRow, int dColumn, int& warpX, int& warpY);
    // El cursor sobre la primera casilla (o la de 'column' en la fila 0).
    void snapTo(int row, int column, int& warpX, int& warpY);
    bool hovered() const;  // el puntero está sobre alguna casilla
    int width() const { return width_; }
    int height() const { return height_; }
    ui::UIScrollbar* scrollbar() { return scrollbar_; }

private:
    struct Cell {
        ui::UIElement* element = nullptr;
        Image image;
        uint64_t key = 0;
    };
    Assets& assets_;
    const GameData& data_;
    int width_, height_;
    std::vector<Cell> cells_;
    ui::UICanvasVertical* canvas_ = nullptr;
    ui::UIScrollbar* scrollbar_ = nullptr;
    int navRow_ = 0, navColumn_ = 0;
};

// UIInventorySheetBase.FilterButtons.FilterControl: los 8 filtros (todo, armas, armaduras…), en orden.
struct InventoryFilter {
    const char* icon;
    std::vector<ItemType> types;
};
const std::vector<InventoryFilter>& inventoryFilters();

}  // namespace skald
