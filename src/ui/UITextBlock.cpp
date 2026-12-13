#include "ui/UITextBlock.h"

#include <map>

#include "core/Profile.h"
#include "ui/Glyphs.h"

namespace skald::ui {

namespace {

Color32 gQuoteColor{255, 255, 255, 255};
bool gOutlineShadows = false;

// Sombras de las letras: el original crea una por letra; aquí se comparten por (letra, color, contorno).
const Image* dropShadowFor(const Image* glyph, Color32 color) {
    static std::map<std::pair<const Image*, uint64_t>, Image> cache;
    const uint64_t key = (uint64_t(color.r) | uint64_t(color.g) << 8 | uint64_t(color.b) << 16 | uint64_t(color.a) << 24) |
                         (gOutlineShadows ? (uint64_t(1) << 32) : 0);
    auto it = cache.find({glyph, key});
    if (it == cache.end()) it = cache.emplace(std::make_pair(glyph, key), glyph->dropDownShadow(color, gOutlineShadows)).first;
    return &it->second;
}

}  // namespace

void setQuoteColor(Color32 color) { gQuoteColor = color; }
void setOutlineShadows(bool outline) { gOutlineShadows = outline; }

namespace {

class Letter : public UIElement {
public:
    Letter(const Assets::GlyphSet& glyphs, char32_t ch, Color32 color, Color32 shadow, const Font& font) {
        foregroundTexture = glyphs[glyphIndexForCodepoint(static_cast<unsigned>(ch))];
        if (const Image* glyph = controllerGlyph(ch)) foregroundTexture = glyph;  // símbolos de los botones
        padding.right = font.letterSpacing;
        setHeight(font.wordHeight);
        stretchHorizontal = true;
        foregroundColors.main = color;
        foregroundColors.shadowMain = shadow;
    }

protected:
    void drawForegroundShadow(Image& target, int x, int y) override {
        if (isSet(foregroundColors.shadowMain)) dropShadowFor(foregroundTexture, foregroundColors.shadowMain)->drawOnto(target, x - 1, y - 1);
    }
};

class Word : public UICanvasHorizontal {
public:
    explicit Word(const Font& font) : font_(font) {
        padding.right = font.wordSpacing;
        stretchHorizontal = true;
        stretchVertical = true;
    }
    int widthInLine() const { return width() - (font_.letterSpacing + font_.wordSpacing); }
    std::u32string highlightWord;  // Word.highlightWord: la palabra clave a la que pertenece

private:
    const Font& font_;
};

int wordWidthInLine(const UICanvas& word) { return static_cast<const Word&>(word).widthInLine(); }

// UITextBlock.preProcessString
std::u32string preProcess(std::u32string s) {
    std::u32string out;
    for (char32_t c : s) {
        if (c == U'“' || c == U'”') out += U'"';
        else if (c == U'…') out += U"...";
        else out += c;
    }
    return out;
}

bool isSpace(char32_t c) { return c == U' ' || c == U'\t' || c == U'\n' || c == U'\r' || c == U'\v' || c == U'\f'; }

std::u32string trim(const std::u32string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isSpace(s[a])) ++a;
    while (b > a && isSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

// UITextBlock.splitIntoParagraph (con sus rarezas: solo se recortan los párrafos seguidos de un salto).
std::vector<std::u32string> splitIntoParagraphs(std::u32string input) {
    std::u32string normalized;
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == U'\r') {
            normalized += U'\n';
            if (i + 1 < input.size() && input[i + 1] == U'\n') ++i;
        } else {
            normalized += input[i];
        }
    }
    input.swap(normalized);
    std::vector<std::u32string> list;
    while (!input.empty()) {
        const size_t nl = input.find(U'\n');
        if (nl == std::u32string::npos) {
            list.push_back(input);
            break;
        }
        if (nl == 0) {
            input.erase(0, 1);
            while (input.find(U'\n') == 0) {
                input.erase(0, 1);
                list.push_back(U" ");
            }
        } else {
            list.push_back(trim(input.substr(0, nl)));
            input.erase(0, nl);
        }
    }
    return list;
}

// UITextBlock.trimBrace: sin espacios y en mayúsculas (solo ASCII importa en las etiquetas).
std::u32string trimBrace(const std::u32string& s) {
    std::u32string out;
    for (char32_t c : s) {
        if (c == U' ') continue;
        out += (c >= U'a' && c <= U'z') ? c - 32 : c;
    }
    return out;
}

int hexValue(char32_t c) {
    if (c >= U'0' && c <= U'9') return int(c - U'0');
    if (c >= U'A' && c <= U'F') return int(c - U'A') + 10;
    if (c >= U'a' && c <= U'f') return int(c - U'a') + 10;
    return -1;
}

// ColorUtility.TryParseHtmlString con "#RRGGBB".
bool parseHtmlColor(const std::u32string& s, Color32& out) {
    if (s.size() != 7 || s[0] != U'#') return false;
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = hexValue(s[1 + i]);
        if (v[i] < 0) return false;
    }
    out = Color32{uint8_t(v[0] * 16 + v[1]), uint8_t(v[2] * 16 + v[3]), uint8_t(v[4] * 16 + v[5]), 255};
    return true;
}

