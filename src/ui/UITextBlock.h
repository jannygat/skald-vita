#pragma once

#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Text.h"
#include "ui/Tooltips.h"
#include "ui/UIElement.h"

namespace skald::ui {

// Colores de texto del original que dependen de los ajustes (HeaderColor).
struct TextColors {
    Color32 header{117, 206, 200, 255};  // HeaderColor = Cyan
};

// Ajustes de letra que lee cada letra al crearse (los pone el juego): C64Color.SmallTextQuoteColor (las citas de
// los textos con "highlightQuotes"; por defecto blanco) y FontSettings.getOutlineShadow (contorno en vez de sombra).
void setQuoteColor(Color32 color);
void setOutlineShadows(bool outline);

// UITextBlock: caja de texto con ajuste de línea. Es un lienzo vertical de líneas; cada línea, un lienzo
// horizontal de palabras; cada palabra, de letras (como el original, para poder descubrirlas poco a poco).
// Entiende <color=#RRGGBB>…</color> y <Header>…</Header>. Con una categoría de palabras clave (setTooltips),
// las marca con su color y al pulsarlas pide su descripción (updateTooltipWords).
class UITextBlock : public UICanvasVertical {
public:
    UITextBlock(Assets& assets, int x, int y, int width, int height, Color32 color, const Font& font);

    // UITextBlock.setContent: no hace nada si el texto es el mismo.
    void setContent(const std::string& utf8);
    void forceSetContent(const std::string& utf8);
    const std::string& content() const { return content_; }
    bool isEmpty() const { return content_.empty() || content_ == " "; }
    void setFont(const Font& font);
    const Font* font() const { return font_; }
    void setEnforceHeight() { enforceHeight_ = true; }
    void setSingleLine() { multiLine_ = false; }
    void setHighlightQuotes(bool value) { highlightQuotes_ = value; }
    void setIlluminatedFont(const Font* font) { illuminatedFont_ = font; }
    void setTextColors(const TextColors& colors) { colors_ = colors; }
    void setLetterMainColor(Color32 color);
    void setLetterShadowColor(Color32 color);
    void setTabWidth(int width) { tabWidth_ = width; }
    // UITextBlock.setTooltips / setTooltipHighlightColor (por defecto verde) / setUpperCaseTooltipsWords.
    void setTooltips(const TooltipCategory* tooltips) { tooltips_ = tooltips; }
    void setTooltipHighlightColor(Color32 color) { tooltipHighlight_ = color; }
    void setUpperCaseTooltipWords(bool value) { uppercaseTooltipWords_ = value; }
    // UITextBlock.getTooltipText (en el draw del original; aquí una vez por tick): un clic en una palabra clave
    // pide su descripción (ui::requestTooltip).
    void updateTooltipWords();
    int maxLines() const { return maxLines_; }
    // UITextBlock.setScrollIndex: se saltan las primeras 'index' líneas (para leer textos largos).
    void setScrollIndex(int index);
    bool useableAsScrollableElement() const override { return !isEmpty(); }
    void clearElements() override;

private:
    void parseParagraph(const std::u32string& input);
    UICanvasHorizontal* createLine();
    bool shouldCreateNewLine(const UICanvasHorizontal& line, const UICanvas& word) const;
    Color32 drawColor() const;
    void pruneLength();
    void collectTooltipWords();

    Assets& assets_;
    const Font* font_;
    const Font* illuminatedFont_ = nullptr;
    UIElement* illuminatedImage_ = nullptr;
    TextColors colors_;
    std::string content_;
    std::vector<Color32> drawColors_;
    int tabWidth_ = 48;
    int maxLines_ = 0;
    int scrollIndex_ = 0;
    bool enforceHeight_ = false;
    bool multiLine_ = true;
    bool highlightQuotes_ = false;
    bool drawingQuote_ = false;
    const TooltipCategory* tooltips_ = nullptr;
    Color32 tooltipHighlight_{0, 204, 85, 255};  // C64Color.Green
    bool uppercaseTooltipWords_ = false;
    std::u32string currentTooltipWord_;
    std::vector<std::pair<UIElement*, std::u32string>> tooltipWords_;  // (palabra, palabra clave)
};

}  // namespace skald::ui
