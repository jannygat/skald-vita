#include "core/Text.h"

#include <vector>

namespace skald {

namespace {

// Orden de las letras en las hojas de fuentes (tabla de StringPrinter.getCharacterChart).
constexpr const char* kGlyphOrder =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz!0123456789.,:/%-+?'\"()=*_[]#<>;{}|~";

constexpr int kSpaceGlyph = 26;
constexpr int kApostropheGlyph = 72;
constexpr int kLetterGap = 1;  // StringPrinter.spacing

std::vector<unsigned> decodeCodepoints(const std::string& s) {
    std::vector<unsigned> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        unsigned cp = c;
        int extra = 0;
        if (c >= 0xF0) {
            cp = c & 0x07;
            extra = 3;
        } else if (c >= 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else if (c >= 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        }
        ++i;
        for (int k = 0; k < extra && i < s.size(); ++k, ++i) {
            cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);
        }
        out.push_back(cp);
    }
    return out;
}

}  // namespace

std::u32string decodeUtf8(const std::string& utf8) {
    std::u32string out;
    for (unsigned cp : decodeCodepoints(utf8)) out.push_back(static_cast<char32_t>(cp));
    return out;
}

std::string encodeUtf8(const std::u32string& text) {
    std::string out;
    for (char32_t c : text) {
        const unsigned cp = static_cast<unsigned>(c);
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

int glyphIndexForCodepoint(unsigned codepoint) {
    if (codepoint == 0x2019 || codepoint == 0x2018) return kApostropheGlyph;  // ’ ‘
    if (codepoint < 128) {
        for (int i = 0; kGlyphOrder[i] != '\0'; ++i) {
            if (static_cast<unsigned>(kGlyphOrder[i]) == codepoint) return i;
        }
    }
    return kSpaceGlyph;
}

int drawString(Assets& assets, Image& target, int x, int y, const std::string& utf8, const Font& font,
               Color32 color) {
    const Assets::GlyphSet& glyphs = assets.glyphs(font.imagePath());
    int cursor = x;
    for (unsigned cp : decodeCodepoints(utf8)) {
        const Image* glyph = glyphs[glyphIndexForCodepoint(cp)];
        if (!glyph) continue;
        glyph->drawOntoTinted(target, cursor, y, color);
        cursor += glyph->width() + kLetterGap;
    }
    return cursor - x;
}

int measureString(Assets& assets, const std::string& utf8, const Font& font) {
    const Assets::GlyphSet& glyphs = assets.glyphs(font.imagePath());
    int width = 0;
    for (unsigned cp : decodeCodepoints(utf8)) {
        const Image* glyph = glyphs[glyphIndexForCodepoint(cp)];
        if (glyph) width += glyph->width() + kLetterGap;
    }
    return width;
}

}  // namespace skald
