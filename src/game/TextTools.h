#pragma once

#include <string>
#include <vector>

namespace skald {

// Etiquetas de color de C64Color (getColorTag: "<color=#hex>"), con los valores del original.
namespace tags {
constexpr const char* kBlack = "<color=#000000>";
constexpr const char* kWhite = "<color=#ffffff>";
constexpr const char* kGrayDark = "<color=#4A4A4A>";
constexpr const char* kGray = "<color=#7B7B7B>";
constexpr const char* kGrayLight = "<color=#B2B2B2>";
constexpr const char* kRed = "<color=#813338>";
constexpr const char* kRedLight = "<color=#BB776D>";
constexpr const char* kBrown = "<color=#5C4700>";
constexpr const char* kBrownLight = "<color=#905F25>";
constexpr const char* kYellow = "<color=#EDF171>";
constexpr const char* kGreen = "<color=#56AC4D>";
constexpr const char* kGreenLight = "<color=#A9FF9F>";
constexpr const char* kCyan = "<color=#75CEC8>";
constexpr const char* kBlueLight = "<color=#706DEB>";
constexpr const char* kViolet = "<color=#8E3C97>";
constexpr const char* kHeader = "<Header>";
constexpr const char* kHeaderClose = "</Header>";
constexpr const char* kClose = "</color>";
constexpr const char* kAttributeName = kGrayLight;   // ATTRIBUTE_NAME_TAG
constexpr const char* kAttributeValue = kWhite;      // ATTRIBUTE_VALUE_TAG
}  // namespace tags

// TextTools del original.
namespace text {
// addColor: el texto en su color seguido de un tabulador (la columna de los valores).
std::string addColor(const std::string& s, const char* colorTag);
// formateNameValuePair: nombre gris claro + tabulador + valor blanco.
std::string nameValuePair(const std::string& name, const std::string& value);
// formatePlusMinus: "+3", "-1" (el 0 lleva "+").
std::string plusMinus(int value);
std::string plusMinus(float value);
// float.ToString() de C# (cultura invariante): sin ceros sobrantes ("2", "2.5", "0.25").
std::string floatToString(float value);
// float.ToString("0.0") / ("0.00").
std::string fixed(float value, int decimals);
// removeTrailingComma: quita espacios finales y una coma final.
std::string removeTrailingComma(std::string s);
// string.ToUpper() (solo letras ASCII; el resto se queda igual).
std::string upper(std::string s);
// printListLine: "a, b, c" (cada uno con 'prefix' delante).
std::string listLine(const std::vector<std::string>& list, const std::string& prefix = "");
// string.Compare(a, b) < 0 con la cultura por defecto (SkaldBaseList.doesObjectSortBeforeAnotherItem): sin
// distinguir mayúsculas y, si empatan, la minúscula antes (aproximación suficiente para los nombres del juego).
bool cultureLess(const std::string& a, const std::string& b);
// printListLineWithAnd: "a, b and c".
std::string listLineWithAnd(const std::vector<std::string>& list);
}  // namespace text

}  // namespace skald
