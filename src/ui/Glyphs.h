#pragma once

#include <string>

#include "core/Image.h"

namespace skald::ui {

// Símbolos de los botones de la Vita para escribirlos dentro de un texto (son nuestros, no del juego): se usan
// como letras con estos códigos (zona de uso privado de Unicode) y toman el color de la etiqueta que las rodee.
constexpr char32_t kGlyphCross = 0xE000;     // ✕ (A del mando del original)
constexpr char32_t kGlyphCircle = 0xE001;    // ○ (B)
constexpr char32_t kGlyphSquare = 0xE002;    // □ (X)
constexpr char32_t kGlyphTriangle = 0xE003;  // △ (Y)

// La imagen (silueta blanca de 7x7) de un símbolo, o nulo si 'ch' no es uno.
const Image* controllerGlyph(char32_t ch);
// El símbolo en UTF-8 (para meterlo en un texto).
std::string glyphText(char32_t ch);

}  // namespace skald::ui
