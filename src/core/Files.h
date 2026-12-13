#pragma once

#include <string>
#include <vector>

namespace skald::files {

// Operaciones con archivos para las partidas guardadas (PC y Vita: newlib de la Vita implementa estas llamadas
// POSIX con sceIo). Las rutas pueden ser relativas (PC) o absolutas ("ux0:data/skald/...").

bool exists(const std::string& path);
bool makeDirectory(const std::string& path);  // crea la carpeta (y las de encima) si no existe
bool readText(const std::string& path, std::string& out);
bool writeText(const std::string& path, const std::string& text);  // a un temporal y luego lo cambia de nombre
bool remove(const std::string& path);
bool rename(const std::string& from, const std::string& to);
bool copy(const std::string& from, const std::string& to);
// Nombres (sin carpeta) de los archivos de 'dir' que acaban en 'extension', por orden alfabético.
std::vector<std::string> list(const std::string& dir, const std::string& extension);
std::string join(const std::string& dir, const std::string& name);

}  // namespace skald::files
