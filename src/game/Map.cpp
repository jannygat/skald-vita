#include "game/Map.h"

#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Character.h"
#include "game/Party.h"

namespace skald {

namespace {
std::string upperAscii(std::string s) {
    for (char& ch : s) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    return s;
}
}  // namespace

namespace {

// Rango alrededor del grupo que se recalcula en cada paso: longestTileMapDimension / 2 + 5.
constexpr int kUpdateRange = 23 / 2 + 5;
constexpr float kViewDistance = 5.99f;  // Map.viewDistance (no se lee de visionRange en el original)
constexpr int kViewHalfWidth = 11;
constexpr int kViewHalfHeight = 8;

// Mathf.RoundToInt redondea los .5 al par más cercano, igual que nearbyint en el modo por defecto.
int roundToInt(float v) { return static_cast<int>(std::nearbyint(v)); }
// Mathf.Sign devuelve 1 para el 0.
float sign(float v) { return v >= 0.0f ? 1.0f : -1.0f; }
float linearDistance(int x1, int y1, int x2, int y2) {
    const float dx = static_cast<float>(x1 - x2), dy = static_cast<float>(y1 - y2);
    return std::sqrt(dx * dx + dy * dy);
}

// MapTile.applyTerrain: los indicadores se acumulan capa a capa. Las imágenes se resuelven aquí una sola
// vez para que el dibujado de cada fotograma no tenga que construir rutas ni buscar en cachés.
void applyTerrain(Assets& assets, MapCell& cell, const TerrainTile& t, int subImage) {
    if (t.overlay) cell.overlay = true;
    if (!t.animation.empty()) {
        cell.animation = t.animation;
        for (int f = 0; f < 4; ++f) cell.animationFrames[f] = assets.subImage("images/animations/" + t.animation, f);
    }
    if (t.forceOutside) cell.forceOutside = true;
    if (t.animateAsWater) cell.animateAsWater = true;
    if (t.drawBehind) cell.drawBehind = true;
    if (t.noVisibility) cell.noVisibility = true;
    if (t.impassable) cell.impassable = true;
    if (t.water) cell.water = true;
    if (t.npcBlocked) cell.npcBlocked = true;
    if (t.concealed) cell.concealment = true;
    if (t.infoTile && !t.description.empty()) cell.info = &t;
    if (t.infoTile && !t.title.empty()) cell.nameTile = &t;
    if (t.infoTile) {
        if (!t.id.empty()) cell.idTile = &t;
        if (t.encounterChance != 0) cell.encounterChance = t.encounterChance;
        if (!t.encounterMaps.empty()) cell.encounterMaps = &t.encounterMaps;
    }
    if (t.light != 0) cell.light = t.light;

    TileLayer layer;
    layer.terrain = &t;
    layer.subImage = subImage;
    if (!t.technical && !t.infoTile && !t.modelPath.empty()) {
        layer.image = assets.subImage("images/tiles/" + t.modelPath, subImage, t.sheetWidth);
    }
    cell.layers.push_back(layer);
    cell.voidTile = false;
}

// MapTileGrid.neighboursDict: clave 1111 + 1000 (arriba) + 100 (derecha) + 10 (abajo) + 1 (izquierda).
int lookupNeighbourSubImage(int key) {
    switch (key) {
        case 1111: return 0;
        case 2111: return 4;
        case 1121: return 12;
        case 1211: return 13;
        case 1112: return 15;
        case 2121: return 8;
        case 1212: return 14;
        case 2211: return 1;
        case 1221: return 9;
        case 1122: return 11;
        case 2112: return 3;
        case 1222: return 10;
        case 2122: return 7;
        case 2212: return 2;
        case 2221: return 5;
        case 2222: return 6;
        default: return 0;
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Carga

bool Map::load(Assets& assets, const GameData& data, const std::string& id) {
    Json json = assets.readJson("maps/" + id + ".json");
    if (json.is_null()) return false;

    id_ = id;
    meta_ = data.mapMeta(id);
    width_ = json.at("width").get<int>();
    height_ = json.at("height").get<int>();
    const int size = width_ * height_;

    std::vector<const TerrainTile*> tilesets;
    for (const Json& name : json.at("tilesets")) {
        const TerrainTile* t = data.terrain(name.get<std::string>());
        if (!t) logError("Mapa %s: tileset desconocido %s", id.c_str(), name.get<std::string>().c_str());
        tilesets.push_back(t);
    }

    // Igual que MapTileGrid.populateTileMap: primero todas las capas "Ground", luego las demás.
    struct Entry {
        const TerrainTile* terrain;
        int sub;
    };
    std::vector<std::vector<Entry>> ground(size), walls(size);
    for (const Json& layer : json.at("layers")) {
        const bool isGround = layer.at("name").get<std::string>().find("Ground") != std::string::npos;
        const Json& ts = layer.at("tileset");
        const Json& sub = layer.at("subimage");
        for (int i = 0; i < size; ++i) {
            const int t = ts[i].get<int>();
            if (t < 0 || !tilesets[t]) continue;
            (isGround ? ground : walls)[i].push_back({tilesets[t], sub[i].get<int>()});
        }
    }

    cells_.assign(size, MapCell());
    states_.assign(size, TileState());
    parties_.assign(size, nullptr);
    deadParties_.assign(size, nullptr);
    ownedParties_.clear();
    for (int i = 0; i < size; ++i) {
        MapCell& cell = cells_[i];
        cell.groundLayers = std::max(1, static_cast<int>(ground[i].size()));
        for (const Entry& e : ground[i]) applyTerrain(assets, cell, *e.terrain, e.sub);
        for (const Entry& e : walls[i]) applyTerrain(assets, cell, *e.terrain, e.sub);
    }

    props_.clear();
    for (const Json& p : json.at("props")) {
        const std::string propId = p.at("id").get<std::string>();
        const PropData* pd = data.prop(propId);
        const int x = p.at("x").get<int>(), y = p.at("y").get<int>();
        if (!pd || !isValid(x, y)) {
            logError("Mapa %s: prop desconocido %s", id.c_str(), propId.c_str());
            continue;
        }
        cells_[y * width_ + x].prop = static_cast<int>(props_.size());  // como el original: el último gana
        props_.push_back(makeProp(pd, x, y, assets));
    }
    setGuestProps();

    characterSpawns_.clear();
    if (json.contains("characters") && json["characters"].is_array()) {
        for (const Json& c : json["characters"]) {
            CharacterSpawn s;
            s.x = c.value("x", 0);
            s.y = c.value("y", 0);
            s.id = c.value("id", "");
            if (isValid(s.x, s.y) && !s.id.empty()) characterSpawns_.push_back(std::move(s));
        }
    }

    itemLoadouts_.clear();
    if (json.contains("items") && json["items"].is_array()) {
        for (const Json& item : json["items"]) {
            ItemLoadout l;
            l.x = item.value("x", 0);
            l.y = item.value("y", 0);
            l.id = item.value("id", "");
            if (isValid(l.x, l.y) && !l.id.empty()) itemLoadouts_.push_back(std::move(l));
        }
    }

    above_ = nullptr;
    drawOverlay_ = true;
    partyX_ = meta_ ? meta_->startX : 0;  // el constructor de Map coloca al grupo en startX/startY
    partyY_ = meta_ ? meta_->startY : 0;
    firstTimeEnterPending_ = true;
    firstTimeLeavePending_ = true;
    logInfo("Mapa %s cargado (%dx%d, %u props)", id.c_str(), width_, height_, static_cast<unsigned>(props_.size()));
    return true;
}

Inventory* Map::tileInventory(int x, int y) {
    if (!isValid(x, y) || !items_) return nullptr;
    // MapTile.getInventory: si la casilla es parte de un contenedor más grande, el de la casilla del prop.
    if (const MapProp* prop = propAt(x, y); prop && prop->data->container && (prop->x != x || prop->y != y)) {
        x = prop->x;
        y = prop->y;
    }
    auto& slot = inventories_[y * width_ + x];
    if (!slot) slot = items_->makeInventory();
    return slot.get();
}

Inventory* Map::existingTileInventory(int x, int y) const {
    if (!isValid(x, y)) return nullptr;
    if (const MapProp* prop = propAt(x, y); prop && prop->data->container && (prop->x != x || prop->y != y)) {
        x = prop->x;
        y = prop->y;
    }
    auto it = inventories_.find(y * width_ + x);
    return it == inventories_.end() ? nullptr : it->second.get();
}

namespace {
// Las imágenes de los fotogramas que usa una tira (getSubImageTextureData de images/animations/<animation>).
void resolveAnimationFrames(MapProp& prop, Assets& assets, const AnimationDef& def) {
    if (prop.data->animation.empty()) return;
    int last = 0;
    for (int f : def.frames) last = std::max(last, f);
    if (last > 255) last = 255;
    const size_t old = prop.animationFrames.size();
    if (static_cast<size_t>(last) < old) return;
    prop.animationFrames.resize(static_cast<size_t>(last) + 1);
    for (size_t f = old; f < prop.animationFrames.size(); ++f) {
        prop.animationFrames[f] = assets.subImage("images/animations/" + prop.data->animation, static_cast<int>(f));
    }
}
}  // namespace

void MapProp::tickAnimation(const GameData& data) {
    if (!dynamicAnimation) {
        animation.tick();
        shownFrame = animation.frame();
        return;
    }
    // DynamicAnimationContainer.getDynamicAnimationFrame
    dynamicAnimation->tick();
    shownFrame = dynamicAnimation->frame();
    if (dynamicAnimation->isDead()) {
        const std::string next = dynamicAnimation->def().exitTarget;
        dynamicAnimation.reset();
        dynamicAnimationId.clear();
        if (const AnimationDef* def = next.empty() ? nullptr : data.animation(next)) {
            dynamicAnimation.emplace(*def);
            dynamicAnimationId = next;
        }
    }
}

bool Map::setPropDynamicAnimation(MapProp& prop, const std::string& animationId, const GameData& data, Assets& assets) {
    const AnimationDef* def = data.animation(animationId);
    if (!def) return false;
    prop.dynamicAnimation.emplace(*def);
    prop.dynamicAnimationId = animationId;
    // Los fotogramas de esta y de las que la siguen (exitTarget), para no leer imágenes al dibujar.
    for (int i = 0; def && i < 8; ++i) {
        resolveAnimationFrames(prop, assets, *def);
        def = def->exitTarget.empty() ? nullptr : data.animation(def->exitTarget);
    }
    return true;
}

MapProp Map::makeProp(const PropData* pd, int x, int y, Assets& assets) const {
    // GameData.instantiateProp: el estado dinámico empieza con los valores de los datos.
    MapProp prop;
    prop.data = pd;
    prop.x = x;
    prop.y = y;
    prop.active = pd->active;
    prop.locked = pd->locked;
    prop.impassable = pd->impassable;
    prop.noVisibility = pd->noVisibility;
    prop.hidden = pd->hidden;
    prop.trap = pd->trap;
    prop.modelPath = pd->modelPath;
    if (!pd->modelPath.empty()) prop.image = assets.image("images/props/" + pd->modelPath);
    if (pd->animationStrip) prop.animation = AnimationStrip(*pd->animationStrip);  // Prop: setBaseAnimation
    prop.shownFrame = prop.animation.frame();
    resolveAnimationFrames(prop, assets, prop.animation.def());
    if (pd->light > 0) {  // Prop.getLightModel: "Round2Yellow" por defecto
        prop.lightImage = assets.image("images/light/" + (pd->lightModel.empty() ? std::string("Round2Yellow") : pd->lightModel));
    }
    return prop;
}

std::vector<MapProp*> Map::propsById(const std::string& id) {
    std::vector<MapProp*> out;
    const std::string key = upperAscii(id);
    for (MapProp& p : props_) {
        if (!p.removed && upperAscii(p.data->id) == key) out.push_back(&p);
    }
    return out;
}

MapProp* Map::propByIdFirst(const std::string& id) {
    const std::vector<MapProp*> list = propsById(id);
    return list.empty() ? nullptr : list.front();
}

void Map::deletePropAt(int x, int y) {
    if (!isValid(x, y)) return;
    MapCell& c = cells_[y * width_ + x];
    if (c.guestProp >= 0) {
        MapProp& guest = props_[static_cast<size_t>(c.guestProp)];
        c.guestProp = -1;
        if (!guest.removed) deletePropAt(guest.x, guest.y);
    }
    if (c.prop >= 0) {
        props_[static_cast<size_t>(c.prop)].removed = true;  // setToBeRemoved + clearTilePosition
        c.prop = -1;
    }
}

MapProp* Map::placeProp(const PropData* pd, int x, int y, Assets& assets) {
    if (!pd || !isValid(x, y)) return nullptr;
    MapCell& c = cells_[y * width_ + x];
    if (c.prop >= 0) deletePropAt(x, y);  // MapTile.setProp: la casilla tenía otro
    const int index = static_cast<int>(props_.size());
    props_.push_back(makeProp(pd, x, y, assets));
    cells_[y * width_ + x].prop = index;
    MapProp& prop = props_.back();
    // MapTile.setProp -> Prop.applyLoadoutToTile
    if (items_ && prop.data->container && !prop.data->loadout.empty()) items_->applyLoadout(prop.data->loadout, *tileInventory(x, y));
    setGuestsOf(index);
    return &prop;
}

void Map::setGuestsOf(int index) {
    const MapProp& prop = props_[static_cast<size_t>(index)];
    const int w = prop.data->tileWidth, h = prop.data->tileHeight;
    if (w <= 1 && h <= 1) return;
    for (int i = 0; i < w; ++i) {
        for (int j = 0; j < h; ++j) {
            if (!isValid(prop.x + i, prop.y + j)) continue;
            MapCell& c = cells_[(prop.y + j) * width_ + prop.x + i];
            if (c.prop != index) c.guestProp = index;  // MapTile.setGuestProp
        }
    }
}

void Map::setGuestProps() {
    // Map.populateMap -> MapTileGrid.setProp: un prop de varias casillas (ancho x alto hacia arriba y a la derecha)
    // queda como "invitado" en las demás, que lo usan para todo (MapTile.getPropOrGuestProp: chocar, usar, pasar,
    // ver, luz, descripción…). Se colocan por columnas como los crea el mapa; si se solapan, gana el último.
    // (El original lo hace al entrar en el mapa, cuando ya están todas las casillas; al crearlo aún no existen.)
    std::vector<int> order(props_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return props_[a].x != props_[b].x ? props_[a].x < props_[b].x : props_[a].y < props_[b].y;
    });
    for (int index : order) setGuestsOf(index);
}

MapProp* Map::propAt(int x, int y) {
    return const_cast<MapProp*>(static_cast<const Map*>(this)->propAt(x, y));
}

const MapProp* Map::propAt(int x, int y) const {
    // MapTile.getPropOrGuestProp (el invitado deja de contar si su prop ya no está en el mapa).
    if (!isValid(x, y)) return nullptr;
    const MapCell& c = cell(x, y);
    if (c.prop >= 0) return &props_[c.prop];
    if (c.guestProp >= 0 && !props_[c.guestProp].removed) return &props_[c.guestProp];
    return nullptr;
}

const VehicleDef* Map::vehicleAt(int x, int y) const {
    if (!isValid(x, y)) return nullptr;
    auto it = vehicles_.find(y * width_ + x);
    return it == vehicles_.end() ? nullptr : it->second;
}

void Map::setVehicle(int x, int y, const VehicleDef* vehicle) {
    if (!isValid(x, y)) return;
    if (vehicle) vehicles_[y * width_ + x] = vehicle;
    else vehicles_.erase(y * width_ + x);
}

const VehicleDef* Map::takeVehicle(int x, int y) {
    const VehicleDef* v = vehicleAt(x, y);
    if (v) vehicles_.erase(y * width_ + x);
    return v;
}

void Map::deleteAllInstances() {
    vehicles_.clear();
    for (MapProp& p : props_) p.removed = true;
    for (MapCell& c : cells_) {
        c.prop = -1;
        c.guestProp = -1;
    }
    inventories_.clear();
}

void Map::removeProp(MapProp& prop) {
    prop.removed = true;
    MapCell& c = cells_[prop.y * width_ + prop.x];
    if (c.prop >= 0 && &props_[c.prop] == &prop) c.prop = -1;
}

bool Map::isPassable(int x, int y) const {
    if (!isValid(x, y)) return false;
    const MapCell& c = cell(x, y);
    if (c.voidTile || c.impassable) return false;
    const MapProp* prop = propAt(x, y);
    return !(prop && prop->impassable);
}

bool Map::isSeeThrough(int x, int y) const {
    const MapProp* prop = propAt(x, y);
    if (prop && prop->noVisibility) return false;
    return !cell(x, y).noVisibility;
}

bool Map::closestOpenTile(int x, int y, int& outX, int& outY) const {
    // Igual que MapTileGrid.getClosestOpenTile: anillos de vecinos (arriba, abajo, derecha, izquierda) hasta
    // encontrar una casilla transitable. (isTileOpenAndPassable también mira que no haya personajes: Fase 5+.)
    if (!isValid(x, y)) return false;
    if (isPassable(x, y)) {
        outX = x;
        outY = y;
        return true;
    }
    auto neighbours = [&](int index, std::vector<int>& out) {
        const int tx = index % width_, ty = index / width_;
        const int nx[4] = {tx, tx, tx + 1, tx - 1};
        const int ny[4] = {ty + 1, ty - 1, ty, ty};
        out.clear();
        for (int k = 0; k < 4; ++k) {
            if (isValid(nx[k], ny[k])) out.push_back(ny[k] * width_ + nx[k]);
        }
    };
    auto found = [&](int index) {
        outX = index % width_;
        outY = index / width_;
        return true;
    };
    std::vector<char> seen(cells_.size(), 0);  // 'list' del original: casillas ya revisadas
    std::vector<int> frontier, next, around;
    seen[y * width_ + x] = 1;
    neighbours(y * width_ + x, frontier);
    std::vector<char> inFrontier(cells_.size(), 0);
    for (int n : frontier) inFrontier[n] = 1;
    while (!frontier.empty()) {
        next.clear();
        for (int index : frontier) {
            if (isPassable(index % width_, index / width_)) return found(index);
            neighbours(index, around);
            for (int n : around) {
                if (seen[n] || inFrontier[n]) continue;
                if (isPassable(n % width_, n / width_)) return found(n);
                inFrontier[n] = 1;
                next.push_back(n);
            }
            seen[index] = 1;
        }
        for (int index : frontier) inFrontier[index] = 0;
        for (int n : next) inFrontier[n] = 1;
        frontier.swap(next);
    }
    return false;
}

std::string Map::exitByEdge(int x, int y) const {
    if (!meta_) return "";
    if (x < 0 && !meta_->westEdgeMapId.empty()) return meta_->westEdgeMapId;
    if (x >= width_ && !meta_->eastEdgeMapId.empty()) return meta_->eastEdgeMapId;
    if (y < 0 && !meta_->southEdgeMapId.empty()) return meta_->southEdgeMapId;
    if (y >= height_ && !meta_->northEdgeMapId.empty()) return meta_->northEdgeMapId;
    return meta_->containerMapId;
}

// ---------------------------------------------------------------------------------------------
// Visión, luz y niebla

void Map::updateDrawLogic(int partyX, int partyY, int viewportX, int viewportY) {
    clearFogAndLight(partyX, partyY, viewportX, viewportY);
    updateViewshed(partyX, partyY);
    updateLightmap(ambientLightLevel(), partyX, partyY);
    if (above_) above_->updateLightmap(ambientLightLevel() * 1.1f, partyX, partyY);
}

float Map::ambientLightLevel() const {
    // Map.getAmbientLightLevel: de noche no hay luz ambiente; al amanecer y al anochecer sube o baja con los minutos.
    const float base = meta_ ? meta_->maxLightLevel : 1.0f;
    if (!meta_ || !meta_->dayNightCycleLight || !calendar_) return base;
    if (calendar_->isDay()) return base;
    if (calendar_->isNight()) return 0.0f;
    if (calendar_->isDawn()) return base * calendar_->hourInMinuteProgression();
    if (calendar_->isDusk()) return base - base * calendar_->hourInMinuteProgression();
    return base;
}

std::string Map::tileDescription(int x, int y) const {
    if (!isValid(x, y) || !cell(x, y).info) return "";
    return cell(x, y).info->description;
}

Weather& Map::weather(const EffectColors& colors) {
    if (!weather_) {
        weather_ = std::make_unique<Weather>(colors);
        if (fog_ > 0) weather_->setFog(fog_);
        if (rain_ > 0) weather_->setRain(rain_);
    }
    return *weather_;
}

void Map::setRain(int rounds) {
    rain_ = rounds;
    if (weather_) weather_->setRain(rounds);
}

void Map::setFog(int rounds) {
    fog_ = rounds > 0 ? rounds : 1;  // (setFog no mira el número)
    if (weather_) weather_->setFog(rounds);
}

void Map::clearFog() {
    fog_ = 0;
    if (weather_) weather_->clearFog();
}

void Map::clearRain() {
    rain_ = 0;
    if (weather_) weather_->clearRain();
}

std::string Map::weatherDescription() const {
    // WeatherEffectsControl.printDescription
    if (weather_) return weather_->printDescription();
    const bool foggy = fog_ > 0, rainy = rain_ > 0;
    if (foggy && rainy) return "Fog and Rain";
    if (foggy) return "Foggy";
    if (rainy) return "Raining";
    return "Overcast";
}

void Map::updateDrawOverlay(int x, int y) {
    // Map.setDrawOverlay: en combate, si algún personaje vivo de los dos bandos está bajo techo, no se dibujan.
    for (const Party* p : {combatPlayers_, combatOpponents_}) {
        if (!p) continue;
        for (const Character* c : p->members) {
            if (!c->isDead() && isCoveredByOverlay(c->tileX(), c->tileY())) {
                drawOverlay_ = false;
                return;
            }
        }
    }
    if (!isCoveredByOverlay(x, y)) {
        drawOverlay_ = true;
    } else {
        const bool aboveValid = above_->isValid(x, y);
        drawOverlay_ = !aboveValid || above_->cell(x, y).forceOutside;
    }
}

void Map::clearFogAndLight(int x, int y, int viewportX, int viewportY) {
    const bool fogRegrows = meta_ && meta_->fogRegrows;
    const bool underRoof = !drawOverlay_;
    for (int i = x - kUpdateRange; i < x + kUpdateRange + 1; ++i) {
        for (int j = y - kUpdateRange; j < y + kUpdateRange + 1; ++j) {
            if (!isValid(i, j)) continue;
            TileState& s = state(i, j);
            if (fogRegrows || underRoof) s.spotted = false;
            else if (s.spottedOnce) setTileSpotted(i, j);
            s.light.clearIlluminated();
        }
    }
    if (!fogRegrows && underRoof) {
        for (int index : connectedIndoorTiles(x, y, viewportX, viewportY)) {
            if (states_[index].spottedOnce) setTileSpotted(index % width_, index / width_);
        }
    }
    if (above_) above_->clearFogAndLight(x, y, viewportX, viewportY);
}

std::vector<int> Map::connectedIndoorTiles(int x, int y, int viewportX, int viewportY) const {
    // MapTileGrid.getConnectedIndoorTiles: relleno desde el grupo por casillas bajo techo y transitables.
    auto inView = [&](int tx, int ty) {  // MapTileGrid.isPointInView(x, y, 3)
        const int left = viewportX - kViewHalfWidth, right = left + 2 * kViewHalfWidth + 1;
        const int bottom = viewportY - (kViewHalfHeight - 1), top = bottom + 2 * kViewHalfHeight + 1 - 2;
        return tx >= left - 3 && tx < right + 3 && ty >= bottom - 3 && ty < top + 3;
    };
    std::vector<int> result;
    if (!isValid(x, y)) return result;
    std::vector<char> visited(cells_.size(), 0);
    std::vector<int> frontier{y * width_ + x};
    visited[frontier[0]] = 1;
    while (!frontier.empty()) {
        std::vector<int> next;
        for (int index : frontier) {
            const int tx = index % width_, ty = index / width_;
            if (!isCoveredByOverlay(tx, ty)) continue;
            result.push_back(index);
            if (!isPassable(tx, ty)) continue;
            const int nx[4] = {tx, tx, tx + 1, tx - 1};
            const int ny[4] = {ty + 1, ty - 1, ty, ty};
            for (int k = 0; k < 4; ++k) {
                if (!isValid(nx[k], ny[k]) || !inView(nx[k], ny[k])) continue;
                const int n = ny[k] * width_ + nx[k];
                if (visited[n]) continue;
                visited[n] = 1;
                next.push_back(n);
            }
        }
        frontier.swap(next);
    }
    return result;
}

void Map::updateViewshed(int x, int y) {
    // Map.updateViewshed: desde cada casilla con un personaje del grupo (en combate cada uno va en la suya).
    std::vector<std::pair<int, int>> tiles;
    if (playerParty_) {
        for (const Character* c : playerParty_->members) {
            if (c->mapId() != id_ || !isValid(c->tileX(), c->tileY())) continue;
            const std::pair<int, int> t{c->tileX(), c->tileY()};
            if (std::find(tiles.begin(), tiles.end(), t) == tiles.end()) tiles.push_back(t);
        }
    }
    if (tiles.empty()) tiles.emplace_back(x, y);
    for (const auto& [tx, ty] : tiles) {
        viewshedFromPoint(tx, ty, kViewDistance);
        if (above_ && (above_->isVoid(tx, ty) || (above_->isValid(tx, ty) && above_->cell(tx, ty).forceOutside))) {
            above_->viewshedFromPoint(tx, ty, kViewDistance);
        }
    }
}

void Map::viewshedFromPoint(int x, int y, float distance) {
    const int range = 23 + 1;  // getLongestTileMapDimension() + 1
    for (int i = x - range; i < x + range + 1; ++i) {
        for (int j = y - range; j < y + range + 1; ++j) {
            if (!isValid(i, j)) continue;
            TileState& s = state(i, j);
            if (!s.spotted && linearDistance(x, y, i, j) <= distance && testLineOfSight(x, y, i, j)) setTileSpotted(i, j);
        }
    }
}

bool Map::testLineOfSight(int sourceX, int sourceY, int targetX, int targetY) const {
    // MapTileGrid.testLineOfSight, con la misma aritmética en float y redondeo que el original.
    const float dx = std::fabs(static_cast<float>(targetX - sourceX));
    const float dy = std::fabs(static_cast<float>(targetY - sourceY));
    float steps = dx;
    float stepY = sign(static_cast<float>(targetY - sourceY));
    float stepX = sign(static_cast<float>(targetX - sourceX));
    if (dx > dy) {
        steps = dx;
        stepY *= dy / dx;
    } else if (dx < dy) {
        steps = dy;
        stepX *= dx / dy;
    }
    float px = static_cast<float>(sourceX), py = static_cast<float>(sourceY);
    for (int i = 1; static_cast<float>(i) < steps; ++i) {
        px += stepX;
        py += stepY;
        const int tx = roundToInt(px), ty = roundToInt(py);
        if (isValid(tx, ty) && !isSeeThrough(tx, ty)) return false;
    }
    return true;
}

int Map::lightRadiusAt(int x, int y) const {
    // MapTile.getLightRadius: la del prop, la de la casilla y la que lleva el personaje que está en ella.
    int radius = 0;
    if (const MapProp* prop = propAt(x, y)) radius = prop->lightRadius();
    radius = std::max(radius, cell(x, y).light);
    if (const Party* p = partyRaw(x, y); p && !p->isEmpty()) radius = std::max(radius, p->current()->lightDistance());
    return radius;
}

float Map::lightStrengthAt(int x, int y) const {
    // MapTile.getLightEmitterStrength
    const MapProp* prop = propAt(x, y);
    float strength = prop ? prop->lightStrength() : 0.0f;
    if (const Party* p = partyRaw(x, y); p && !p->isEmpty()) strength = std::max(strength, p->current()->lightStrength());
    return strength;
}

void Map::setTileFire(int x, int y, const EffectColors& colors) {
    // MapTile.setMapObject("FIREMEDIUM") -> MapObjectFire: setFireFlashMedium sobre sí mismo (emisor en el centro).
    if (!isValid(x, y)) return;
    tileObjects_.erase(std::remove_if(tileObjects_.begin(), tileObjects_.end(),
                                      [&](const std::unique_ptr<TileObject>& o) { return o->x == x && o->y == y; }),
                       tileObjects_.end());
    auto object = std::make_unique<TileObject>();
    object->x = x;
    object->y = y;
    object->effects.particles().addFireFlashMedium(x * 16 + 8, y * 16 + 8, colors);
    object->effects.setEffectsLighting(1.0f);
    tileObjects_.push_back(std::move(object));
}

void Map::applyEffectLight(int tileX, int tileY, int distance, float strength) {
    // Map.applyEffectLight: la luz de los efectos (fuego, destellos) alrededor de quien los tiene, en este dibujado.
    for (int i = tileX - distance; i < tileX + (distance + 1); ++i) {
        for (int j = tileY - distance; j < tileY + (distance + 1); ++j) {
            if (!isValid(i, j)) continue;
            const float d = linearDistance(tileX, tileY, i, j);
            if (d <= static_cast<float>(distance)) {
                const float level = strength != 0.0f ? strength * (1.0f - d / static_cast<float>(distance)) : 0.0f;
                state(i, j).light.setLightEffectsLevel(level);
            }
        }
    }
}

void Map::updateLightmap(float baseLightLevel, int x, int y) {
    lightProps_.clear();
    for (int i = x - kUpdateRange; i < x + kUpdateRange + 1; ++i) {
        for (int j = y - kUpdateRange; j < y + kUpdateRange + 1; ++j) {
            if (!isValid(i, j)) continue;
            setTileLightLevel(i, j, baseLightLevel);
            const int radius = lightRadiusAt(i, j);
            if (radius <= 0) continue;
            // (el halo solo en la casilla del prop: MapTile.getProp, sin el invitado)
            if (const int index = cell(i, j).prop; index >= 0 && props_[index].lightRadius() > 0) lightProps_.push_back(index);
            const float strength = lightStrengthAt(i, j);
            applyLight(i, j, radius, strength);
            // La luz sube al mapa superior por las casillas vacías de este.
            if (above_ && above_->isValid(i, j) && above_->cell(i, j).voidTile) above_->applyLight(i, j, radius, strength);
        }
    }
    lightmapSecondPass(x, y);
}

void Map::applyLight(int sourceX, int sourceY, int radius, float strength) {
    // En el original testLineOfSightLight siempre devuelve true: la luz no se bloquea.
    for (int i = sourceX - radius; i < sourceX + radius + 1; ++i) {
        for (int j = sourceY - radius; j < sourceY + radius + 1; ++j) {
            if (!isValid(i, j)) continue;
            const float d = linearDistance(sourceX, sourceY, i, j);
            if (d <= static_cast<float>(radius)) {
                setTileLightLevel(i, j, strength * (1.0f - d / static_cast<float>(radius)));
            }
        }
    }
}

float Map::neighbourLightValue(int x, int y) const {
    if (!isValid(x, y)) return 0.0f;
    const float own = state(x, y).light.target();
    float best = own;
    const int nx[4] = {x, x, x + 1, x - 1};
    const int ny[4] = {y + 1, y - 1, y, y};
    for (int k = 0; k < 4; ++k) {
        if (isValid(nx[k], ny[k])) best = std::max(best, state(nx[k], ny[k]).light.target());
    }
    return (own + best) / 2.0f;
}

void Map::lightmapSecondPass(int x, int y) {
    // Map.updateLightmapSecondPass: suaviza la luz con los vecinos (primero calcula, luego aplica).
    const int size = 2 * kUpdateRange + 1;
    std::vector<float> values(static_cast<size_t>(size) * size);
    for (int i = 0; i < size; ++i) {
        for (int j = 0; j < size; ++j) values[i * size + j] = neighbourLightValue(x - kUpdateRange + i, y - kUpdateRange + j);
    }
    for (int i = 0; i < size; ++i) {
        for (int j = 0; j < size; ++j) {
            const int tx = x - kUpdateRange + i, ty = y - kUpdateRange + j;
            if (isValid(tx, ty)) setTileLightLevel(tx, ty, values[i * size + j] + 0.1f);
        }
    }
}

void Map::updateTileLightValue(int x, int y) {
    if (!isValid(x, y)) return;
    if (!cell(x, y).voidTile) state(x, y).light.update();
    if (above_) above_->updateTileLightValue(x, y);
}

float Map::lightLevelForTile(int x, int y) const {
    if (!isValid(x, y)) return 1.0f;
    if (drawOverlay_ && isCoveredByOverlay(x, y)) return above_->state(x, y).light.level();
    return state(x, y).light.level();
}

const Map* Map::topmostNonVoidMap(int x, int y) const {
    // Map.getTopmostNonVoidMapTile (devuelve el mapa de la casilla). Es recursivo, como el original: si el
    // mapa de arriba no dibuja sus techos devuelve su casilla aunque esté vacía, y entonces el resultado es nulo.
    if (!drawOverlay_) return isValid(x, y) ? this : nullptr;
    const Map* owner = above_ ? above_->topmostNonVoidMap(x, y) : nullptr;
    if (!owner && isValid(x, y)) owner = this;
    if (owner && !owner->cell(x, y).voidTile) return owner;
    return nullptr;
}

int Map::findFogSubImage(int x, int y) const {
    if (!isValid(x, y)) return 6;
    int key = 1111;
    auto seen = [&](int tx, int ty) {
        const Map* owner = topmostNonVoidMap(tx, ty);
        return owner == nullptr || owner->state(tx, ty).spotted;
    };
    if (seen(x, y + 1)) key += 1000;
    if (seen(x + 1, y)) key += 100;
    if (seen(x, y - 1)) key += 10;
    if (seen(x - 1, y)) key += 1;
    return lookupNeighbourSubImage(key);
}

}  // namespace skald
