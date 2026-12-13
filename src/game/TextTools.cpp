#include "game/TextTools.h"

#include <cctype>
#include <cmath>
#include <cstdint>

namespace skald {
namespace text {

std::string addColor(const std::string& s, const char* colorTag) { return colorTag + s + tags::kClose + "\t"; }

std::string nameValuePair(const std::string& name, const std::string& value) {
    return addColor(name, tags::kAttributeName) + tags::kAttributeValue + value + tags::kClose;
}

std::string plusMinus(int value) { return (value >= 0 ? "+" : "") + std::to_string(value); }

std::string plusMinus(float value) { return (value >= 0.0f ? "+" : "") + floatToString(value); }

std::string fixed(float value, int decimals) {
    // Sin printf("%f"): la libc de la Vita no lo hace bien. Redondeo "lejos del cero", como C#.
    const bool negative = value < 0.0f;
    double v = std::fabs(static_cast<double>(value));
    int64_t scale = 1;
    for (int i = 0; i < decimals; ++i) scale *= 10;
    const int64_t total = static_cast<int64_t>(std::floor(v * static_cast<double>(scale) + 0.5));
    const int64_t whole = total / scale;
    std::string result = (negative && total != 0 ? "-" : "") + std::to_string(static_cast<long>(whole));
    if (decimals > 0) {
        std::string fraction = std::to_string(static_cast<long>(total % scale));
        while (static_cast<int>(fraction.size()) < decimals) fraction = "0" + fraction;
        result += "." + fraction;
    }
    return result;
}

std::string floatToString(float value) {
    std::string s = fixed(value, 6);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

std::string removeTrailingComma(std::string s) {
    if (s.empty()) return s;
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    if (!s.empty() && s.back() == ',') s.pop_back();
    return s;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool cultureLess(const std::string& a, const std::string& b) {
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        const int ca = std::tolower(static_cast<unsigned char>(a[i])), cb = std::tolower(static_cast<unsigned char>(b[i]));
        if (ca != cb) return ca < cb;
    }
    if (a.size() != b.size()) return a.size() < b.size();
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return std::islower(static_cast<unsigned char>(a[i])) != 0;
    }
    return false;
}

std::string listLine(const std::vector<std::string>& list, const std::string& prefix) {
    std::string s;
    for (const std::string& item : list) s += prefix + item + ", ";
    return removeTrailingComma(s);
}

std::string listLineWithAnd(const std::vector<std::string>& list) {
    if (list.size() < 2) return listLine(list);
    std::string s;
    for (size_t i = 0; i < list.size(); ++i) {
        s += list[i];
        if (i + 2 < list.size()) s += ", ";
        else if (i + 2 == list.size()) s += " and ";
    }
    return s;
}

}  // namespace text
}  // namespace skald
