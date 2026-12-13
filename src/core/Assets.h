#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "core/Image.h"

namespace skald {

using Json = nlohmann::json;

// Acceso a datos_convertidos/ (en Vita, ux0:data/skald/). Equivale a Resources.Load + los búferes
// de imágenes de TextureTools (fullImageBuffer / imageBuffer): todo se carga bajo demanda y se cachea.
class Assets {
public:
    explicit Assets(std::string dataRoot);

    const std::string& root() const { return root_; }

    // Lee un archivo relativo a la raíz de datos. Devuelve false si no existe.
    bool readFile(const std::string& relPath, std::string& out) const;
    // Lee y parsea un JSON. Si falla, registra el error y devuelve null.
    Json readJson(const std::string& relPath) const;

    // Rutas de imagen como las del juego, sin extensión y sin importar mayúsculas:
    // "Images/Tiles/Houses" -> images/tiles/houses.png. Devuelve nullptr si no existe.
    // 'required': si falta, se avisa en el registro (las versiones opcionales, como los fondos "…brown", no).
    const Image* image(const std::string& path, bool required = true);
    const Image* subImage(const std::string& path, int sub, int columns = 4);
    // Letra de una fuente: hoja de 9 columnas, recortada (TextureTools.getLetterSubImageTextureData).
    const Image* letter(const std::string& path, int index);
    // Todas las letras de una fuente de una vez (una sola búsqueda por texto en lugar de una por letra).
    static constexpr int kGlyphCount = 89;
    using GlyphSet = std::array<const Image*, kGlyphCount>;
    const GlyphSet& glyphs(const std::string& path);

    static std::string normalize(const std::string& path);

private:
    std::string root_;
    std::unordered_map<std::string, std::unique_ptr<Image>> images_;  // nullptr = no existe
    std::map<std::tuple<std::string, int, int>, Image> subImages_;
    std::map<std::pair<std::string, int>, Image> letters_;
    std::unordered_map<std::string, GlyphSet> glyphSets_;
};

}  // namespace skald
