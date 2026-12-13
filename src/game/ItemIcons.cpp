#include "game/ItemIcons.h"

#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "core/Text.h"

namespace skald {

Image itemGridIcon(Assets& assets, const GameData& data, const Item& item) {
    const Image* base = assets.image(item.iconPath());
    if (!base) base = assets.image("images/inventoryicons/generic");
    Image icon = base ? *base : Image(16, 16);
    // Contorno según la magia: 1 azul claro, 2 verde claro, más amarillo (se pinta en (-1,-1), recortado).
    const int magic = item.magicLevel();
    if (magic > 0 && base) {
        const char* id = magic == 1 ? "COL_BlueLight" : magic == 2 ? "COL_GreenLight" : "COL_Yellow";
        const ColorDef* c = data.color(id);
        const Color32 fallback = magic == 1 ? Color32{112, 109, 235, 255}
                                            : magic == 2 ? Color32{169, 255, 159, 255} : Color32{237, 241, 113, 255};
        base->outline(c ? c->color : fallback).drawOnto(icon, -1, -1);
    }
    if (item.count() > 1) {
        if (item.count() < 10) {
            if (const Image* digit = assets.image("images/guiicons/combatmenubuttons/digits/" + std::to_string(item.count()))) {
                digit->drawOnto(icon, 10, 0);
            }
        } else if (const Image* plus = assets.image("images/guiicons/inventoryui/pluss")) {
            plus->drawOnto(icon, 11, 0);
        }
    }
    if (item.isNewAddition()) {
        if (const Image* mark = assets.image("images/guiicons/inventoryui/newicon")) mark->drawOnto(icon, 0, 0);
    }
    return icon;
}

Image itemGridCell(Assets& assets, const GameData& data, const GridCellStyle& style, const Item* item, bool isCurrent,
                   bool illegal, bool hover, bool clicked) {
    const Image* box = assets.image(clicked ? style.clicked : hover ? style.hover : style.ordinary);
    Image cell = box ? *box : Image(20, 20);
    if (item) {
        if (illegal) {
            if (const Image* legality = assets.image("images/guiicons/inventoryui/menubarboxlegality")) legality->drawOnto(cell, 2, 2);
        }
        if (isCurrent) {
            if (const Image* outline = assets.image("images/guiicons/inventoryui/outlinebox")) outline->drawOnto(cell, 1, 1);
        }
        itemGridIcon(assets, data, *item).drawOnto(cell, 2, 2);
    }
    return cell;
}

Image bakeFancyString(Assets& assets, const Font& font, const std::string& message, Color32 color) {
    const int width = measureString(assets, message, font);  // como bakeString: incluye el espacio tras la última letra
    Image text(width, font.wordHeight);
    drawString(assets, text, 0, 0, message, font, color);
    Image result(width + 2, font.wordHeight + 2);
    text.drawOnto(result, 1, 1);
    text.outline(kBlack).drawOnto(result, 0, 0);  // TextureData.getOutline(C64Color.Black)
    return result;
}

namespace {
// StringPrinter.buildIcon
void buildIconLetters(Assets& assets, const Font& font, Image& target, int y, const std::string& word, Color32 textColor,
                      Color32 highlight) {
    if (word.empty()) return;
    std::string text(1, static_cast<char>(std::toupper(static_cast<unsigned char>(word[0]))));
    if (word.size() > 1) text += word[1];
    Image letters = bakeFancyString(assets, font, text, textColor);
    // Las 4 filas de abajo (GetPixels(0, 0, ancho, 4)): lo que no es negro pasa a 'highlight'.
    for (int row = 0; row < 4 && row < letters.height(); ++row) {
        for (int x = 0; x < letters.width(); ++x) {
            Color32& p = letters.at(x, row);
            if (p.a != 0 && (p.r | p.g | p.b) != 0) p = highlight;
        }
    }
    int anchorX = 2;
    if (letters.width() < target.width()) {
        anchorX = static_cast<int>(std::nearbyint(static_cast<float>(target.width() - letters.width()) / 2.0f));
    }
    letters.drawOnto(target, anchorX, y);
}
}  // namespace

void buildGridIcon(Assets& assets, const Font& tinyFont, Image& target, int yOffset, const std::string& name, Color32 textColor,
                   Color32 highlight) {
    // input.Split(' '): las palabras, contando las vacías (dos espacios seguidos).
    std::vector<std::string> words;
    size_t start = 0;
    while (true) {
        const size_t space = name.find(' ', start);
        words.push_back(name.substr(start, space == std::string::npos ? std::string::npos : space - start));
        if (space == std::string::npos) break;
        start = space + 1;
    }
    if (words.size() > 1) {
        buildIconLetters(assets, tinyFont, target, yOffset + 7, words.front(), textColor, highlight);
        buildIconLetters(assets, tinyFont, target, yOffset, words.back(), textColor, highlight);
    } else {
        buildIconLetters(assets, tinyFont, target, yOffset + 3, words.front(), textColor, highlight);
    }
}

}  // namespace skald
