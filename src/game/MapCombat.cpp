// La parte de combate del mapa: Map (despliegue, colocación, reunir al grupo), MapTileGrid (flanqueo, cuerpo a
// cuerpo, objetivos, huida, ratón) y NavigationTools (el A* de los caminos de combate, sobre la vista).
#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "core/Profile.h"
#include "core/Random.h"
#include "game/Character.h"
#include "game/Map.h"
#include "game/Party.h"

namespace skald {

namespace {

constexpr int kViewHalfWidth = 11;  // ScreenDimensions.getIllustratedMapHalfWidth
constexpr int kViewHalfHeight = 8;
constexpr int kViewWidth = 23;
constexpr int kViewHeight = 17;

float linearDistance(int x1, int y1, int x2, int y2) {
    const float dx = static_cast<float>(x1 - x2), dy = static_cast<float>(y1 - y2);
    return std::fabs(std::sqrt(dx * dx + dy * dy));
}

bool contains(const std::vector<int>& list, int value) { return std::find(list.begin(), list.end(), value) != list.end(); }

}  // namespace

bool Map::isTilePassableInCombat(int x, int y) const {
    if (!isValid(x, y) || !isPassable(x, y) || isWater(x, y)) return false;
    return isPointInView(x, y, 0);
}

Party* Map::closestEnemy() const {
    if (!playerParty_) return nullptr;
    float best = -1.0f;
    Party* result = nullptr;
    for (Party* p : nearByEnemies_) {
        const float d = linearDistance(playerParty_->tileX(), playerParty_->tileY(), p->tileX(), p->tileY());
        if (best == -1.0f || d < best) {
            best = d;
            result = p;
        }
    }
    return result;
}

void Map::deployParty() {
    // Map.deployParty
    if (!playerParty_ || playerParty_->isEmpty()) return;
    Party& party = *playerParty_;
    if (Party* enemy = closestEnemy()) party.facePoint(enemy->tileX(), enemy->tileY());
    const std::vector<int> accessible = accessibleTilesFromParty();
    // Party.getIdealCharacterPlacement: en filas de 3 detrás del primero, según hacia dónde mira el grupo.
    std::vector<std::pair<int, int>> ideal;
    const int count = static_cast<int>(party.members.size());
    for (int i = 0; i < count; ++i) {
        int dx = 0, dy = 0;
        if (count != 1) {
            const int facing = party.facing();
            if (facing == 0) {
                dx = -1 + i % 3;
                dy = -(i / 3);
            } else if (facing == 1) {
                dx = -(i / 3);
                dy = 1 - i % 3;
            }
            if (facing == 2) {
                dx = 1 - i % 3;
                dy = i / 3;
            } else if (facing == 3) {
                dx = i / 3;
                dy = -1 + i % 3;
            }
        }
        ideal.emplace_back(party.tileX() + dx, party.tileY() + dy);
    }
    clearParty(party.tileX(), party.tileY());
    for (int j = 0; j < count; ++j) {
        Character* c = party.members[static_cast<size_t>(j)];
        bool placed = placeCharacterCloseToPoint(ideal[static_cast<size_t>(j)].first, ideal[static_cast<size_t>(j)].second, c, accessible);
        if (!placed) placed = placeCharacterCloseToPoint(party.tileX(), party.tileY(), c, accessible);
        if (!placed) logError("No se pudo desplegar al grupo");
    }
    setPreCombatPlacementTiles(accessible);
}

void Map::setPreCombatPlacementTiles(const std::vector<int>& legal) {
    placementTiles_.clear();
    hasPlacementTiles_ = true;
    if (!playerParty_) return;
    auto square = [&](int x, int y, int radius, auto&& fn) {
        for (int i = x - radius; i <= x + radius; ++i) {
            for (int j = y - radius; j <= y + radius; ++j) {
                if (isValid(i, j)) fn(i, j);
            }
        }
    };
    for (const Character* c : playerParty_->members) {
        square(c->tileX(), c->tileY(), 2, [&](int x, int y) {
            const int index = y * width_ + x;
            if (isTilePassableInCombat(x, y) && state(x, y).spotted && !contains(placementTiles_, index) && contains(legal, index)) {
                placementTiles_.push_back(index);
            }
        });
    }
    for (Party* enemy : nearByEnemies_) {
        const Character* c = enemy->current();
        if (!c) continue;
        square(c->tileX(), c->tileY(), 1, [&](int x, int y) {
            placementTiles_.erase(std::remove(placementTiles_.begin(), placementTiles_.end(), y * width_ + x), placementTiles_.end());
        });
    }
    for (const Character* c : playerParty_->members) {
        const int x = c->tileX(), y = c->tileY();
        if (!isValid(x, y)) continue;
        const int index = y * width_ + x;
        if (isTilePassableInCombat(x, y) && !contains(placementTiles_, index) && state(x, y).spotted) placementTiles_.push_back(index);
    }
}

bool Map::isPreCombatPlacementTile(int x, int y) const {
    return hasPlacementTiles_ && isValid(x, y) && contains(placementTiles_, y * width_ + x);
}

void Map::fetchCharactersJustOutsideCombat() {
    // MapTileGrid.fetchCharacterJustOutsideCombat
    std::vector<int> edgeTiles;
    const std::vector<int> accessible = accessibleTilesFromParty();
    std::vector<Party*> outside;
    const int left = viewportX_ - kViewHalfWidth, right = viewportX_ + kViewHalfWidth;
    const int bottom = viewportY_ - kViewHalfHeight, top = viewportY_ + kViewHalfHeight;
    for (Party* opponent : nearByEnemies_) {
        const int ox = opponent->tileX(), oy = opponent->tileY();
        for (int i = ox - 3; i <= ox + 3; ++i) {
            for (int j = oy - 3; j <= oy + 3; ++j) {
                if (!isValid(i, j)) continue;
                if (isPointInView(i, j, 0)) {
                    const int index = j * width_ + i;
                    if (isTileOpenAndPassable(i, j) && (i == left || i == right || j == bottom || j == top) && contains(accessible, index)) {
                        edgeTiles.push_back(index);
                    }
                    continue;
                }
                Party* p = party(i, j);
                if (p && p->isHostile() && std::find(outside.begin(), outside.end(), p) == outside.end()) outside.push_back(p);
            }
        }
    }
    for (Party* p : outside) {
        for (int index : edgeTiles) {
            const int x = index % width_, y = index / width_;
            if (isTileOpenAndPassable(x, y) && isTilePassableToNPC(p, x, y)) {
                clearParty(p->tileX(), p->tileY());
                setParty(x, y, p);
                p->snapToGrid();
                revealPoint(x, y, 1);
                break;
            }
        }
    }
    getAllVisibleNPCs(true);
    // (updateDrawLogic: lo hace quien llama)
}

void Map::gatherParty() {
    if (!playerParty_) return;
    for (Character* c : playerParty_->members) {
        const int x = c->tileX(), y = c->tileY();
        if (!isValid(x, y)) continue;
        if (Party* p = party(x, y); p && p->isPC() && p != playerParty_) clearParty(x, y);
        if (Party* d = deadParty(x, y); d && d->isPC() && d != playerParty_) deleteDeadParty(x, y);
    }
    setParty(partyX_, partyY_, playerParty_);
    playerParty_->snapToGrid();
    // (updateDrawLogic: lo hace quien llama)
}

// ---------------------------------------------------------------------------------------------
// NavigationTools: A* sobre las casillas de la vista (getVisibleTilesArray)

bool Map::findPathInView(int startX, int startY, int targetX, int targetY, bool returnApproximate, std::vector<std::pair<int, int>>& out) {
    prof::Scope profile(prof::Path);
    out.clear();
    struct Node {
        int worldX = 0, worldY = 0;
        bool exists = false, passable = true, water = false;
        float toTarget = 0.0f, fromStart = 0.0f;
        int parent = -1;
        bool open = false, closed = false;
        float score() const { return fromStart + toTarget; }
    };
    constexpr int W = kViewWidth, H = kViewHeight;
    Node nodes[W * H];
    const int left = viewportX_ - kViewHalfWidth;
    const int bottom = viewportY_ - (kViewHalfHeight - 1);
    int start = -1, target = -1;
    // NodeMap.generateNodeMap (solo se rellenan las filas que recorre getVisibleTilesArray)
    for (int i = 0; i < W; ++i) {
        for (int j = 0; j < H - 2; ++j) {
            const int x = left + i, y = bottom + j;
            if (!isValid(x, y)) continue;
            Node& n = nodes[i * H + j];
            n.exists = true;
            n.worldX = x;
            n.worldY = y;
            n.water = isWater(x, y);
            n.toTarget = static_cast<float>(std::abs(x - targetX) + std::abs(y - targetY));
            if (!isPassable(x, y)) n.passable = false;
            else if (party(x, y) != nullptr) n.passable = false;
            else if (n.water) n.passable = false;  // traverseWater = false (sin barcos en combate)
            if (x == startX && y == startY) start = i * H + j;
            if (x == targetX && y == targetY) target = i * H + j;
        }
    }
    if (start >= 0) nodes[start].passable = true;
    if (target >= 0) nodes[target].passable = true;
    auto valid = [&](int i, int j) { return i >= 0 && i < W && j >= 0 && j < H && nodes[i * H + j].exists && nodes[i * H + j].passable; };
    auto neighbourhood = [&](int index, int* out4) {
        const int i = index / H, j = index % H;
        int n = 0;
        if (valid(i + 1, j)) out4[n++] = (i + 1) * H + j;
        if (valid(i - 1, j)) out4[n++] = (i - 1) * H + j;
        if (valid(i, j + 1)) out4[n++] = i * H + j + 1;
        if (valid(i, j - 1)) out4[n++] = i * H + j - 1;
        return n;
    };
    // isMapValid: que el objetivo tenga algún vecino transitable.
    if (start < 0 || target < 0) return false;
    {
        int n4[4];
        if (neighbourhood(target, n4) == 0) return false;
    }
    std::vector<int> open{start};
    nodes[start].open = true;
    int node = -1;
    auto makeCourse = [&](int from) {
        for (int k = from; k >= 0; k = nodes[k].parent) out.emplace_back(nodes[k].worldX, nodes[k].worldY);
        std::reverse(out.begin(), out.end());
        if (!out.empty()) out.erase(out.begin());  // findPath: sin la casilla de partida
    };
    while (!open.empty()) {
        // popNodeWithLowestHeuristic: el primero con la puntuación más baja.
        size_t best = 0;
        for (size_t k = 1; k < open.size(); ++k) {
            if (nodes[open[k]].score() < nodes[open[best]].score()) best = k;
        }
        node = open[best];
        open.erase(open.begin() + static_cast<long>(best));
        nodes[node].open = false;
        if (node == target) {
            makeCourse(node);
            return true;
        }
        nodes[node].closed = true;
        int n4[4];
        const int count = neighbourhood(node, n4);
        for (int k = 0; k < count; ++k) {
            Node& item = nodes[n4[k]];
            if (!(nodes[node].water || !item.water)) continue;  // de tierra no se pasa al agua (sin barco)
            const float g = nodes[node].fromStart + 1.0f;
            if (item.closed) continue;
            if (item.open) {
                if (g > item.fromStart) continue;
            } else {
                open.push_back(n4[k]);
                item.open = true;
            }
            item.parent = node;
            item.fromStart = g;
        }
    }
    if (returnApproximate && node >= 0) {
        makeCourse(node);
        return true;
    }
    return false;
}

bool Map::findPath(int startX, int startY, int targetX, int targetY, bool traverseWater, bool traverseLand,
                   std::vector<std::pair<int, int>>& out) {
    // NavigationTools.findAStarPath con NodeMap de todo el mapa (mismo orden de vecinos y de la lista abierta).
    prof::Scope profile(prof::Path);
    out.clear();
    if (!isValid(startX, startY) || !isValid(targetX, targetY)) return false;
    struct Node {
        bool known = false, passable = true, water = false, vehicle = false, open = false, closed = false;
        float toTarget = 0.0f, fromStart = 0.0f;
        int parent = -1;
        float score() const { return fromStart + toTarget; }
    };
    const int W = width_, H = height_;
    std::vector<Node> nodes(static_cast<size_t>(W) * static_cast<size_t>(H));
    // NodeMap.generateNodeMap, pero cada casilla se calcula la primera vez que el A* la mira (mismo resultado: en
    // los mapas grandes el original recorría las 32.768 casillas en cada clic).
    auto at = [&](int x, int y) -> Node& {
        Node& n = nodes[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)];
        if (!n.known) {
            n.known = true;
            n.water = isWater(x, y);
            n.vehicle = vehicleAt(x, y) != nullptr;
            n.toTarget = static_cast<float>(std::abs(x - targetX) + std::abs(y - targetY));
            if ((x == startX && y == startY) || (x == targetX && y == targetY)) n.passable = true;
            else if (!isPassable(x, y)) n.passable = false;
            else if (party(x, y) != nullptr) n.passable = false;
            else if (!traverseWater && n.water && !n.vehicle) n.passable = false;
            else if (!traverseLand && !n.water) n.passable = false;
        }
        return n;
    };
    at(startX, startY);
    at(targetX, targetY);
    auto valid = [&](int x, int y) { return x >= 0 && x < W && y >= 0 && y < H && at(x, y).passable; };
    auto neighbourhood = [&](int index, int* out4) {
        const int x = index % W, y = index / W;
        int n = 0;
        if (valid(x + 1, y)) out4[n++] = index + 1;
        if (valid(x - 1, y)) out4[n++] = index - 1;
        if (valid(x, y + 1)) out4[n++] = index + W;
        if (valid(x, y - 1)) out4[n++] = index - W;
        return n;
    };
    const int start = startY * W + startX, target = targetY * W + targetX;
    {  // isMapValid: que el objetivo tenga algún vecino transitable
        int n4[4];
        if (neighbourhood(target, n4) == 0) return false;
    }
    std::vector<int> open{start};
    nodes[static_cast<size_t>(start)].open = true;
    while (!open.empty()) {
        size_t best = 0;  // popNodeWithLowestHeuristic: el primero con la puntuación más baja
        for (size_t k = 1; k < open.size(); ++k) {
            if (nodes[static_cast<size_t>(open[k])].score() < nodes[static_cast<size_t>(open[best])].score()) best = k;
        }
        const int node = open[best];
        open.erase(open.begin() + static_cast<long>(best));
        Node& current = nodes[static_cast<size_t>(node)];
        current.open = false;
        if (node == target) {  // generateCourseFromNode + findPath.popFirstNode
            for (int k = node; k >= 0; k = nodes[static_cast<size_t>(k)].parent) out.emplace_back(k % W, k / W);
            std::reverse(out.begin(), out.end());
            if (!out.empty()) out.erase(out.begin());
            return true;
        }
        current.closed = true;
        int n4[4];
        const int count = neighbourhood(node, n4);
        for (int k = 0; k < count; ++k) {
            Node& item = nodes[static_cast<size_t>(n4[k])];
            if (!(current.water || !item.water || item.vehicle)) continue;  // de tierra al agua solo si hay barco
            const float g = current.fromStart + 1.0f;
            if (item.closed) continue;
            if (item.open) {
                if (g > item.fromStart) continue;
            } else {
                open.push_back(n4[k]);
                item.open = true;
            }
            item.parent = node;
            item.fromStart = g;
        }
    }
    return false;
}

