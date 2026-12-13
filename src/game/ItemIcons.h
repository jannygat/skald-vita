#pragma once

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "game/Items.h"

namespace skald {

class Character;

// StringPrinter.bakeFancyString: el texto (con la fuente pequeña) con un borde negro de 1 px.
Image bakeFancyString(Assets& assets, const Font& font, const std::string& text, Color32 color);
// StringPrinter.buildGridIcon: las dos primeras letras de la primera y la última palabra del nombre (una
// sola palabra: centrada) sobre el icono, con las 4 filas de abajo de cada letra en 'highlight'.
void buildGridIcon(Assets& assets, const Font& tinyFont, Image& target, int yOffset, const std::string& name, Color32 textColor,
                   Color32 highlight);

// Item.getGridIcon: el icono del objeto con su contorno mágico, la cantidad (dígito o "+") y la marca de nuevo.
Image itemGridIcon(Assets& assets, const GameData& data, const Item& item);

// Casilla de una rejilla de objetos (UIGridBase.UIGridRow.setButtons): el recuadro (normal, resaltado o pulsado),
// el aviso de "no se puede equipar", el contorno del objeto actual y el icono.
struct GridCellStyle {
    const char* ordinary = "images/guiicons/inventoryui/menubarbox";
    const char* hover = "images/guiicons/inventoryui/menubarboxhover";
    const char* clicked = "images/guiicons/inventoryui/menubarboxrightclick";
};
Image itemGridCell(Assets& assets, const GameData& data, const GridCellStyle& style, const Item* item, bool isCurrent,
                   bool illegal, bool hover, bool clicked);

}  // namespace skald
