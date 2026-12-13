#include "game/World.h"

#include "core/Log.h"
#include "game/Character.h"

namespace skald {

std::vector<std::string> World::loadedIds() const {
    std::vector<std::string> ids;
    for (const auto& [id, map] : maps_) ids.push_back(id);
    return ids;
}

Map* World::map(const std::string& id, bool populate) {
    if (id.empty()) return nullptr;
    auto it = maps_.find(id);
    if (it != maps_.end()) return it->second.get();

    auto loaded = std::make_unique<Map>();
    if (!loaded->load(assets_, data_, id)) {
        logError("No se puede cargar el mapa %s", id.c_str());
        return nullptr;
    }
    Map* result = loaded.get();
    result->setCalendar(&calendar_);
    // MapTileGrid.populateTileMap: cada personaje del mapa se crea (los únicos, si ya existen, se mueven aquí) y
    // queda en su casilla de este mapa; Map.populateMap los pone en las casillas al entrar.
    std::unordered_map<int, Character*> spawned;
    if (!populate && items_) result->setItemFactory(items_);
    if (characters_ && populate) {
        for (const Map::CharacterSpawn& s : result->characterSpawns()) {
            Character* c = characters_(s.id);
            if (!c) {
                logError("Falta el personaje %s en %s, casilla %d/%d", s.id.c_str(), id.c_str(), s.x, s.y);
                continue;
            }
            if (c->isPC()) continue;  // (un único que ya está en el grupo)
            c->setTilePosition(s.x, s.y, id);
            c->snapToGrid();
            spawned[s.y * result->width() + s.x] = c;
        }
    }
    if (items_ && populate) {
        // MapTileGrid al crear las casillas: el equipo de cada contenedor (Prop.applyLoadoutToTile) y los
        // objetos que el mapa pone en el suelo.
        result->setItemFactory(items_);
        for (const MapProp& prop : result->props()) {
            if (prop.data->container && !prop.data->loadout.empty()) {
                items_->applyLoadout(prop.data->loadout, *result->tileInventory(prop.x, prop.y));
            }
        }
        for (const Map::ItemLoadout& l : result->itemLoadouts()) {
            // Con un personaje en la casilla, el equipo es suyo (lo soltará al morir).
            auto who = spawned.find(l.y * result->width() + l.x);
            Inventory* target = (who != spawned.end() && who->second->inventory()) ? who->second->inventory() : result->tileInventory(l.x, l.y);
            if (!items_->applyLoadout(l.id, *target)) {
                logError("Equipo erróneo en %s, casilla %d/%d", id.c_str(), l.x, l.y);
            }
        }
    }
    maps_[id] = std::move(loaded);  // se guarda antes de enlazar el de arriba: así un ciclo no se repite sin fin
    // Map.getMapAboveForDrawing: solo si el mapa se dibuja "en cubo".
    const MapMeta* meta = result->meta();
    if (meta && meta->drawAsCube && !meta->mapAboveId.empty()) result->setAbove(map(meta->mapAboveId, populate));
    return result;
}

}  // namespace skald