bool Map::propRootTile(int x, int y, int& rootX, int& rootY) const {
    if (!isValid(x, y)) return false;
    const MapCell& c = cell(x, y);
    if (c.guestProp >= 0) {
        const MapProp& p = props_[static_cast<size_t>(c.guestProp)];
        rootX = p.x;
        rootY = p.y;
        return true;
    }
    if (c.prop >= 0) {
        rootX = x;
        rootY = y;
        return true;
    }
    return false;
}

bool Map::findPathToMouseTile(Party& party) {
    if (mouseX_ < 0 || mouseY_ < 0) return false;
    const bool traverseLand = !isWater(mouseX_, mouseY_) || vehicleAt(mouseX_, mouseY_) != nullptr;
    const bool traverseWater = party.vehicle != nullptr;  // Party.canTraverseWater
    std::vector<std::pair<int, int>> course;
    if (findPath(party.tileX(), party.tileY(), mouseX_, mouseY_, traverseWater, traverseLand, course) && !course.empty()) {
        party.setNavigationCourse(course);
    }
    setExamineTile(mouseX_, mouseY_);
    if (!party.navigationCourseHasNodes()) {
        int rx = 0, ry = 0;
        if (propRootTile(mouseX_, mouseY_, rx, ry) && (rx != mouseX_ || ry != mouseY_)) {
            if (findPath(party.tileX(), party.tileY(), rx, ry, traverseWater, traverseLand, course) && !course.empty()) {
                party.setNavigationCourse(course);
            }
            setExamineTile(rx, ry);
        }
    }
    return true;
}

