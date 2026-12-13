#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "core/Assets.h"
#include "game/GameData.h"
#include "game/Map.h"

namespace skald {

class SaveData;

// Todos los mapas visitados, con su estado (puertas abiertas, niebla descubierta, posición del grupo…).
// Equivale a la caché de GameData.getMap del original: un mapa se carga la primera vez que se pide y se
// conserva. El mapa superior de un mapa (techos) es el mismo objeto que se usa al subir a él.
class World {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    World(Assets& assets, const GameData& data, const Calendar& calendar)
        : assets_(assets), data_(data), calendar_(calendar) {}

    // Nulo si el mapa no existe o no se puede cargar. Con 'populate' en false (al cargar una partida) no se crean
    // sus personajes ni se llenan sus contenedores: lo pone después la partida guardada.
    Map* map(const std::string& id, bool populate = true);
    std::vector<std::string> loadedIds() const;
    // Para los objetos de los mapas (contenedores y suelo). Sin ella, los mapas se cargan vacíos.
    void setItemFactory(ItemFactory* factory) { items_ = factory; }
    // GameData.instantiateCharacter: para los personajes que pone cada mapa la primera vez que se carga.
    void setCharacterFactory(std::function<Character*(const std::string&)> factory) { characters_ = std::move(factory); }
    size_t loadedCount() const { return maps_.size(); }

private:
    Assets& assets_;
    const GameData& data_;
    const Calendar& calendar_;
    ItemFactory* items_ = nullptr;
    std::function<Character*(const std::string&)> characters_;
    std::unordered_map<std::string, std::unique_ptr<Map>> maps_;
};

}  // namespace skald
