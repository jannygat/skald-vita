#include "core/Assets.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb/stb_image.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "core/Log.h"
#include "core/Profile.h"

namespace skald {

Assets::Assets(std::string dataRoot) : root_(std::move(dataRoot)) {
    if (!root_.empty() && root_.back() != '/' && root_.back() != '\\') root_ += '/';
}

std::string Assets::normalize(const std::string& path) {
    std::string out = path;
    std::replace(out.begin(), out.end(), '\\', '/');
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return std::tolower(c); });
    return out;
}

bool Assets::readFile(const std::string& relPath, std::string& out) const {
    std::ifstream file(root_ + relPath, std::ios::binary);
    if (!file) return false;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    out = buffer.str();
    return true;
}

Json Assets::readJson(const std::string& relPath) const {
    prof::Scope profile(prof::DataLoad);
    std::string text;
    if (!readFile(relPath, text)) {
        logError("No se encuentra %s%s", root_.c_str(), relPath.c_str());
        return nullptr;
    }
    Json json = Json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (json.is_discarded()) {
        logError("JSON inválido: %s", relPath.c_str());
        return nullptr;
    }
    return json;
}

const Image* Assets::image(const std::string& path, bool required) {
    const std::string key = normalize(path);
    auto it = images_.find(key);
    if (it != images_.end()) return it->second.get();

    prof::Scope profile(prof::ImageLoad);
    std::unique_ptr<Image> loaded;
    std::string bytes;
    if (readFile(key + ".png", bytes)) {
        int w = 0, h = 0, channels = 0;
        unsigned char* rgba = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                                    static_cast<int>(bytes.size()), &w, &h, &channels, 4);
        if (rgba) {
            loaded = std::make_unique<Image>(Image::fromTopDownRGBA(w, h, rgba));
            stbi_image_free(rgba);
        } else {
            logError("No se pudo decodificar %s.png: %s", key.c_str(), stbi_failure_reason());
        }
    } else if (required) {
        logError("Falta la imagen %s.png", key.c_str());
    }
    const Image* result = loaded.get();
    images_[key] = std::move(loaded);  // también se cachean las que faltan, para avisar una sola vez
    return result;
}

const Image* Assets::subImage(const std::string& path, int sub, int columns) {
    const auto key = std::make_tuple(normalize(path), sub, columns);
    auto it = subImages_.find(key);
    if (it != subImages_.end()) return &it->second;
    const Image* sheet = image(path);
    if (!sheet) return nullptr;
    return &subImages_.emplace(key, sheet->subImage(sub, columns)).first->second;
}

const Assets::GlyphSet& Assets::glyphs(const std::string& path) {
    auto it = glyphSets_.find(path);
    if (it != glyphSets_.end()) return it->second;
    GlyphSet set{};
    for (int i = 0; i < kGlyphCount; ++i) set[i] = letter(path, i);
    return glyphSets_.emplace(path, set).first->second;
}

const Image* Assets::letter(const std::string& path, int index) {
    const auto key = std::make_pair(normalize(path), index);
    auto it = letters_.find(key);
    if (it != letters_.end()) return &it->second;
    const Image* sheet = image(path);
    if (!sheet) return nullptr;
    return &letters_.emplace(key, sheet->subImage(index, 9).trimmedLetter()).first->second;
}

}  // namespace skald
