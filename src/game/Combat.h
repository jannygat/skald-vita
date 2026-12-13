#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/Items.h"
#include "game/Party.h"

namespace skald {

class Game;
class Map;

// CombatLog: lo que pasa en el combate (nombre y texto completo), para la pantalla del registro.
class CombatLog {
public:
    struct Entry {
        std::string name, content;
    };
    void clear() { entries_.clear(); }
    void add(const std::string& name, const std::string& content) { entries_.push_back({name, content}); }
    void addHeader(const std::string& name, const std::string& content);  // en cian y en mayúsculas
    const std::vector<Entry>& entries() const { return entries_; }

private:
    std::vector<Entry> entries_;
};

// InitiativeList: el orden de los turnos. Cada uno tira iniciativa al entrar en la lista (2d6 + Iniciativa, −7 si
// le pillan desprevenido); se reordena en cada turno y los muertos salen.
class InitiativeList {
public:
    InitiativeList(Game& game, Party& players, Party& opponents, Party& allies);
    Character* current() const { return current_; }
    const std::vector<Character*>& list() const { return list_; }
    void rollInitiative();
    void addIntoInitiativeList(Character* c);
    void setNextCharacter();
    void sort();
    ActionResult holdCurrentCharactersAction();
    std::string printInitiativeOrder() const;
    std::string printInitiativeOrderWithRoll() const;

private:
    void setCurrentCharacter(Character* c);
    bool isCurrentCharacterLast() const { return !list_.empty() && list_.back() == current_; }

    Game& game_;
    Party& players_;
    Party& opponents_;
    Party& allies_;
    std::vector<Character*> list_;
    Character* current_ = nullptr;
};

// CombatEncounter del original: los bandos, la iniciativa, el estado del turno y las órdenes del jugador. Se
// juega sobre el mapa actual; cada personaje del grupo ocupa su propia casilla mientras dura.
class CombatEncounter {
public:
    explicit CombatEncounter(Game& game);
    ~CombatEncounter();

    Party& playerParty() { return players_; }
    Party& opponentParty() { return *opponents_; }
    Party& allyParty() { return *allies_; }
    Character* currentCharacter() const { return initiative_ ? initiative_->current() : nullptr; }
    const InitiativeList& initiative() const { return *initiative_; }
    // CombatEncounter.summonCreature: si la casilla está libre, se ve y se puede pisar en combate.
    void summonCreature(int x, int y, const std::string& id, bool hostile);
    bool shouldIDrawUI() const;

    // Órdenes del jugador
    void holdCurrentCharacterAction();
    void updateMousePosition(bool tileChanged);  // tras poner la casilla del ratón en el mapa
    void placeCharacterAtMouseTile(Character* c);
    void cycleTargetForPlayerCharacter();
    void placeCharacterAtAdjacentTile(Character* c, int dx, int dy);
    bool canMouseMove() const;
    void moveToMouse();
    void moveCurrentCharacterAlongPath();
    void defend();
    void moveCharacter(int dx, int dy);
    ActionResult overrunTarget();
    // CombatEncounter.pushTarget: el objetivo de al lado retrocede una casilla y el que empuja ocupa la suya.
    ActionResult pushTarget();

    // Estados
    bool isStatePlanningPlayer() const { return state_ == State::PlanningPlayer; }
    bool isStateResolving() const { return state_ == State::Resolving; }
    bool isStateResult() const { return state_ == State::Result; }
    bool isStateFailedAction() const { return state_ == State::FailedAction; }
    bool isStateIntro() const { return state_ == State::Intro; }
    bool isStateRound() const { return state_ == State::Round; }
    bool isStateAContinueState() const { return isStateResult() || isStateRound() || isStateFailedAction() || isStateIntro(); }
    void gotoNextState();
    void forceNextCharacter();
    bool shouldIAutoResolve() const;
    bool isCurrentCharacterPlayer() const { return currentCharacter() && currentCharacter()->isPC(); }
    bool isCurrentCharacterReadyForResults() const;
    bool moveNPCIfNecessary();
    std::string title() const;
    std::string description() const;
    std::string printInitiativeOrder() const { return initiative_->printInitiativeOrder(); }
    bool autoResolve = false;

    // Final
    bool isBattlefieldEmpty() const { return opponents_->isEmpty(); }
    bool isPartyVictorious() const { return opponents_->isPartyDead(); }
    void winCombat();
    void loot();
    int xpBuffer() const { return xpBuffer_; }
    void clearCombatUpkeep();
    bool lootBufferHasLoot() const;
    std::vector<Inventory*> takeLootBufferContent();
    void addItemToLootBuffer(std::unique_ptr<Item> item);

private:
    enum class State { Intro, Round, PlanningPlayer, PlanningNPC, Result, Victory, Defeat, FailedAction, Execution, Resolving };
    bool setNextCharacter();
    void endOfRoundUpkeep();
    void logRound();
    void startOfCombatUpkeep();
    void startOfRoundUpkeep();
    void resolveActionAndSetState();
    void makeCharactersReady();
    void selectTargetsForCurrentCharacter();
    void selectTarget(Character* c, const std::vector<Party*>& opponents);
    ActionResult resolveAction();
    void updatePositionalInfoAll();
    void updatePositionalInfo(Character& c);
    void moveNPC();
    void getPathAndMove(int x, int y);
    std::pair<int, int> getPathToTarget(Character& c, int targetX, int targetY);
    void updateHidden(Character* c);
    void addToDesc(const std::string& s) { combatDescription_ += s + "\n\n"; }
    void clearDescription() { combatDescription_.clear(); }
    int calculateOpponentXPValue();

    Game& game_;
    Map& map_;
    Party& players_;
    std::unique_ptr<Party> opponents_;
    std::unique_ptr<Party> allies_;
    std::unique_ptr<InitiativeList> initiative_;
    State state_ = State::Intro;
    int xpBuffer_ = 0;
    int turns_ = 1;
    std::string combatDescription_;
    // LootBuffer: las casillas con lo que han soltado los enemigos y lo que se recupera (flechas).
    std::vector<int> lootTiles_;
    std::unique_ptr<Inventory> lootInventory_;
};

}  // namespace skald
