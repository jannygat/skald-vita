#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace skald::ui {

// ToolTipControl.ToolTipCategory: palabras clave ("Rules": conceptos, habilidades, hechizos, estados, atributos,
// comida, consumibles, clases, trasfondos y arquetipos; "Lore": lugares y personajes de la historia) con su
// descripción. Los textos que las usan las marcan (<tag>palabra</tag>) y al pulsarlas se abre su descripción.
class TooltipCategory {
public:
    using Describe = std::function<std::string()>;

    // ToolTipControl.ToolTip + addToolTip: sus palabras clave son las de 'keywords' o, si no hay, su nombre; de cada
    // una también en minúsculas, con cada palabra en mayúscula y en mayúsculas. Si una ya existe, gana la primera.
    void add(const std::string& name, Describe fullDescription, const std::vector<std::string>& keywords = {});

    bool hasKeyword(const std::u32string& keyword) const { return byKeyword_.count(keyword) != 0; }
    size_t keywordCount() const { return keywords_.size(); }
    // ToolTip.getFullDescription (vacío si no existe).
    std::string fullDescription(const std::u32string& keyword) const;

    // UITextBlock.identifyTooltipKeywords: las palabras clave del texto, de la más larga a la más corta, pasan a
    // "<tag>palabra</tag>" si no forman parte de una palabra más larga (las del concepto que el texto describe en
    // su cabecera <Header>, no). Mismo resultado que el original, con un árbol en vez de buscar cada una.
    std::u32string markKeywords(const std::u32string& input) const;

private:
    struct Entry {
        std::vector<std::u32string> keywords;
        Describe describe;
    };
    void addKeyword(const std::u32string& keyword, int entry);
    void buildTrie() const;

    std::vector<Entry> entries_;
    std::unordered_map<std::u32string, int> byKeyword_;  // palabra clave -> entrada
    std::vector<std::u32string> keywords_;               // ToolTipCategory.keywords: de más larga a más corta
    mutable std::vector<int> trieKeyword_;                // por nodo: índice en keywords_ que termina ahí (o -1)
    mutable std::unordered_map<uint64_t, int> trieEdges_; // (nodo << 21 | letra) -> nodo
    mutable bool trieBuilt_ = false;
};

// El color por defecto de las palabras clave (UITextBlock.toolTipHighlightColor = C64Color.Green).
void setDefaultTooltipColor(uint32_t rgba);
uint32_t defaultTooltipColor();

// Las dos categorías del juego (las crea y registra el juego).
void setTooltipCategories(const TooltipCategory* rules, const TooltipCategory* lore);
const TooltipCategory* rulesTooltips();
const TooltipCategory* loreTooltips();

// UITextBlock.getTooltipText -> ToolTipPrinter.setToolTip: al pulsar una palabra clave se apunta la petición y el
// juego la atiende después de actualizar la interfaz (así el texto pulsado no se destruye a medio actualizarse).
void requestTooltip(const std::string& text, const TooltipCategory* category);
bool takeTooltipRequest(std::string& text, const TooltipCategory*& category);

// Para las letras: mayúsculas de ASCII y Latin-1, y si es una letra (char.IsLetter).
char32_t toUpper(char32_t c);
char32_t toLower(char32_t c);
bool isLetter(char32_t c);

}  // namespace skald::ui
