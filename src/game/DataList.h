#pragma once

#include <string>
#include <utility>
#include <vector>

#include "game/TextTools.h"

namespace skald {

// SkaldDataList: lista de entradas que muestran las fichas (una cabecera con el nombre de la lista, entradas
// "nombre <tab> valor" y líneas vacías). Cada entrada guarda ya el texto de su botón y su descripción completa
// con cabecera, que es lo único que necesitan las fichas.
struct DataListEntry {
    enum class Kind { Entry, Header, Space };
    Kind kind = Kind::Entry;
    std::string id;
    std::string listName;     // getListName: lo que pone el botón
    std::string description;  // getFullDescriptionAndHeader: lo que sale a la derecha al elegirla
    std::string imagePath;
    std::string name, value, body;  // SkaldListDataObject: nombre, valor y descripción (para retocarlos)
    // Vuelve a componer el botón y la descripción tras cambiar name/value/body (setName, setValue…).
    void compose();
};

class DataList {
public:
    DataList() = default;
    // new SkaldDataList(name, description): con nombre, empieza con su cabecera.
    DataList(const std::string& name, const std::string& description) {
        if (!name.empty()) addHeader(name, description);
    }

    // addEntry(id, name, value, description): "nombre <tab> valor" (sin valor, solo el nombre).
    void addEntry(const std::string& id, const std::string& name, const std::string& value, const std::string& description) {
        DataListEntry e;
        e.id = id;
        e.name = name;
        e.value = value;
        e.body = description;
        e.compose();
        entries_.push_back(std::move(e));
    }
    const DataListEntry* find(const std::string& id) const {  // getObject(id)
        for (const DataListEntry& e : entries_) {
            if (e.id == id) return &e;
        }
        return nullptr;
    }
    // addEntry con el texto del botón y la descripción completa ya hechos (addEntry(SkaldBaseObject)).
    void addCustom(const std::string& id, const std::string& listName, const std::string& fullDescription,
                   const std::string& imagePath = "") {
        DataListEntry e;
        e.id = id;
        e.listName = listName;
        e.description = fullDescription;
        e.imagePath = imagePath;
        entries_.push_back(std::move(e));
    }
    // SkaldListHeaderDataObject: el nombre en cian (<Header>).
    void addHeader(const std::string& name, const std::string& description) {
        DataListEntry e;
        e.kind = DataListEntry::Kind::Header;
        e.id = "HEADER";
        e.listName = std::string(tags::kHeader) + name + tags::kHeaderClose;
        e.description = fullDescription(name, description);
        entries_.push_back(std::move(e));
    }
    // SkaldEmptyListLineObject: una línea en blanco (" ").
    void addSpace() {
        DataListEntry e;
        e.kind = DataListEntry::Kind::Space;
        e.id = "EMPTY";
        e.listName = " ";
        e.description = fullDescription(" ", " ");
        entries_.push_back(std::move(e));
    }

    const std::vector<DataListEntry>& entries() const { return entries_; }
    std::vector<DataListEntry>& entries() { return entries_; }
    size_t size() const { return entries_.size(); }
    bool empty() const { return entries_.empty(); }

    // TextTools.formatFullDesription: "<Header>NOMBRE</Header>\n\n" + texto.
    static std::string fullDescription(const std::string& header, const std::string& body) {
        std::string s;
        if (!header.empty()) s = std::string(tags::kHeader) + text::upper(header) + tags::kHeaderClose + "\n\n";
        return s + body;
    }

private:
    std::vector<DataListEntry> entries_;
};

inline void DataListEntry::compose() {
    listName = value.empty() ? name : text::nameValuePair(name, value);
    description = DataList::fullDescription(name, body);
}

}  // namespace skald
