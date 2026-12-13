#include "ui/Glyphs.h"

#include "core/Text.h"

namespace skald::ui {

namespace {

// Dibujos de 7x7 (fila 0 arriba; la Image guarda las filas de abajo a arriba).
const char* const kShapes[4][7] = {
    {"X.....X", ".X...X.", "..X.X..", "...X...", "..X.X..", ".X...X.", "X.....X"},  // ✕
    {"..XXX..", ".X...X.", "X.....X", "X.....X", "X.....X", ".X...X.", "..XXX.."},  // ○
    {"XXXXXXX", "X.....X", "X.....X", "X.....X", "X.....X", "X.....X", "XXXXXXX"},  // □
    {"...X...", "...X...", "..X.X..", "..X.X..", ".X...X.", ".X...X.", "XXXXXXX"},  // △
};

Image makeGlyph(int index) {
    Image image(7, 7);
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 7; ++col) {
            if (kShapes[index][row][col] == 'X') image.data()[(6 - row) * 7 + col] = Color32{255, 255, 255, 255};
        }
    }
    return image;
}

}  // namespace

const Image* controllerGlyph(char32_t ch) {
    if (ch < kGlyphCross || ch > kGlyphTriangle) return nullptr;
    static const Image glyphs[4] = {makeGlyph(0), makeGlyph(1), makeGlyph(2), makeGlyph(3)};
    return &glyphs[ch - kGlyphCross];
}

std::string glyphText(char32_t ch) { return encodeUtf8(std::u32string(1, ch)); }

}  // namespace skald::ui
