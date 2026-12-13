#pragma once

#include <string>

#include "core/Assets.h"
#include "game/GameData.h"

// Lo que los ajustes de letra (FontSettings) cambian en la interfaz: la fuente y los colores de las
// descripciones (FontContainer.getSmallDescriptionFont, C64Color.SmallText*), el contorno de las letras en vez de
// la sombra y el color de fondo de los textos (las imágenes "…Brown" / "…Black").
namespace skald::textstyle {

const Font& descriptionFont(const GameData& data);
Color32 textColor(const GameData& data);    // SmallTextColor ("" = transparente)
Color32 quoteColor(const GameData& data);   // SmallTextQuoteColor
Color32 shadowColor(const GameData& data);  // SmallTextShadowColor
// FontSettings.getTextBackgroundColor: "" (Classic), "brown" (Dark) o "black" (Black).
const char* backgroundSuffix();
// La imagen de fondo con el sufijo del ajuste (si no existe esa versión, la normal).
const Image* background(Assets& assets, const std::string& path);
// Lo que lee la interfaz al crear las letras: el color de las citas y el contorno.
void applyToInterface(const GameData& data);

}  // namespace skald::textstyle