int findAt(const std::u32string& s, const char32_t* what) {
    const size_t p = s.find(what);
    return p == std::u32string::npos ? -1 : static_cast<int>(p);
}

}  // namespace

UITextBlock::UITextBlock(Assets& assets, int x, int y, int width, int height, Color32 color, const Font& font)
    : UICanvasVertical(x, y, width, height), assets_(assets), font_(&font) {
    foregroundColors.main = color;
    const uint32_t c = defaultTooltipColor();
    tooltipHighlight_ = Color32{uint8_t(c & 0xFF), uint8_t((c >> 8) & 0xFF), uint8_t((c >> 16) & 0xFF), uint8_t((c >> 24) & 0xFF)};
    stretchVertical = true;
}

void UITextBlock::clearElements() {
    UICanvasVertical::clearElements();
    drawColors_.clear();
    illuminatedImage_ = nullptr;
    drawingQuote_ = false;
    tooltipWords_.clear();
    currentTooltipWord_.clear();
}

void UITextBlock::setFont(const Font& font) {
    font_ = &font;
    forceSetContent(content_);
}

void UITextBlock::forceSetContent(const std::string& utf8) {
    const std::string text = utf8;  // (puede ser el propio content_, que se vacía aquí)
    content_.clear();
    UICanvasVertical::clearElements();
    setContent(text);
}

void UITextBlock::setScrollIndex(int index) {
    if (scrollIndex_ == index) return;
    scrollIndex_ = index;
    if (scrollIndex_ < 0) scrollIndex_ = 0;
    else if (scrollIndex_ > maxLines_) scrollIndex_ = maxLines_;
    forceSetContent(content_);
}

void UITextBlock::setLetterMainColor(Color32 color) {
    foregroundColors.main = color;
    for (auto& line : elements()) {
        auto* l = dynamic_cast<UICanvas*>(line.get());
        if (!l) continue;
        for (auto& word : l->elements()) {
            auto* w = dynamic_cast<UICanvas*>(word.get());
            if (!w) continue;
            for (auto& letter : w->elements()) letter->foregroundColors.main = color;
        }
    }
}

void UITextBlock::setLetterShadowColor(Color32 color) {
    // UITextBlock.setLetterShadowColor: la sombra de las letras ya creadas y de las siguientes.
    foregroundColors.shadowMain = color;
    for (auto& line : elements()) {
        for (auto& word : static_cast<UICanvas&>(*line).elements()) {
            auto* w = dynamic_cast<UICanvas*>(word.get());
            if (!w) continue;
            for (auto& letter : w->elements()) letter->foregroundColors.shadowMain = color;
        }
    }
}

