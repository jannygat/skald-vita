// CombatEncounter, InitiativeList y CombatLog del original.
#include "game/Combat.h"

#include "game/Audio.h"

#include <algorithm>

#include "core/Log.h"
#include "game/Game.h"
#include "game/TextTools.h"

namespace skald {

void CombatLog::addHeader(const std::string& name, const std::string& content) {
    add(std::string(tags::kCyan) + text::upper(name) + tags::kClose, content);
}

// ---------------------------------------------------------------------------------------------
// InitiativeList

InitiativeList::InitiativeList(Game& game, Party& players, Party& opponents, Party& allies)
    : game_(game), players_(players), opponents_(opponents), allies_(allies) {
    rollInitiative();
}

void InitiativeList::rollInitiative() {
    // Solo tiran los que no están ya en la lista (los muertos salen al ordenarla y vuelven a tirar).
    for (Party* p : {&players_, &opponents_, &allies_}) {
        for (Character* c : p->members) addIntoInitiativeList(c);
    }
    sort();
}

void InitiativeList::addIntoInitiativeList(Character* c) {
    if (std::find(list_.begin(), list_.end(), c) != list_.end()) return;
    c->rollInitiative();
    list_.push_back(c);
}

void InitiativeList::sort() {
    // sortInitiativeList: inserción (los empates conservan el orden) y sin los muertos.
    std::vector<Character*> sorted;
    for (Character* c : list_) {
        if (c->isDead()) continue;
        if (sorted.empty()) {
            sorted.push_back(c);
            continue;
        }
        for (size_t i = 0; i < sorted.size(); ++i) {
            if (c->currentInitiative() > sorted[i]->currentInitiative()) {
                sorted.insert(sorted.begin() + static_cast<long>(i), c);
                break;
            }
            if (i == sorted.size() - 1) {
                sorted.push_back(c);
                break;
            }
        }
    }
    list_ = std::move(sorted);
}

void InitiativeList::setCurrentCharacter(Character* c) {
    // El grupo pasa a llevarlo el personaje del turno (o, si es un enemigo, el PJ al que ataca).
    if (c->isPC()) game_.setCurrentPC(c);
    else if (c->isHostile() && c->targetOpponent()) game_.setCurrentPC(c->targetOpponent());
    c->startOfTurnUpkeep();
    current_ = c;
}

void InitiativeList::setNextCharacter() {
    if (list_.empty()) return;
    if (!current_) setCurrentCharacter(list_[0]);
    for (size_t i = 0; i < list_.size(); ++i) {
        if (list_[i] != current_) continue;
        if (current_->hasRemainingCombatMovesOrAttacks() && !current_->isHoldingAction()) return;
        if (i == list_.size() - 1) {
            current_ = nullptr;
            return;
        }
        setCurrentCharacter(list_[i + 1]);
    }
    current_ = nullptr;  // (el actual ya no está en la lista: se acaba la ronda)
}

ActionResult InitiativeList::holdCurrentCharactersAction() {
    Character* c = current_;
    if (isCurrentCharacterLast()) {
        c->setWaitInCombat();
        return {false, false, c->name() + " is already last in initiative order."};
    }
    if (!c->canHoldAction()) {
        c->setWaitInCombat();
        return {false, false, "Characters cannot hold actions once they have begun acting."};
    }
    c->holdAction();
    // setLowestInitiativeMinusOne
    if (!list_.empty()) {
        int lowest = list_[0]->currentInitiative();
        for (const Character* other : list_) lowest = std::min(lowest, other->currentInitiative());
        c->setCurrentInitiative(lowest - 1);
    }
    setNextCharacter();
    sort();
    return {true, true, c->name() + " holds " + c->hisHer() + " action."};
}

std::string InitiativeList::printInitiativeOrder() const {
    std::string s;
    for (const Character* c : list_) {
        const std::string name = c->nameColored();
        if (c == current_) s += text::upper(name) + " " + c->printInitiativeStatus() + "\n";
        else if (current_ && current_->targetOpponent() && c == current_->targetOpponent()) s += name + "* " + c->printInitiativeStatus() + "\n";
        else s += name + " " + c->printInitiativeStatus() + "\n";
    }
    return s;
}

std::string InitiativeList::printInitiativeOrderWithRoll() const {
    std::string s;
    for (const Character* c : list_) {
        s += c->nameColored() + " (" + c->printInitiativeStatus() + ") Initiative: " + std::to_string(c->currentInitiative()) + "\n";
    }
    return s;
}

// ---------------------------------------------------------------------------------------------
// CombatEncounter

namespace {
// Party.startOfCombatUpkeep
void partyStartOfCombatUpkeep(Party& party, Party& opponents) {
    party.setSpotted();
    party.setGradualAlert();
    for (Character* c : party.members) {
        c->setOpponentParty(&opponents);
        c->setCombatAllyParty(&party);
        c->startOfCombatUpkeep();
    }
}

std::vector<Character*> liveCharacters(const Party& party) {
    std::vector<Character*> list;
    for (Character* c : party.members) {
        if (!c->isDead()) list.push_back(c);
    }
    return list;
}

bool partyContains(const Party& party, const Character* c) { return std::find(party.members.begin(), party.members.end(), c) != party.members.end(); }
}  // namespace

CombatEncounter::CombatEncounter(Game& game) : game_(game), map_(*game.map_), players_(game.party_) {
    game_.combatLog_.clear();
    map_.revealNearbyNPCs();
    game_.refreshMap();
    map_.fetchCharactersJustOutsideCombat();
    game_.refreshMap();
    map_.deployParty();
    opponents_ = std::make_unique<Party>();
    allies_ = std::make_unique<Party>();
    lootInventory_ = game_.itemFactory_.makeInventory();
    partyStartOfCombatUpkeep(players_, *opponents_);
    game_.originalPartyOrder_ = players_.members;  // setOriginalOrder
    for (Party* p : map_.nearByEnemies()) {
        for (Character* c : p->members) opponents_->addWithoutSettingPosition(c);
    }
    partyStartOfCombatUpkeep(*opponents_, players_);
    for (Party* p : map_.nearByFriendlies()) {
        for (Character* c : p->members) {
            if (c->canAttack()) allies_->addWithoutSettingPosition(c);
        }
    }
    partyStartOfCombatUpkeep(*allies_, *opponents_);
    map_.clearNPCLists();
    initiative_ = std::make_unique<InitiativeList>(game_, players_, *opponents_, *allies_);
    updatePositionalInfoAll();
    logRound();
}

CombatEncounter::~CombatEncounter() = default;

bool CombatEncounter::shouldIDrawUI() const {
    if (isStateIntro() || isStatePlanningPlayer()) return !currentCharacter() || !currentCharacter()->hasUpcomingAttack();
    return false;
}

void CombatEncounter::holdCurrentCharacterAction() {
    if (!currentCharacter()) return;
    const ActionResult result = initiative_->holdCurrentCharactersAction();
    if (!result.success) game_.addPopUpOK(result.result);
    state_ = State::Result;
    clearDescription();
    addToDesc(result.result);
}

void CombatEncounter::updateMousePosition(bool tileChanged) {
    Character* c = currentCharacter();
    map_.setClosestTileToMouseTile(c);
    if (tileChanged && c && c->isPC() && c->canCharacterCombatMove() && !c->moveAlongCombatPath && !c->isPanicked() && canMouseMove() &&
        map_.hasMouseTile()) {
        map_.findCombatPath(*c, map_.mouseX(), map_.mouseY());
    }
}

void CombatEncounter::placeCharacterAtMouseTile(Character* c) {
    if (!c || !map_.hasMouseTile()) return;
    const int mx = map_.mouseX(), my = map_.mouseY();
    if (Party* p = map_.party(mx, my)) {
        if (p->isPC() && !p->isEmpty()) game_.setCurrentPC(p->current());
    } else if (map_.isPreCombatPlacementTile(mx, my)) {
        map_.clearParty(c->tileX(), c->tileY());
        map_.addCharacter(mx, my, c);
        c->snapToGrid();
    }
}

void CombatEncounter::cycleTargetForPlayerCharacter() {
    Character* c = currentCharacter();
    if (!c || !isCurrentCharacterPlayer()) return;
    // Party.getNextLiveCharacterButDontSet
    Character* target = c->targetOpponent();
    Character* next = nullptr;
    const std::vector<Character*>& list = opponents_->members;
    if (!list.empty() && target) {
        if (list.size() == 1) {
            next = target;
        } else {
            const auto it = std::find(list.begin(), list.end(), target);
            if (it == list.end()) {
                next = target;
            } else {
                const size_t start = static_cast<size_t>(it - list.begin());
                next = target;
                for (size_t j = start + 1; j != start; ++j) {
                    if (j >= list.size()) j = 0;
                    if (j == start) break;
                    if (!list[j]->isDead()) {
                        next = list[j];
                        break;
                    }
                }
            }
        }
    }
    c->setTargetOpponent(next);
}

void CombatEncounter::placeCharacterAtAdjacentTile(Character* c, int dx, int dy) {
    if (!c) return;
    const int fromX = c->tileX(), fromY = c->tileY();
    const int x = fromX + dx, y = fromY + dy;
    if (!map_.isValid(x, y) || !map_.isPreCombatPlacementTile(x, y)) return;
    Character* other = nullptr;
    if (Party* p = map_.party(x, y)) {
        if (!p->isPC()) return;
        other = p->current();
        map_.clearParty(x, y);
    }
    map_.clearParty(fromX, fromY);
    map_.addCharacter(x, y, c);
    c->snapToGrid();
    if (other) {
        map_.addCharacter(fromX, fromY, other);
        other->snapToGrid();
    }
}

bool CombatEncounter::canMouseMove() const { return isStatePlanningPlayer() && map_.hasNextMoveTile(); }

void CombatEncounter::moveToMouse() {
    Character* c = currentCharacter();
    if (!isStatePlanningPlayer() || !c || !c->canCharacterCombatMove() || !canMouseMove() || !map_.hasMouseTile()) return;
    const int x = map_.mouseX(), y = map_.mouseY();
    Character* live = map_.liveCharacterAt(x, y);
    if (live && c->isNPCHostile(map_.characterAt(x, y))) {
        Character* there = map_.characterAt(x, y);
        if (c->targetOpponent() != there) {
            c->setTargetOpponent(there);
            if (!c->isTargetInRange()) map_.findCombatPath(*c, x, y);
            return;
        }
        if (c->targetOpponent() == there && c->isWeaponRanged() && c->isTargetInRange()) {
            gotoNextState();
            return;
        }
    }
    if (c->moveAlongCombatPath) {
        c->moveAlongCombatPath = false;
    } else if (c->navigationCourseHasNodes() && c->navigationCourse().back().first == x && c->navigationCourse().back().second == y) {
        c->moveAlongCombatPath = true;
        moveCurrentCharacterAlongPath();
    } else {
        map_.findCombatPath(*c, x, y);
        Character* there = map_.characterAt(x, y);
        if (c->targetOpponent() && there && there == c->targetOpponent()) {
            c->moveAlongCombatPath = true;
            moveCurrentCharacterAlongPath();
        }
    }
    c->setWaitInCombat();
    if (!isStateResult()) gotoNextState();
}

void CombatEncounter::moveCurrentCharacterAlongPath() {
    Character* c = currentCharacter();
    if (c->navigationCourseHasNodes() && c->hasRemainingCombatMovesOrAttacks()) {
        const std::pair<int, int> node = c->popNavigationNode();
        const Party* tileParty = c->tileParty();
        const int px = tileParty ? tileParty->tileX() : c->tileX(), py = tileParty ? tileParty->tileY() : c->tileY();
        moveCharacter(node.first - px, node.second - py);
    } else {
        c->moveAlongCombatPath = false;
        c->setWaitInCombat();
    }
    gotoNextState();
}

bool CombatEncounter::setNextCharacter() {
    initiative_->sort();
    Character* previous = currentCharacter();
    initiative_->setNextCharacter();
    if (previous && currentCharacter() != previous) previous->endOfTurnUpkeep();
    if (!currentCharacter()) return false;
    updateHidden(currentCharacter());
    selectTargetsForCurrentCharacter();
    return true;
}

bool CombatEncounter::isCurrentCharacterReadyForResults() const {
    Character* c = currentCharacter();
    return c && game_.characterMovementComplete(*c);
}

void CombatEncounter::gotoNextState() {
    if (isStateIntro()) {
        startOfCombatUpkeep();
    } else if (isStatePlanningPlayer()) {
        if (!resolveAction().performed) state_ = State::FailedAction;
        else if (!currentCharacter()->hasRemainingCombatMovesOrAttacks() || currentCharacter()->hasUpcomingAttack()) state_ = State::Resolving;
    } else if (isStateFailedAction()) {
        if (!currentCharacter()->hasRemainingCombatMovesOrAttacks()) {
            state_ = State::Result;
        } else if (currentCharacter()->isPC()) {
            state_ = State::PlanningPlayer;
        } else {
            logError("Un PNJ ha fallado una acción de combate");
            state_ = State::Result;
        }
    } else if (isStateResult()) {
        forceNextCharacter();
    } else if (isStateResolving()) {
        state_ = State::Result;
    }
    updatePositionalInfoAll();
}

void CombatEncounter::forceNextCharacter() {
    if (!setNextCharacter()) endOfRoundUpkeep();
    resolveActionAndSetState();
}

bool CombatEncounter::shouldIAutoResolve() const {
    if (autoResolve) return true;
    Character* c = currentCharacter();
    if (!c) return false;
    if (c->shouldYouAutoResolveMyActions()) return true;
    return c->isPC() && isStateResult();
}

void CombatEncounter::endOfRoundUpkeep() {
    ++turns_;
    startOfRoundUpkeep();
    logRound();
}

void CombatEncounter::logRound() {
    game_.combatLog_.addHeader("ROUND " + std::to_string(turns_), "Round " + std::to_string(turns_) + "\n\n" + initiative_->printInitiativeOrderWithRoll());
}

void CombatEncounter::startOfCombatUpkeep() {
    startOfRoundUpkeep();
    resolveActionAndSetState();
}

void CombatEncounter::startOfRoundUpkeep() {
    clearDescription();
    initiative_->rollInitiative();
    makeCharactersReady();
    addToDesc(printInitiativeOrder());
    setNextCharacter();
}

void CombatEncounter::resolveActionAndSetState() {
    if (isCurrentCharacterPlayer()) {
        state_ = State::PlanningPlayer;
        return;
    }
    resolveAction();
    state_ = State::Resolving;
}

void CombatEncounter::defend() {
    if (Character* c = currentCharacter()) c->defend();
    gotoNextState();
}

std::string CombatEncounter::title() const {
    if (state_ == State::Victory) return "Victory";
    if (isStateIntro()) return "Combat!";
    return "Round " + std::to_string(turns_);
}

void CombatEncounter::makeCharactersReady() {
    for (Party* p : {&players_, opponents_.get(), allies_.get()}) {
        for (Character* c : p->members) c->startOfRoundUpkeep();
    }
}

void CombatEncounter::selectTargetsForCurrentCharacter() {
    Character* c = currentCharacter();
    if (!c) return;
    if (partyContains(players_, c) || partyContains(*allies_, c)) selectTarget(c, {opponents_.get()});
    else if (partyContains(*opponents_, c)) selectTarget(c, {&players_, allies_.get()});
}

void CombatEncounter::selectTarget(Character* c, const std::vector<Party*>& opponents) {
    c->turnToTarget();
    if (c->hasValidTarget() || c->isDead()) return;
    std::vector<Character*> list;
    for (const Party* p : opponents) {
        const std::vector<Character*> live = liveCharacters(*p);
        list.insert(list.end(), live.begin(), live.end());
    }
    if (list.empty()) return;
    Character* target = map_.bestCombatTarget(*c, list);
    if (!target) target = list[static_cast<size_t>(game_.random_.range(0, static_cast<int>(list.size())))];
    if (target->isHidden()) target = nullptr;
    if (target) c->setTargetOpponent(target);
    else c->clearTargetOpponent();
    if (!c->targetOpponent() && !c->isPC()) c->defend();
    else c->turnToTarget();
}

std::string CombatEncounter::description() const {
    if (isPartyVictorious()) return "Victory!";
    if (isBattlefieldEmpty()) return "There are no enemies. Press ENTER to leave combat!";
    if (autoResolve) return "Auto-resolving round!\n\nPress any key to stop!";
    if (isStateIntro()) return "The party has been attacked! Prepare for combat!\n\nREMEMBER: You can press RETURN on your turn to auto-resolve combat!";
    if (isStateRound()) return "The combatants stare at each other from across the battlefield...";
    if (isStatePlanningPlayer()) return currentCharacter()->combatDescription();
    return combatDescription_;
}

ActionResult CombatEncounter::resolveAction() {
    clearDescription();
    Character* c = currentCharacter();
    ActionResult result;
    if (isCurrentCharacterPlayer() && !autoResolve && !c->shouldYouAutoResolveMyActions()) {
        result = c->resolveAction();
    } else {
        if (c->shouldIMove()) moveNPC();
        c->toggleOptimalWeapon();
        result = c->resolveActionAutomated();
    }
    addToDesc(result.result);
    game_.combatLogResult(c->name(), result);
    updatePositionalInfoAll();
    game_.refreshMap();  // combatMap.updateDrawLogic
    if (c->hasRemainingCombatMovesOrAttacks()) selectTargetsForCurrentCharacter();
    return result;
}

bool CombatEncounter::moveNPCIfNecessary() {
    if (isCurrentCharacterPlayer()) return false;
    if (currentCharacter()->shouldIMove()) {
        resolveAction();
        return true;
    }
    return false;
}

void CombatEncounter::summonCreature(int x, int y, const std::string& id, bool hostile) {
    Map& map = game_.map();
    if (id.empty() || !map.isValid(x, y) || !map.isTileOpenAndPassable(x, y) || !map.isTilePassableInCombat(x, y) ||
        !map.state(x, y).spotted) {
        return;
    }
    Character* c = game_.instantiateCharacter(id);
    if (!c) return;
    map.addCharacter(x, y, c);
    if (Party* p = map.partyRaw(x, y)) p->snapToGrid();
    // (el original no les da sus grupos de combate ni les hace startOfCombatUpkeep)
    if (hostile) opponents_->addWithoutSettingPosition(c);
    else allies_->addWithoutSettingPosition(c);
    c->setHostile(hostile);
    c->setSummoned();
    initiative_->addIntoInitiativeList(c);
    updatePositionalInfoAll();
}

void CombatEncounter::updatePositionalInfoAll() {
    for (Party* p : {&players_, allies_.get(), opponents_.get()}) {
        for (Character* c : liveCharacters(*p)) updatePositionalInfo(*c);
    }
}

void CombatEncounter::updatePositionalInfo(Character& c) {
    map_.updateFlanking(c);
    map_.updateNearbyAllyCount(c);
    map_.updateInMelee(c);
}

void CombatEncounter::moveNPC() {
    Character* c = currentCharacter();
    if (!c) return;
    if (c->isPanicked()) {
        if (c->isInMelee()) {
            const std::vector<int> tiles = map_.tilesToFleeTo(*c);
            if (tiles.empty()) {
                c->defend();
                return;
            }
            const int index = tiles[static_cast<size_t>(game_.random_.range(0, static_cast<int>(tiles.size())))];
            getPathAndMove(index % map_.width(), index / map_.width());
        }
    } else if (Character* target = c->targetOpponent()) {
        getPathAndMove(target->tileX(), target->tileY());
    } else {
        c->defend();
    }
}

void CombatEncounter::getPathAndMove(int x, int y) {
    const std::pair<int, int> step = getPathToTarget(*currentCharacter(), x, y);
    if (step.first != 0 || step.second != 0) moveCharacter(step.first, step.second);
    else currentCharacter()->defend();
}

std::pair<int, int> CombatEncounter::getPathToTarget(Character& c, int targetX, int targetY) {
    if (!c.navigationCourseHasNodes()) map_.findCombatPath(c, targetX, targetY);
    if (c.navigationCourseHasNodes()) {
        const std::pair<int, int> node = c.popNavigationNode();
        const Party* tileParty = c.tileParty();
        const int px = tileParty ? tileParty->tileX() : c.tileX(), py = tileParty ? tileParty->tileY() : c.tileY();
        return {node.first - px, node.second - py};
    }
    return map_.stepTowardsTarget(c.tileX(), c.tileY(), targetX, targetY);
}

void CombatEncounter::updateHidden(Character* c) {
    if (!c || !c->isHidden()) return;
    auto sneak = [&](const Party& observers) {
        for (Character* o : observers.members) map_.attemptToSneak(*c, *o);
    };
    if (!c->isHostile()) {
        sneak(*opponents_);
        return;
    }
    sneak(players_);
    sneak(*allies_);
}

void CombatEncounter::moveCharacter(int dx, int dy) {
    Character* c = currentCharacter();
    if (!c || !c->canCharacterCombatMove()) return;
    const int fromX = c->tileX(), fromY = c->tileY();
    const int x = fromX + dx, y = fromY + dy;
    c->turnToPoint(x, y);
    if (!map_.isTilePassableInCombat(x, y)) {
        if (!isCurrentCharacterPlayer() || autoResolve) c->combatMove();
        else c->setWaitInCombat();
        return;
    }
    if (!map_.isTileOpen(x, y)) {
        Character* other = map_.characterAt(x, y);
        if (!other) {
            c->setWaitInCombat();
            return;
        }
        if (c->targetOpponent() != other) {
            if (!other->isDead() && c->isNPCHostile(other)) {
                c->setTargetOpponent(other);
                c->setWaitInCombat();
            } else if (!c->isNPCHostile(other)) {
                // Intercambio con un aliado.
                map_.clearParty(fromX, fromY);
                map_.clearParty(x, y);
                map_.addCharacter(x, y, c);
                map_.playMoveSound(x, y);
                map_.addCharacter(fromX, fromY, other);
                c->combatSwap();
            }
        }
        // (si es su objetivo no se mueve: la orden sigue siendo atacar)
        return;
    }
    map_.clearParty(fromX, fromY);
    map_.addCharacter(x, y, c);
    map_.playMoveSound(x, y);
    c->combatMove();
    updateHidden(c);
}

ActionResult CombatEncounter::overrunTarget() {
    // CombatEncounter.overrunTarget: al matar cuerpo a cuerpo, el atacante ocupa la casilla del caído.
    Character* c = currentCharacter();
    if (!c) return {false, false, "No active character!"};
    Character* target = c->targetOpponent();
    if (!target) return {false, false, c->name() + " does not have a target"};
    if (!target->isDead()) return {false, false, target->name() + " is not dead!"};
    const int cx = c->tileX(), cy = c->tileY(), tx = target->tileX(), ty = target->tileY();
    const bool adjacent = (cx == tx && (cy == ty - 1 || cy == ty + 1)) || (cy == ty && (cx == tx - 1 || cx == tx + 1));
    if (!adjacent) return {false, false, "Target is too far away!"};
    map_.party(tx, ty);  // MapTile.updateDeadPartyStatus: el caído pasa a la lista de muertos
    map_.clearParty(cx, cy);
    map_.addCharacter(tx, ty, c);
    target->effects().setShaken();
    audio::playSound("Bump1");
    return {true, true, c->name() + " pushed target"};
}

ActionResult CombatEncounter::pushTarget() {
    Character* c = currentCharacter();
    if (!c) return {false, false, "No active character!"};
    Character* target = c->targetOpponent();
    if (!target) return {false, false, c->name() + " does not have a target"};
    const int cx = c->tileX(), cy = c->tileY(), tx = target->tileX(), ty = target->tileY();
    int x = 0, y = 0;
    if (cx == tx) {
        x = cx;
        if (cy == ty - 1) y = ty + 1;
        else if (cy == ty + 1) y = ty - 1;
        else return {false, false, "Target is too far away!"};
    } else {
        if (cy != ty) return {false, false, "Target is too far away!"};
        y = cy;
        if (cx == tx - 1) x = tx + 1;
        else if (cx == tx + 1) x = tx - 1;
        else return {false, false, "Target is too far away!"};
    }
    if (!map_.isValid(x, y) || !map_.isTilePassableInCombat(x, y) || !map_.isTileOpen(x, y)) {
        return {false, false, "There is no room to push target!"};
    }
    map_.clearParty(tx, ty);
    map_.clearParty(cx, cy);
    map_.addCharacter(x, y, target);
    map_.addCharacter(tx, ty, c);
    target->effects().setShaken();
    audio::playSound("Bump1");
    return {true, true, c->name() + " pushed target"};
}

void CombatEncounter::winCombat() {
    for (Character* c : liveCharacters(*opponents_)) c->kill();
}

void CombatEncounter::loot() {
    // calculateXP y lo que sueltan los enemigos en sus casillas.
    if (xpBuffer_ == 0) {
        xpBuffer_ = calculateOpponentXPValue();
        for (Character* c : players_.members) {  // Party.addCombatXp
            const DifficultyDef* d = game_.difficultySettings();
            if (c->isDead() && !(d && d->xpForDowned)) continue;
            c->addXp(xpBuffer_);
        }
    }
    for (Character* c : opponents_->members) {
        const int x = c->tileX(), y = c->tileY();
        Inventory* tile = map_.tileInventory(x, y);
        if (!tile) continue;
        // Character.dropLoot: lo que se puede saquear y sus equipos de botín.
        Character* main = players_.mainCharacter();
        const int goldBonus = main ? main->currentValue("ATT_GoldDropBonus") : 0;
        if (c->inventory()) c->inventory()->dropAllLootableItems(*tile, game_.random_, goldBonus);
        for (const std::string& loadout : c->def().loadoutLootList) game_.itemFactory_.applyLoadout(loadout, *tile);
        const int index = y * map_.width() + x;
        if (!tile->empty() && std::find(lootTiles_.begin(), lootTiles_.end(), index) == lootTiles_.end()) lootTiles_.push_back(index);
    }
}

int CombatEncounter::calculateOpponentXPValue() {
    // Party.calculateOpponentXPValue: (nivel siguiente medio / 6) × (poder rival / poder propio) × factor aliados.
    auto power = [](const Party& p) {
        int total = 0;
        for (const Character* c : p.members) total += c->powerLevel();
        return total;
    };
    auto compare = [&](const Party& mine) { return static_cast<float>(power(*opponents_)) / static_cast<float>(power(mine)); };
    const float ratio = compare(players_);
    float allyFactor = 1.0f;
    if (!allies_->isEmpty()) {
        allyFactor = 1.0f - ratio / (compare(*allies_) + ratio);
        if (allyFactor < 0.5f) allyFactor = 0.5f;
        else if (allyFactor > 1.0f) allyFactor = 1.0f;
    }
    int nextLevel = 0;
    for (const Character* c : players_.members) nextLevel += c->nextLevelXp();
    nextLevel = players_.members.empty() ? 0 : nextLevel / static_cast<int>(players_.members.size());
    return static_cast<int>(static_cast<float>(nextLevel / 6) * ratio * allyFactor);
}

void CombatEncounter::clearCombatUpkeep() {
    // Party.postCombatUpkeep de los tres bandos y los scripts de victoria.
    game_.postCombatUpkeep(players_, true);
    game_.postCombatUpkeep(*allies_, false);
    game_.postCombatUpkeep(*opponents_, false);
    if (opponents_->isPartyDead()) {
        for (Party* p : {&players_, allies_.get()}) {
            for (Character* c : p->members) game_.runScriptAs(*c, c->def().victoryTrigger);
        }
    }
    if (players_.isPartyDead()) {
        for (Character* c : opponents_->members) game_.runScriptAs(*c, c->def().victoryTrigger);
    }
}

bool CombatEncounter::lootBufferHasLoot() const { return !lootTiles_.empty() || !lootInventory_->empty(); }

std::vector<Inventory*> CombatEncounter::takeLootBufferContent() {
    std::vector<Inventory*> list{lootInventory_.get()};
    for (int index : lootTiles_) {
        if (Inventory* inv = map_.tileInventory(index % map_.width(), index / map_.width())) list.push_back(inv);
    }
    lootTiles_.clear();
    return list;
}

void CombatEncounter::addItemToLootBuffer(std::unique_ptr<Item> item) { lootInventory_->addItem(std::move(item)); }

}  // namespace skald