std::string Map::testMouseExitId(float rx, float ry, int viewportX, int viewportY) const {
    if (rx < 0.0f || rx > 1.0f || ry < 0.0f || ry > 1.0f || !meta_) return "";
    constexpr int kWidth = 23, kHeight = 17;  // ScreenDimensions.getIllustratedMapWidth / Height
    const int x = viewportX - kWidth / 2 + static_cast<int>(std::nearbyint(static_cast<float>(kWidth) * rx));
    const int y = viewportY - kHeight / 2 + static_cast<int>(std::nearbyint(static_cast<float>(kHeight) * ry));
    const std::string& container = meta_->containerMapId;
    if (x <= 0) {
        if (!meta_->westEdgeMapId.empty()) return meta_->westEdgeMapId;
        if (!container.empty()) return container;
    } else if (x >= width_) {
        if (!meta_->eastEdgeMapId.empty()) return meta_->eastEdgeMapId;
        if (!container.empty()) return container;
    }
    if (y <= 0) {
        if (!meta_->southEdgeMapId.empty()) return meta_->southEdgeMapId;
        if (!container.empty()) return container;
    } else if (y >= height_) {
        if (!meta_->northEdgeMapId.empty()) return meta_->northEdgeMapId;
        if (!container.empty()) return container;
    }
    return "";
}

