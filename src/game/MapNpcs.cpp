// Map: personajes en las casillas y lógica de los PNJ cerca del grupo (Map.moveNPC, getAllVisibleNPCs,
// revealNearbyNPCs…) y la parte de MapTile/MapTileGrid que los usa (getParty, addCharacter, setSpotted…).
#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "core/Random.h"
#include "game/Audio.h"
#include "game/Map.h"
#include "game/Party.h"
#include "game/PopUps.h"

namespace skald {

namespace {
constexpr int kViewHalfWidth = 11;   // ScreenDimensions.getIllustratedMapHalfWidth
constexpr int kViewHalfHeight = 8;
constexpr int kViewWidth = 23;
constexpr int kViewHeight = 17;
constexpr int kWidthAndRim = kViewWidth + 2;
constexpr int kHeightAndRim = kViewHeight + 2;

float linearDistance(int x1, int y1, int x2, int y2) {
    const float dx = static_cast<float>(x1 - x2), dy = static_cast<float>(y1 - y2);
    return std::fabs(std::sqrt(dx * dx + dy * dy));
}
}  // namespace

Map::Map() = default;
Map::~Map() = default;

// ---------------------------------------------------------------------------------------------
// Casillas

Party* Map::party(int x, int y) {
    if (!isValid(x, y)) return nullptr;
    const size_t i = static_cast<size_t>(y * width_ + x);
    Party* p = parties_[i];
    if (!p) return nullptr;
    // updateDeadPartyStatus: si todos han muerto, pasa a ser el grupo de los muertos de la casilla.
    if (p->isPartyDead()) {
        deadParties_[i] = p;
        parties_[i] = nullptr;
        return nullptr;
    }
    // getCharacter: si su personaje ya no está en esta casilla, se quita ("marooned").
    if (!p->isEmpty() && !p->current()->checkIfOnPosition(id_, x, y)) {
        logError("Quitando a %s, que ya no está en %d/%d de %s", p->current()->id().c_str(), x, y, id_.c_str());
        p->members.erase(p->members.begin() + p->currentIndex);
        p->currentIndex = 0;
        if (p->isEmpty()) parties_[i] = nullptr;
    }
    return parties_[i];
}

void Map::setParty(int x, int y, Party* p) {
    if (!isValid(x, y)) return;
    parties_[static_cast<size_t>(y * width_ + x)] = p;
    if (p) p->setTilePosition(x, y, id_);
}

void Map::clearParty(int x, int y) {
    if (isValid(x, y)) parties_[static_cast<size_t>(y * width_ + x)] = nullptr;
}

void Map::deleteParty(int x, int y) {
    if (!isValid(x, y)) return;
    Party*& p = parties_[static_cast<size_t>(y * width_ + x)];
    if (p) p->clearTilePosition();
    p = nullptr;
}

void Map::deleteDeadParty(int x, int y) {
    if (!isValid(x, y)) return;
    Party*& p = deadParties_[static_cast<size_t>(y * width_ + x)];
    if (!p) return;
    p->clearTilePosition();
    for (Character* c : p->members) c->setToBeRemoved();
    p = nullptr;
}

void Map::addCharacter(int x, int y, Character* c) {
    if (!isValid(x, y) || !c) return;
    Party*& p = parties_[static_cast<size_t>(y * width_ + x)];
    if (!p) {
        ownedParties_.push_back(std::make_unique<Party>());
        p = ownedParties_.back().get();
        p->setTilePosition(x, y, id_);
    } else if (!p->isEmpty() && !p->isPC()) {
        logError("Varios PNJ en la misma casilla %d/%d de %s", x, y, id_.c_str());
    }
    p->addAndSetAsTileParty(c);
}

Character* Map::characterAt(int x, int y) {
    Party* p = party(x, y);
    return (p && !p->isEmpty()) ? p->current() : nullptr;
}

Character* Map::liveCharacterAt(int x, int y) {
    Character* c = characterAt(x, y);
    return (c && !c->isDead()) ? c : nullptr;
}

bool Map::isTilePassableToNPC(const Party* p, int x, int y) const {
    if (!isValid(x, y)) return false;
    const Party* occupant = parties_[static_cast<size_t>(y * width_ + x)];
    return isPassable(x, y) && !cell(x, y).npcBlocked && (!occupant || occupant == p) && !cell(x, y).water;
}

bool Map::isLocationUseableForParty(const Party* p, int x, int y) const {
    for (int i = 0; i < p->tileWidth(); ++i) {
        for (int j = 0; j < p->tileHeight(); ++j) {
            if (!isTilePassableToNPC(p, x + i, y + j)) return false;
        }
    }
    return true;
}

void Map::clearCharacterInstances() {
    std::fill(parties_.begin(), parties_.end(), nullptr);
    std::fill(deadParties_.begin(), deadParties_.end(), nullptr);
    for (auto& p : ownedParties_) {
        for (Character* c : p->members) {
            if (c->tileParty() == p.get()) c->setTileParty(nullptr);
        }
    }
    ownedParties_.clear();
    clearNPCLists();
}

bool Map::closestConnectedOpenTile(int x, int y, const std::vector<int>& legal, int& outX, int& outY) {
    // MapTileGrid.getClosestConnnectedOpenTile (mismo orden de búsqueda: vecinos arriba, abajo, derecha, izquierda).
    if (!isValid(x, y)) return false;
    if (isTileOpenAndPassable(x, y) && !isWater(x, y)) {
        outX = x;
        outY = y;
        return true;
    }
    auto isLegal = [&](int index) { return legal.empty() || std::find(legal.begin(), legal.end(), index) != legal.end(); };
    auto neighbours = [&](int tx, int ty) {
        std::vector<int> n;
        const int nx[4] = {tx, tx, tx + 1, tx - 1};
        const int ny[4] = {ty + 1, ty - 1, ty, ty};
        for (int k = 0; k < 4; ++k) {
            if (isValid(nx[k], ny[k])) n.push_back(ny[k] * width_ + nx[k]);
        }
        return n;
    };
    const int start = y * width_ + x;
    std::vector<int> visited{start};  // list (solo la de partida)
    std::vector<int> frontier = neighbours(x, y);
    while (!frontier.empty()) {
        std::vector<int> added, done;
        for (int index : frontier) {
            const int tx = index % width_, ty = index / width_;
            if (isPassable(tx, ty) && !isWater(tx, ty) && isLegal(index)) {
                if (isTileOpen(tx, ty)) {
                    outX = tx;
                    outY = ty;
                    return true;
                }
                for (int n : neighbours(tx, ty)) {
                    if (std::find(added.begin(), added.end(), n) == added.end() &&
                        std::find(frontier.begin(), frontier.end(), n) == frontier.end() &&
                        std::find(visited.begin(), visited.end(), n) == visited.end()) {
                        added.push_back(n);
                    }
                }
            }
            done.push_back(index);
        }
        for (int n : added) frontier.push_back(n);
        for (int n : done) frontier.erase(std::find(frontier.begin(), frontier.end(), n));
    }
    return false;
}

bool Map::placeCharacterCloseToPoint(int x, int y, Character* c, const std::vector<int>& legal) {
    if (!c) return false;
    int tx = 0, ty = 0;
    if (!closestConnectedOpenTile(x, y, legal, tx, ty)) {
        logError("No hay casilla libre cerca de %d/%d en %s", x, y, id_.c_str());
        return false;
    }
    addCharacter(tx, ty, c);
    return true;
}

// ---------------------------------------------------------------------------------------------
// Vista, visión y sigilo

bool Map::isPointInView(int x, int y, int padding) const {
    const int left = viewportX_ - kViewHalfWidth, right = left + kViewWidth;
    const int bottom = viewportY_ - (kViewHalfHeight - 1), top = bottom + kViewHeight - 2;
    return x >= left - padding && x < right + padding && y >= bottom - padding && y < top + padding;
}

std::vector<int> Map::visibleTiles() const {
    std::vector<int> result;
    const int left = viewportX_ - kViewHalfWidth, right = left + kViewWidth;
    const int bottom = viewportY_ - (kViewHalfHeight - 1), top = bottom + kViewHeight - 2;
    for (int x = left; x < right; ++x) {
        for (int y = bottom; y < top; ++y) {
            if (isValid(x, y)) result.push_back(y * width_ + x);
        }
    }
    return result;
}

void Map::alertNearbyEnemies() {
    for (Party* p : nearByEnemies_) {
        if (p->isAlert()) continue;
        p->setAlert();
        if (std::find(potentiallyAlertEnemies_.begin(), potentiallyAlertEnemies_.end(), p) == potentiallyAlertEnemies_.end()) {
            potentiallyAlertEnemies_.push_back(p);
        }
    }
}

std::vector<int> Map::accessibleTilesFromParty() const {
    if (combatAccessibleFlags_.size() != cells_.size()) combatAccessibleFlags_.assign(cells_.size(), 0);
    for (int index : combatAccessible_) combatAccessibleFlags_[static_cast<size_t>(index)] = 0;
    combatAccessible_ = accessibleTilesFromPoint(partyX_, partyY_, 0);
    for (int index : combatAccessible_) combatAccessibleFlags_[static_cast<size_t>(index)] = 1;
    return combatAccessible_;
}

bool Map::canDrawTacticalGrid(int x, int y) const {
    if (!isValid(x, y) || isWater(x, y) || !isPassable(x, y)) return false;
    const size_t i = static_cast<size_t>(y * width_ + x);
    return i < combatAccessibleFlags_.size() && combatAccessibleFlags_[i] != 0;
}

std::vector<int> Map::accessibleTilesFromPoint(int x, int y, int padding) const {
    // MapTileGrid.getAccessibleTilesFromPoint: búsqueda en anchura (vecinos arriba, abajo, derecha, izquierda).
    std::vector<int> result;
    if (!isValid(x, y)) return result;
    std::vector<char> seen(cells_.size(), 0);
    std::vector<int> frontier{y * width_ + x};
    seen[static_cast<size_t>(frontier[0])] = 1;
    while (!frontier.empty()) {
        std::vector<int> next;
        for (int index : frontier) {
            const int tx = index % width_, ty = index / width_;
            if (!isPassable(tx, ty) || isWater(tx, ty)) continue;
            result.push_back(index);
            const int nx[4] = {tx, tx, tx + 1, tx - 1};
            const int ny[4] = {ty + 1, ty - 1, ty, ty};
            for (int k = 0; k < 4; ++k) {
                if (!isValid(nx[k], ny[k]) || !isPointInView(nx[k], ny[k], padding)) continue;
                const int n = ny[k] * width_ + nx[k];
                if (seen[static_cast<size_t>(n)]) continue;
                seen[static_cast<size_t>(n)] = 1;
                next.push_back(n);
            }
        }
        frontier.swap(next);
    }
    return result;
}

void Map::revealPoint(int x, int y, int radius) {
    for (int i = x - radius; i < x + radius + 1; ++i) {
        for (int j = y - radius; j < y + radius + 1; ++j) {
            if (isValid(i, j)) setTileSpotted(i, j);
        }
    }
}

int Map::stealthBonus(int x, int y) const {
    // MapTile.getStealthBonus
    if (!isValid(x, y)) return 0;
    int bonus = -std::clamp(static_cast<int>(std::nearbyint(state(x, y).light.level() * 7.0f)) - 1, 0, 7);
    if (cell(x, y).concealment) bonus += 3;
    return bonus;
}

void Map::setTileSpotted(int x, int y) {
    // MapTile.setSpotted
    TileState& s = state(x, y);
    s.spotted = true;
    Party* p = party(x, y);
    if (p && !s.light.isIlluminated() && !p->isPC() && !p->isSpotted() && playerParty_ && playerParty_->current() && random_) {
        Character& pc = *playerParty_->current();
        Character& npc = *p->current();
        const int dc = npc.currentValue("ATT_Stealth") + stealthBonus(x, y) + 3;
        const bool seen = testRandom("Awareness", pc.currentValue("ATT_Awareness"), dc, 1, *random_).success;
        if (seen || (p->current()->isUnique() && !p->isHostile())) p->setSpotted();
    }
    // setSpottedOnce (el script del prop al verse por primera vez llegará con esos scripts)
    s.spottedOnce = true;
}

void Map::setTileLightLevel(int x, int y, float value) {
    TileState& s = state(x, y);
    s.light.setLightLevel(value);
    if (!s.light.isIlluminated()) return;
    if (s.spotted) {
        if (Party* p = party(x, y)) p->setSpotted();
    }
    MapProp* prop = propAt(x, y);  // getPropOrGuestProp
    if (s.spotted && prop && prop->hidden && playerParty_ && playerParty_->current() && random_) {
        // Character.testAwarenessStatic (SkaldTestRandomVsStatic): 2d6 + Percepción contra la dificultad.
        const Character& pc = *playerParty_->current();
        if (testRandom("Awareness", pc.currentValue("ATT_Awareness"), prop->data->spotDC, 1, *random_).success) {
            prop->hidden = false;  // Prop.clearHidden
            if (!prop->effects) prop->effects = std::make_shared<VisualEffects>();
            prop->effects->setForceHighlight(180);
            ++spottedProps_;
        }
    }
}

int Map::takeSpottedProps() {
    int n = spottedProps_;
    spottedProps_ = 0;
    if (above_) n += above_->takeSpottedProps();
    return n;
}

void Map::attemptToSneak(Character& sneaker, Character& observer) {
    // Character.attemptToSneak
    if (!isValid(observer.tileX(), observer.tileY()) || !state(observer.tileX(), observer.tileY()).spotted || !random_) return;
    const int tileBonus = stealthBonus(sneaker.tileX(), sneaker.tileY());
    int distanceBonus = 0;
    const float distance = linearDistance(sneaker.tileX(), sneaker.tileY(), observer.tileX(), observer.tileY());
    if (distance == 1.0f) distanceBonus = -6;
    else if (distance < 2.0f) distanceBonus = -3;
    else if (distance > 5.0f) distanceBonus = 2;
    const AttributeTest test =
        testRandom("Awareness", observer.currentValue("ATT_Awareness"), sneaker.currentValue("ATT_Stealth") + tileBonus + distanceBonus, 1, *random_);
    int loss = 0;
    if (!observer.isAsleep()) loss = random_->range(1, 4);  // DicePoolVariable(1, 3)
    if (test.degree > 0) loss += test.degree * 4;
    sneaker.adjustHiddenDegree(-loss);
}

bool Map::hasLineOfSightToParty(const Party& observer) const {
    return playerParty_ && testLineOfSight(playerParty_->tileX(), playerParty_->tileY(), observer.tileX(), observer.tileY());
}

bool Map::isPlayerPartyInNeighborhood(int x, int y) const {
    const int nx[4] = {x, x, x + 1, x - 1};
    const int ny[4] = {y + 1, y - 1, y, y};
    for (int k = 0; k < 4; ++k) {
        const Party* p = partyRaw(nx[k], ny[k]);
        if (p && p->isPC()) return true;
    }
    return false;
}

void Map::pixelOffsetForNearbyCharacters(int x, int y, int& dx, int& dy) {
    dx = dy = 0;
    constexpr int kOffset = 2;
    if (isValid(x - 1, y) && !isTileOpenAndPassable(x - 1, y)) dx += kOffset;
    if (isValid(x + 1, y) && !isTileOpenAndPassable(x + 1, y)) dx -= kOffset;
    if (isValid(x, y + 1) && !isTileOpenAndPassable(x, y + 1)) dy -= kOffset;
    if (isValid(x, y - 1) && !isTileOpenAndPassable(x, y - 1)) dy += kOffset;
}

// ---------------------------------------------------------------------------------------------
// PNJ cercanos

void Map::clearNPCLists() {
    nearByEnemies_.clear();
    potentiallyAlertEnemies_.clear();
    nearByFriendlies_.clear();
}

bool Map::areOpponentsAlert() const {
    for (const Party* p : potentiallyAlertEnemies_) {
        if (p->isAlert()) return true;
    }
    return false;
}

bool Map::isCharacterNearby(const std::string& id) const {
    for (const auto* list : {&nearByEnemies_, &nearByFriendlies_}) {
        for (const Party* p : *list) {
            const Character* c = p->current();
            if (c && !c->isDead() && c->id() == id) return true;
        }
    }
    return false;
}

void Map::getAllVisibleNPCs(bool updateAlertTriggers) {
    if (!playerParty_ || !playerParty_->current()) return;
    clearNPCLists();
    playerParty_->clearBeingObserved();
    std::vector<Party*> gradual;
    Character& pc = *playerParty_->current();
    for (int index : accessibleTilesFromParty()) {
        const int x = index % width_, y = index / width_;
        Party* p = party(x, y);
        if (!p || p->isEmpty() || p->isPartyDead() || !state(x, y).spottedOnce) continue;
        p->levelScale();
        if (p->isHostile()) nearByEnemies_.push_back(p);
        else if (!p->isPC()) nearByFriendlies_.push_back(p);
        if (!hasLineOfSightToParty(*p)) continue;
        if (!p->isAlert()) {
            if (state(x, y).spotted) playerParty_->setBeingObserved();
            attemptToSneak(pc, *p->current());
            if (!pc.isHidden()) {
                if (p->isHostile()) potentiallyAlertEnemies_.push_back(p);
                gradual.push_back(p);
            }
        } else if (!pc.isHidden() && p->isHostile()) {
            potentiallyAlertEnemies_.push_back(p);
        }
    }
    pc.recoverHiddenDegree();
    if (!updateAlertTriggers) return;
    for (Party* p : gradual) p->setGradualAlert();
}

void Map::revealNearbyNPCs() {
    for (int index : accessibleTilesFromParty()) {
        const int x = index % width_, y = index / width_;
        if (Party* p = party(x, y)) revealPoint(p->tileX(), p->tileY(), 1);
    }
    getAllVisibleNPCs(false);
    // (Map.updateDrawLogic lo hace quien llama: Game::setPosition)
}

// ---------------------------------------------------------------------------------------------
// Movimiento de los PNJ (Map.moveNPC)

void Map::moveParty(Party& p, int fromX, int fromY, int toX, int toY) {
    setParty(toX, toY, &p);  // getTile(testX + num, testY + num2).setParty(party)
    clearParty(fromX, fromY);
}

void Map::moveNPC() {
    if (!playerParty_ || !random_) return;
    std::vector<Party*> done;
    int x = partyX_ - 1 - kViewHalfWidth;
    for (int i = 0; i < kWidthAndRim; ++i, ++x) {
        int y = partyY_ - 1 - kViewHalfHeight;
        for (int j = 0; j < kHeightAndRim; ++j, ++y) {
            if (!isValid(x, y)) continue;
            Party* p = party(x, y);
            if (!p || p == playerParty_ || std::find(done.begin(), done.end(), p) != done.end()) continue;
            done.push_back(p);
            if (p->isPartyDead() || p->isEmpty()) {
                clearParty(x, y);
                continue;
            }
            if (linearDistance(partyX_, partyY_, x, y) < 2.0f) {
                if (p->shouldTurnToFacePC()) p->turnToPoint(partyX_);
                p->fireApproachTrigger();
            }
            p->updateMoveMode();
            switch (p->moveMode()) {
                case Character::MoveMode::Home:
                    if (p->isAlert()) moveTowardsPC(*p, x, y);
                    break;
                case Character::MoveMode::Roam: moveRandom(*p, x, y); break;
                case Character::MoveMode::PatrolEW: moveNPCPatrolEW(*p, x, y); break;
                case Character::MoveMode::PatrolNS: moveNPCPatrolNS(*p, x, y); break;
                case Character::MoveMode::RoamIfAlert:
                case Character::MoveMode::Flee:
                    if (p->isAlert()) moveRandom(*p, x, y);
                    break;
                default: break;
            }
        }
    }
}

void Map::moveNPCPatrolEW(Party& p, int x, int y) {
    if (p.facing() == 0 || p.facing() == 2) p.setFacing(1);
    if (p.facing() == 1 && !isLocationUseableForParty(&p, x + 1, y)) p.setFacing(3);
    if (p.facing() == 3 && !isLocationUseableForParty(&p, x - 1, y)) p.setFacing(1);
    moveNPCTowardsFacing(p, x, y);
}

void Map::moveNPCPatrolNS(Party& p, int x, int y) {
    if (p.facing() == 1 || p.facing() == 3) p.setFacing(0);
    if (p.facing() == 0 && !isLocationUseableForParty(&p, x, y + 1)) p.setFacing(2);
    if (p.facing() == 2 && !isLocationUseableForParty(&p, x, y - 1)) p.setFacing(0);
    moveNPCTowardsFacing(p, x, y);
}

void Map::moveNPCTowardsFacing(Party& p, int x, int y) {
    if (!playerParty_->isInteractPartyMounted() && isPlayerPartyInNeighborhood(x, y)) p.processContactTrigger();
    int dx = 0, dy = 0;
    if (p.facing() == 3 && isLocationUseableForParty(&p, x - 1, y)) dx = -1;
    else if (p.facing() == 1 && isLocationUseableForParty(&p, x + 1, y)) dx = 1;
    else if (p.facing() == 2 && isLocationUseableForParty(&p, x, y - 1)) dy = -1;
    else if (p.facing() == 0 && isLocationUseableForParty(&p, x, y + 1)) dy = 1;
    if (dx != 0 || dy != 0) moveParty(p, x, y, x + dx, y + dy);
}

void Map::moveTowardsPC(Party& p, int x, int y) {
    if (!playerParty_->isInteractPartyMounted() && isPlayerPartyInNeighborhood(x, y)) {
        p.processContactTrigger();
        contactTargetX_ = x;  // tileGrid.setTargetTile(testX, testY)
        contactTargetY_ = y;
        contactTargetPending_ = true;
        return;
    }
    if (!hasLineOfSightToParty(p) || playerParty_->current()->isHidden()) return;
    int dx = 0, dy = 0;
    const int px = partyX_, py = partyY_;
    if (random_->range(1, 100) < 50) {
        if (x > px && isLocationUseableForParty(&p, x - 1, y)) dx = -1;
        else if (x < px && isLocationUseableForParty(&p, x + 1, y)) dx = 1;
        else if (y > py && isLocationUseableForParty(&p, x, y - 1)) dy = -1;
        else if (y < py && isLocationUseableForParty(&p, x, y + 1)) dy = 1;
    } else if (y > py && isLocationUseableForParty(&p, x, y - 1)) {
        dy = -1;
    } else if (y < py && isLocationUseableForParty(&p, x, y + 1)) {
        dy = 1;
    } else if (x > px && isLocationUseableForParty(&p, x - 1, y)) {
        dx = -1;
    } else if (x < px && isLocationUseableForParty(&p, x + 1, y)) {
        dx = 1;
    }
    if (dx != 0 || dy != 0) moveParty(p, x, y, x + dx, y + dy);
}

void Map::moveRandom(Party& p, int x, int y) {
    int dx = 0, dy = 0;
    const int roll = random_->range(1, 6);
    if (roll == 1 && isLocationUseableForParty(&p, x - 1, y)) dx = -1;
    else if (roll == 2 && isLocationUseableForParty(&p, x + 1, y)) dx = 1;
    else if (roll == 3 && isLocationUseableForParty(&p, x, y - 1)) dy = -1;
    else if (roll == 4 && isLocationUseableForParty(&p, x, y + 1)) dy = 1;
    if ((dx != 0 || dy != 0) && (x + dx != partyX_ || y + dy != partyY_)) moveParty(p, x, y, x + dx, y + dy);
}

void Map::playMoveSound(int x, int y) {
    AudioControl* audio = audio::control();
    if (!audio || !isValid(x, y)) return;
    const MapCell& c = cell(x, y);
    if (c.concealment && c.animateAsWater) {
        audio->playMoveSoundWater();
    } else if (c.concealment) {
        audio->playMoveSoundVegetation();
    } else if (Character* character = characterAt(x, y); character && character->isHidden()) {
        audio->playMoveSoundStealth();
    } else {
        audio->playMoveSound();
    }
}

}  // namespace skald
