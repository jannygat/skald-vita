#include "game/TextStyle.h"

#include "game/Settings.h"
#include "ui/UITextBlock.h"

namespace skald::textstyle {

namespace {

// C64Color.getColorFromDictionary de una lista de colores de letra ("" = transparente).
Color32 listColor(const GameData& data, const char* list, int index) {
    const std::vector<std::string>& ids = data.colorIds(list);
    if (index < 0 || index >= static_cast<int>(ids.size()) || ids[static_cast<size_t>(index)].empty()) return kTransparent;
    const ColorDef* c = data.color(ids[static_cast<size_t>(index)]);
    return c ? c->color : kTransparent;
}

}  // namespace

const Font& descriptionFont(const GameData& data) {
    // FontSettings.FontTypeSetting.getFont (si falla, "FON_TinyFont").
    static const char* const kFonts[4] = {"FON_TinyFont", "FON_TinyFontTall", "FON_TinyFontCapitalized", "FON_TinyFontTallCapitalized"};
    const int i = settings().fonts.descriptionFont;
    return data.font(i >= 0 && i < 4 ? kFonts[i] : "FON_TinyFont");
}

Color32 textColor(const GameData& data) { return listColor(data, "font", settings().fonts.descriptionColor); }
Color32 quoteColor(const GameData& data) { return listColor(data, "font", settings().fonts.quoteColor); }
Color32 shadowColor(const GameData& data) { return listColor(data, "fontShadow", settings().fonts.shadowColor); }

const char* backgroundSuffix() {
    switch (settings().fonts.textBackground) {
        case 1: return "brown";
        case 2: return "black";
        default: return "";
    }
}

const Image* background(Assets& assets, const std::string& path) {
    const char* suffix = backgroundSuffix();
    if (*suffix) {
        if (const Image* image = assets.image(path + suffix, false)) return image;
    }
    return assets.image(path);
}

void applyToInterface(const GameData& data) {
    ui::setQuoteColor(quoteColor(data));
    ui::setOutlineShadows(settings().fonts.outlineShadow);
}

}  // namespace skald::textstyle