void Map::findCombatPath(Character& c, int targetX, int targetY) {
    std::vector<std::pair<int, int>> course;
    if (findPathInView(c.tileX(), c.tileY(), targetX, targetY, false, course) && !course.empty()) c.navigationCourse() = course;
}

// ---------------------------------------------------------------------------------------------
// MapTileGrid: vecinos, flanqueo, objetivos

std::vector<int> Map::manhattanNeighbours(int x, int y) const {
    std::vector<int> list;
    list.reserve(4);
    if (isValid(x, y + 1)) list.push_back((y + 1) * width_ + x);
    if (isValid(x, y - 1)) list.push_back((y - 1) * width_ + x);
    if (isValid(x + 1, y)) list.push_back(y * width_ + x + 1);
    if (isValid(x - 1, y)) list.push_back(y * width_ + x - 1);
    return list;
}

namespace {
// getEnemyCountFromList / getAllyCountFromList sobre los vecinos verticales u horizontales.
int countNeighbours(Map& map, Character& c, int x, int y, bool vertical, bool enemies) {
    int count = 0;
    const int nx[2] = {vertical ? x : x + 1, vertical ? x : x - 1};
    const int ny[2] = {vertical ? y + 1 : y, vertical ? y - 1 : y};
    for (int k = 0; k < 2; ++k) {
        if (!map.isValid(nx[k], ny[k])) continue;
        Character* other = map.characterAt(nx[k], ny[k]);
        if (!other || other->isDead() || other->isVulnerable()) continue;
        if (enemies) {
            if (c.isNPCHostile(other) && !other->isPanicked()) ++count;
        } else if (c.isNPCAlly(other)) {
            ++count;
        }
    }
    return count;
}
}  // namespace

