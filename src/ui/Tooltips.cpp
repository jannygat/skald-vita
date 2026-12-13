#include "ui/Tooltips.h"

#include <algorithm>

#include "core/Text.h"

namespace skald::ui {

namespace {
const TooltipCategory* gRules = nullptr;
const TooltipCategory* gLore = nullptr;
bool gRequested = false;
std::string gRequestText;
const TooltipCategory* gRequestCategory = nullptr;

// TextTools.upperCaseEachWord: "(^\w)|(\s\w)" en mayúscula.
std::u32string upperCaseEachWord(std::u32string s) {
    for (size_t i = 0; i < s.size(); ++i) {
        const bool start = i == 0 || s[i - 1] == U' ' || s[i - 1] == U'\t' || s[i - 1] == U'\n' || s[i - 1] == U'\r';
        if (start) s[i] = toUpper(s[i]);
    }
    return s;
}

std::u32string lowerAll(std::u32string s) {
    for (char32_t& c : s) c = toLower(c);
    return s;
}

std::u32string upperAll(std::u32string s) {
    for (char32_t& c : s) c = toUpper(c);
    return s;
}
}  // namespace

char32_t toUpper(char32_t c) {
    if (c >= U'a' && c <= U'z') return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    return c;
}

char32_t toLower(char32_t c) {
    if (c >= U'A' && c <= U'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    return c;
}

bool isLetter(char32_t c) {
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7);
}

void TooltipCategory::addKeyword(const std::u32string& keyword, int entry) {
    if (byKeyword_.count(keyword)) return;  // "Duplicate Keyword": gana la primera
    byKeyword_.emplace(keyword, entry);
    // insertIntoKeywordList: delante de la primera más corta (las de igual largo, por orden de llegada)
    auto it = std::find_if(keywords_.begin(), keywords_.end(), [&](const std::u32string& k) { return keyword.size() > k.size(); });
    keywords_.insert(it, keyword);
    trieBuilt_ = false;
}

void TooltipCategory::add(const std::string& name, Describe fullDescription, const std::vector<std::string>& keywords) {
    Entry e;
    e.describe = std::move(fullDescription);
    // ToolTip.addKeyword: la palabra, en minúsculas, con cada palabra en mayúscula y en mayúsculas.
    auto addVariants = [&](const std::u32string& keyword) {
        if (keyword.empty()) return;
        auto push = [&](const std::u32string& k) {
            if (std::find(e.keywords.begin(), e.keywords.end(), k) == e.keywords.end()) e.keywords.push_back(k);
        };
        push(keyword);
        std::u32string k = lowerAll(keyword);
        push(k);
        if (isLetter(k[0])) {
            k = upperCaseEachWord(k);
            push(k);
        }
        push(upperAll(k));
    };
    if (keywords.empty()) addVariants(decodeUtf8(name));
    for (const std::string& k : keywords) addVariants(decodeUtf8(k));
    const int index = static_cast<int>(entries_.size());
    entries_.push_back(std::move(e));
    for (const std::u32string& k : entries_.back().keywords) addKeyword(k, index);
}

std::string TooltipCategory::fullDescription(const std::u32string& keyword) const {
    auto it = byKeyword_.find(keyword);
    if (it == byKeyword_.end()) return "";
    const Entry& e = entries_[static_cast<size_t>(it->second)];
    return e.describe ? e.describe() : "";
}

void TooltipCategory::buildTrie() const {
    trieKeyword_.assign(1, -1);
    trieEdges_.clear();
    for (size_t k = 0; k < keywords_.size(); ++k) {
        int node = 0;
        for (char32_t c : keywords_[k]) {
            const uint64_t key = (static_cast<uint64_t>(node) << 21) | (c & 0x1FFFFF);
            auto it = trieEdges_.find(key);
            if (it == trieEdges_.end()) {
                trieKeyword_.push_back(-1);
                it = trieEdges_.emplace(key, static_cast<int>(trieKeyword_.size()) - 1).first;
            }
            node = it->second;
        }
        trieKeyword_[static_cast<size_t>(node)] = static_cast<int>(k);
    }
    trieBuilt_ = true;
}

std::u32string TooltipCategory::markKeywords(const std::u32string& input) const {
    if (keywords_.empty()) return input;
    if (!trieBuilt_) buildTrie();
    // identifyHeader: lo que va tras <Header> hasta la siguiente etiqueta; si es una palabra clave, las de su
    // concepto se dejan sin marcar (el texto describe ese mismo concepto).
    const std::vector<std::u32string>* own = nullptr;
    if (const size_t h = input.find(U"Header"); h != std::u32string::npos) {
        const size_t start = h + 7;
        const std::u32string header = start <= input.size() ? input.substr(start, input.find(U'<', start) - start) : U"";
        if (auto it = byKeyword_.find(header); it != byKeyword_.end()) own = &entries_[static_cast<size_t>(it->second)].keywords;
    }
    // Todas las apariciones (posición, palabra clave), con el árbol.
    const int n = static_cast<int>(input.size());
    std::vector<std::pair<int, int>> found;  // (índice de la palabra clave, posición)
    for (int p = 0; p < n; ++p) {
        int node = 0;
        for (int q = p; q < n; ++q) {
            auto it = trieEdges_.find((static_cast<uint64_t>(node) << 21) | (input[static_cast<size_t>(q)] & 0x1FFFFF));
            if (it == trieEdges_.end()) break;
            node = it->second;
            if (trieKeyword_[static_cast<size_t>(node)] >= 0) found.emplace_back(trieKeyword_[static_cast<size_t>(node)], p);
        }
    }
    if (found.empty()) return input;
    std::sort(found.begin(), found.end());
    // Como el original: palabra a palabra (de la más larga a la más corta) y, de cada una, sus apariciones de
    // izquierda a derecha (tras una, la búsqueda sigue donde acaba). Las que caen sobre una ya marcada no existen
    // en el texto del original; la casilla de al lado de una marcada es '<' o '>' (no es una letra); y una que
    // empieza en la segunda letra del texto no mira la primera (num2 > 0).
    std::vector<int> claim(static_cast<size_t>(n), -1);
    int current = -1, searchFrom = 0;
    for (const auto& [k, p] : found) {
        if (k != current) {
            current = k;
            searchFrom = 0;
        }
        const int len = static_cast<int>(keywords_[static_cast<size_t>(k)].size());
        if (p < searchFrom) continue;
        bool overlaps = false;
        for (int i = p; i < p + len && !overlaps; ++i) overlaps = claim[static_cast<size_t>(i)] >= 0;
        if (overlaps) continue;
        searchFrom = p + len;
        const int after = p + len;
        const bool letterAfter = after < n && claim[static_cast<size_t>(after)] < 0 && isLetter(input[static_cast<size_t>(after)]);
        const bool letterBefore = p >= 2 && claim[static_cast<size_t>(p - 1)] < 0 && isLetter(input[static_cast<size_t>(p - 1)]);
        if (letterAfter || letterBefore) continue;
        for (int i = p; i < p + len; ++i) claim[static_cast<size_t>(i)] = k;
    }
    std::u32string out;
    out.reserve(input.size() + 32);
    for (int i = 0; i < n;) {
        const int k = claim[static_cast<size_t>(i)];
        if (k < 0) {
            out += input[static_cast<size_t>(i++)];
            continue;
        }
        const std::u32string& keyword = keywords_[static_cast<size_t>(k)];
        if (own && std::find(own->begin(), own->end(), keyword) != own->end()) out += keyword;
        else out += U"<tag>" + keyword + U"</tag>";
        i += static_cast<int>(keyword.size());
    }
    return out;
}

namespace {
uint32_t gDefaultColor = 0xFF55CC00u;  // (0, 204, 85) en ABGR
}
void setDefaultTooltipColor(uint32_t rgba) { gDefaultColor = rgba; }
uint32_t defaultTooltipColor() { return gDefaultColor; }

void setTooltipCategories(const TooltipCategory* rules, const TooltipCategory* lore) {
    gRules = rules;
    gLore = lore;
}
const TooltipCategory* rulesTooltips() { return gRules; }
const TooltipCategory* loreTooltips() { return gLore; }

void requestTooltip(const std::string& text, const TooltipCategory* category) {
    gRequested = true;
    gRequestText = text;
    gRequestCategory = category;
}

bool takeTooltipRequest(std::string& text, const TooltipCategory*& category) {
    if (!gRequested) return false;
    gRequested = false;
    text = gRequestText;
    category = gRequestCategory;
    return true;
}

}  // namespace skald::ui