Color32 UITextBlock::drawColor() const { return drawColors_.empty() ? foregroundColors.main : drawColors_.back(); }

bool UITextBlock::shouldCreateNewLine(const UICanvasHorizontal& line, const UICanvas& word) const {
    if (stretchHorizontal) return false;
    return line.width() + wordWidthInLine(word) >= baseWidth() - horizontalPadding();
}

UICanvasHorizontal* UITextBlock::createLine() {
    auto line = std::make_unique<UICanvasHorizontal>();
    line->stretchVertical = true;
    line->stretchHorizontal = true;
    if (illuminatedImage_) {
        const Image* img = illuminatedImage_->backgroundTexture;
        if (img && height() - img->height() < img->height()) line->padding.left += img->width() + illuminatedImage_->padding.right;
    }
    return addNew(std::move(line));
}

void UITextBlock::setContent(const std::string& utf8) {
    if (utf8 == content_ || utf8.empty()) return;
    prof::Scope profile(prof::TextLayout);
    clearElements();
    content_ = utf8;
    std::u32string input = decodeUtf8(utf8);
    if (illuminatedFont_ && !input.empty()) {
        const int sub = glyphIndexForCodepoint(static_cast<unsigned>(input[0]));
        if (sub <= 25) {  // una mayúscula: letra capitular decorada
            auto image = std::make_unique<UICanvasVertical>();
            image->backgroundTexture = assets_.glyphs(illuminatedFont_->imagePath())[sub];
            image->padding.right = font_->wordSpacing;
            input.erase(0, 1);
            illuminatedImage_ = add(std::move(image));
        }
    }
    input = preProcess(input);
    if (tooltips_) input = tooltips_->markKeywords(input);  // identifyTooltipKeywords
    for (const std::u32string& paragraph : splitIntoParagraphs(input)) parseParagraph(paragraph);
    pruneLength();
    alignElements();
    collectTooltipWords();
}

void UITextBlock::collectTooltipWords() {
    tooltipWords_.clear();
    if (!tooltips_) return;
    for (auto& line : elements()) {
        auto* l = dynamic_cast<UICanvas*>(line.get());
        if (!l) continue;
        for (auto& element : l->elements()) {
            auto* w = dynamic_cast<Word*>(element.get());
            if (w && !w->highlightWord.empty()) tooltipWords_.emplace_back(w, w->highlightWord);
        }
    }
}

void UITextBlock::updateTooltipWords() {
    if (!tooltips_) return;
    for (auto& [word, keyword] : tooltipWords_) {
        word->updateMouseInteraction();
        if (word->getLeftUp()) {
            const std::string text = tooltips_->fullDescription(keyword);
            if (!text.empty()) {
                requestTooltip(text, tooltips_);  // ToolTipPrinter.setToolTip(getFullDescription, toolTips)
                break;
            }
        }
    }
}