void Map::updateNearbyAllyCount(Character& c) {
    const int x = c.tileX(), y = c.tileY();
    c.setNearbyAllyCount(countNeighbours(*this, c, x, y, true, false) + countNeighbours(*this, c, x, y, false, false));
}

void Map::updateFlanking(Character& c) {
    const int x = c.tileX(), y = c.tileY();
    bool flanked = countNeighbours(*this, c, x, y, true, true) >= 2;
    if (countNeighbours(*this, c, x, y, false, true) >= 2) flanked = true;
    c.setFlanked(flanked);
}

void Map::updateInMelee(Character& c) {
    const int x = c.tileX(), y = c.tileY();
    bool inMelee = false;
    if (countNeighbours(*this, c, x, y, true, true) > 0) inMelee = true;
    else if (countNeighbours(*this, c, x, y, false, true) > 0) inMelee = true;
    c.setInMelee(inMelee);
}

Character* Map::bestCombatTarget(Character& c, const std::vector<Character*>& opponents) {
    // getBestMeleeTarget: de los enemigos vecinos, el objetivo actual o uno al azar de los que no se esconden.
    std::vector<Character*> neighbours;
    for (int index : manhattanNeighbours(c.tileX(), c.tileY())) {
        Character* other = characterAt(index % width_, index / width_);
        if (other && std::find(opponents.begin(), opponents.end(), other) != opponents.end() && !other->isDead()) neighbours.push_back(other);
    }
    if (!neighbours.empty()) {
        std::vector<Character*> list;
        for (Character* other : neighbours) {
            if (other == c.targetOpponent()) return other;
            if (!other->isHidden()) list.push_back(other);
        }
        if (!list.empty()) return list[static_cast<size_t>(random_->range(0, static_cast<int>(list.size())))];
    }
    // getClosestAvailableTarget: el del camino más corto (por la vista).
    Character* best = nullptr;
    size_t bestLength = 0;
    std::vector<std::pair<int, int>> course;
    for (Character* other : opponents) {
        if (other->isHidden()) continue;
        const Party* tileParty = c.tileParty();
        const int sx = tileParty ? tileParty->tileX() : c.tileX(), sy = tileParty ? tileParty->tileY() : c.tileY();
        if (!findPathInView(sx, sy, other->tileX(), other->tileY(), false, course)) continue;
        if (!best || course.size() < bestLength) {
            best = other;
            bestLength = course.size();
        }
    }
    return best;
}

