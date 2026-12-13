#pragma once

#include <string>
#include <vector>

namespace skald {

// Partidas guardadas (SkaldSaveControl). Cada una es un archivo de texto con la cabecera que se ve al elegirla
// (fecha, protagonista, mapa…; acaba en "<HEADER_END>", como en el original) y, en la línea siguiente, el estado
// del juego en JSON. El formato es propio: no se pueden cargar las partidas del original (BinaryFormatter de .NET).
namespace saves {

constexpr const char* kExtension = ".skv";
constexpr const char* kHeaderEnd = "<HEADER_END>";
constexpr int kFormatVersion = 1;

struct Slot {
    std::string name;    // el nombre del archivo sin la extensión (SkaldBaseObject id y nombre)
    std::string header;  // viewFileHeader
};

// SkaldSaveControl.getSavePathContent: las partidas de la carpeta, por nombre.
std::vector<Slot> list(const std::string& dir);
std::string path(const std::string& dir, const std::string& name);
std::string lastSaved(const std::string& dir);  // getLastSavedFile ("" si no hay)
void setLastSaved(const std::string& dir, const std::string& name);
bool isLastSaveCached(const std::string& dir);
bool remove(const std::string& dir, const std::string& name);
bool copy(const std::string& dir, const std::string& name);                               // "_copy"
bool rename(const std::string& dir, const std::string& name, const std::string& newName);  // renameSave
std::string safeName(const std::string& dir, std::string name);  // createSafeSaveName: añade "_copy" si existe
bool isValidName(const std::string& name);                        // isNameAValidFileName

}  // namespace saves
}  // namespace skald