void UITextBlock::parseParagraph(const std::u32string& input) {
    const Assets::GlyphSet& glyphs = assets_.glyphs(font_->imagePath());
    const Color32 shadow = foregroundColors.shadowMain;
    auto makeLetter = [&](char32_t c, Color32 color) {
        auto letter = std::make_unique<Letter>(glyphs, c, color, shadow, *font_);
        letter->foregroundColors.hover = foregroundColors.hover;
        letter->foregroundColors.leftClicked = foregroundColors.leftClicked;
        letter->foregroundColors.outlineMain = foregroundColors.outlineMain;
        return letter;
    };

    UICanvasHorizontal* line = createLine();
    auto word = std::make_unique<Word>(*font_);
    bool inHeader = false;
    const int n = static_cast<int>(input.size());
    const int firstTab = findAt(input, U"\t");
    for (int i = 0; i < n; ++i) {
        if (input[i] == U'<') {
            const std::u32string text = input.substr(i);
            const int close = findAt(text, U">") + 1;
            if (findAt(text, U"Header") == 1) {
                drawColors_.push_back(colors_.header);
                inHeader = true;
            } else if (findAt(text, U"/Header") == 1) {
                if (!drawColors_.empty()) drawColors_.pop_back();
                inHeader = false;
            } else if (findAt(text, U"tag") == 1 && !inHeader) {
                const size_t start = static_cast<size_t>(close);
                const size_t end = text.find(U'<', start);
                currentTooltipWord_ = text.substr(start, end == std::u32string::npos ? std::u32string::npos : end - start);
                drawColors_.push_back(tooltipHighlight_);
            } else if (findAt(text, U"/tag") == 1 && !inHeader && !currentTooltipWord_.empty()) {
                currentTooltipWord_.clear();
                if (!drawColors_.empty()) drawColors_.pop_back();
            } else {
                const std::u32string tag = trimBrace(text.substr(0, static_cast<size_t>(close)));
                if (findAt(tag, U"COLOR=") == 1) {
                    const int hash = findAt(tag, U"#");
                    Color32 color;
                    if (hash >= 0 && parseHtmlColor(tag.substr(static_cast<size_t>(hash), 7), color)) drawColors_.push_back(color);
                } else if (findAt(tag, U"/COLOR") == 1) {
                    if (!drawColors_.empty()) drawColors_.pop_back();
                }
            }
            if (close > 1) i += close - 1;
            if (i >= n - 1) {
                if (shouldCreateNewLine(*line, *word)) line = createLine();
                line->add(std::move(word));
                break;
            }
            continue;
        }
        if (firstTab == i) {
            line->add(std::move(word));
            auto tab = std::make_unique<Word>(*font_);
            tab->setWidth(tabWidth_ - line->width() % tabWidth_);
            line->add(std::move(tab));
            word = std::make_unique<Word>(*font_);
            continue;
        }
        if (input[i] != U' ') {
            bool closingQuote = false;
            if (input[i] == U'"' && highlightQuotes_) {
                if (drawingQuote_) closingQuote = true;
                drawingQuote_ = !drawingQuote_;
            }
            char32_t ch = input[i];
            Color32 color = (drawingQuote_ || closingQuote) ? gQuoteColor : drawColor();  // C64Color.SmallTextQuoteColor
            if (!currentTooltipWord_.empty()) {  // palabra clave: su color (y en mayúsculas si se pide)
                color = drawColor();
                if (uppercaseTooltipWords_) ch = toUpper(ch);
            }
            if (multiLine_ || line->width() + word->widthInLine() <= baseWidth()) word->add(makeLetter(ch, color));
            if (!currentTooltipWord_.empty()) word->highlightWord = currentTooltipWord_;
        }
        if (input[i] == U' ' || i >= n - 1 || (word->widthInLine() >= baseWidth() && !stretchHorizontal)) {
            const bool newLine = shouldCreateNewLine(*line, *word);
            if (input[i] == U' ') word->add(makeLetter(input[i], drawColor()));
            if (newLine) {
                line = createLine();
                line->add(std::move(word));
            } else if (i == n - 1) {
                line->add(std::move(word));
                line = createLine();
            } else {
                line->add(std::move(word));
            }
            word = std::make_unique<Word>(*font_);
        }
    }
    if (line && line->elements().empty()) {
        auto& list = elements();
        for (auto it = list.begin(); it != list.end(); ++it) {
            if (it->get() == line) {
                list.erase(it);
                break;
            }
        }
    }
}

void UITextBlock::pruneLength() {
    if (!multiLine_) {
        while (elements().size() > 1) removeLastElement();
    }
    maxLines_ = static_cast<int>(elements().size());
    for (int i = 0; i < scrollIndex_ && !elements().empty(); ++i) {
        if (elements().front().get() == illuminatedImage_) illuminatedImage_ = nullptr;
        elements().erase(elements().begin());
    }
    while (!elements().empty() && enforceHeight_ && height() > baseHeight()) {
        if (elements().back().get() == illuminatedImage_) illuminatedImage_ = nullptr;
        elements().pop_back();
    }
}

}  // namespace skald::ui
