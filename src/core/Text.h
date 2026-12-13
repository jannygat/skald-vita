#pragma once

#include <string>

#include "core/Assets.h"
#include "core/Color32.h"
#include "core/Image.h"

namespace skald {

// Fuente bitmap del juego (uiContainer/fontData + images/customfonts/<modelPath>.png).
struct Font {
    std::string modelPath;  // p. ej. "MediumFont"
    int letterSpacing = 1;
    int wordSpacing = 3;
    int wordHeight = 7;

    std::string imagePath() const { return "images/customfonts/" + modelPath; }
};

// Índice de la letra en la hoja de la fuente (StringPrinter.getSubimageForChar). 26 = espacio.
int glyphIndexForCodepoint(unsigned codepoint);
// Texto UTF-8 -> caracteres (para recorrerlo letra a letra como el original, que usa cadenas de C#).
std::u32string decodeUtf8(const std::string& utf8);
std::string encodeUtf8(const std::u32string& text);

// Equivalente a StringPrinter.bakeString: letras recortadas separadas por 1 px y pintadas de un color.
// Dibuja con la esquina inferior izquierda en (x, y). Devuelve el ancho en píxeles.
int drawString(Assets& assets, Image& target, int x, int y, const std::string& utf8, const Font& font,
               Color32 color);
int measureString(Assets& assets, const std::string& utf8, const Font& font);

}  // namespace skald