std::pair<int, int> Map::stepTowardsTarget(int x1, int y1, int x2, int y2) {
    // (sic: el original mide la distancia inicial con getLinearDistance(x1, x2, x2, y2))
    float best = linearDistance(x1, x2, x2, y2);
    int found = -1;
    for (int index : manhattanNeighbours(x1, y1)) {
        const int x = index % width_, y = index / width_;
        if (!isTileOpenAndPassable(x, y)) continue;
        const float d = linearDistance(x, y, x2, y2);
        if (best == 0.0f || d < best) {
            best = d;
            found = index;
        }
    }
    if (found >= 0) return {found % width_ - x1, found / width_ - y1};
    return {0, 0};
}

std::vector<int> Map::tilesToFleeTo(Character& c) {
    std::vector<int> list;
    for (int index : manhattanNeighbours(c.tileX(), c.tileY())) {
        const int x = index % width_, y = index / width_;
        if (!isTileOpenAndPassable(x, y)) continue;
        bool safe = true;
        for (int n : manhattanNeighbours(x, y)) {
            Party* p = party(n % width_, n / width_);
            if (p && !p->isEmpty() && c.isNPCHostile(p->current())) safe = false;
        }
        if (safe) list.push_back(index);
    }
    return list;
}

void Map::setClosestTileToMouseTile(Character* current) {
    nextMoveX_ = nextMoveY_ = -1;
    if (!current || !hasMouseTile()) return;
    float best = 10000.0f;
    for (int index : manhattanNeighbours(current->tileX(), current->tileY())) {
        const int x = index % width_, y = index / width_;
        Character* live = liveCharacterAt(x, y);
        if (isPassable(x, y) && (!live || current->isNPCHostile(live))) {
            const float d = linearDistance(x, y, mouseX_, mouseY_);
            if (d < best) {
                best = d;
                nextMoveX_ = x;
                nextMoveY_ = y;
            }
        }
    }
}

}  // namespace skald
