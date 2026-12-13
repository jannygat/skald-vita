// Métodos de script que cambian el mundo (DataControl / Map): props que se cambian, borran, activan o abren,
// teletransportes del grupo y algunos del grupo (daño, estados, aliento…).

#include <cstdlib>

#include "core/Log.h"
#include "game/Game.h"
#include "game/Props.h"

namespace skald {

namespace {

std::string boolText(bool value) { return value ? "True" : "False"; }

int toInt(const std::string& s) {  // int.Parse (si no es un número, el original registra el error)
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) logError("Script: '%s' no es un número", s.c_str());
    return static_cast<int>(v);
}

}  // namespace

std::string Game::randomListEntry(const std::string& listId) {
    // GameData.getRandomStringListEntry (con el azar del juego)
    const std::vector<std::string>* list = data_.randomList(listId);
    if (!list || list->empty()) return "";
    return (*list)[static_cast<size_t>(random_.range(0, static_cast<int>(list->size())))];
}

void Game::takeDamageAll(int amount, const std::vector<std::string>& types, bool silent) {
    // Party.takeDamageAll / takeDamageAllSilent: a todos; los que no llevan el grupo, sin efectos ni textos.
    if (party_.isEmpty()) return;
    Character* current = party_.current();
    for (Character* m : party_.members) {
        m->takeDamage(amount, types);
        if (m != current) m->clearEffectsBarksAndAnimations();
    }
    if (silent && current) current->clearEffectsBarksAndAnimations();
}

void Game::killAll() {
    // Party.killAll: los que siguen en pie.
    for (Character* m : party_.members) {
        if (!m->isDead()) m->kill();
    }
}

bool Game::callWorldMethod(const std::string& name, const std::vector<std::string>& a, bool hasArgs, std::string& result) {
    result.clear();
    auto need = [&](size_t n) {
        if (a.size() >= n && (n == 0 || hasArgs)) return true;
        logError("Script: %s necesita %u parámetros", name.c_str(), static_cast<unsigned>(n));
        return false;
    };
    // Map.updateDrawLogic tras cambiar los props del mapa actual.
    auto changed = [&](Map* m) {
        if (m && m == map_) mapView_.refresh(*map_, party_);
    };
    auto forAll = [&](Map* m, const std::string& propId, const std::function<void(Map&, MapProp&)>& fn) {
        if (!m) return;
        for (MapProp* p : m->propsById(propId)) fn(*m, *p);
        changed(m);
    };
    auto replaceAll = [&](Map* m, const std::string& propId, const std::string& newId) {
        // Map.replaceAllPropsById: uno nuevo en la casilla de cada uno (que lo sustituye).
        const PropData* pd = data_.prop(newId);
        if (!pd) {
            logError("No existe el prop %s", newId.c_str());
            return;
        }
        forAll(m, propId, [&](Map& map, MapProp& p) {
            if (map.propAt(p.x, p.y) != &p) p.removed = true;
            map.placeProp(pd, p.x, p.y, assets_);
        });
    };

    // --- Props por id ---
    if (name == "replaceAllPropsById") {
        if (need(2) && map_) replaceAll(map_, a[0], a[1]);
    } else if (name == "replaceAllPropsByIdOnMap") {  // (propId; newProp; mapId)
        if (need(3)) replaceAll(world_.map(a[2]), a[0], a[1]);
    } else if (name == "deleteAllPropsById" || name == "deleteAllPropsByIdOnMap") {
        if (!need(name == "deleteAllPropsById" ? 1 : 2)) return true;
        Map* m = name == "deleteAllPropsById" ? map_ : world_.map(a[1]);
        forAll(m, a[0], [&](Map& map, MapProp& p) {
            map.deletePropAt(p.x, p.y);
            p.removed = true;  // clearTilePosition
        });
    } else if (name == "activateAllPropsById" || name == "activateAllPropsByIdOnMap") {
        if (!need(name == "activateAllPropsById" ? 1 : 2)) return true;
        forAll(name == "activateAllPropsById" ? map_ : world_.map(a[1]), a[0], [&](Map&, MapProp& p) { props::activate(*this, p); });
    } else if (name == "deactivateAllPropsById" || name == "deactivateAllPropsByIdOnMap") {
        if (!need(name == "deactivateAllPropsById" ? 1 : 2)) return true;
        forAll(name == "deactivateAllPropsById" ? map_ : world_.map(a[1]), a[0], [&](Map&, MapProp& p) { props::deactivate(*this, p); });
    } else if (name == "toggleAllPropsById") {
        if (need(1)) forAll(map_, a[0], [&](Map&, MapProp& p) { props::toggle(*this, p); });
    } else if (name == "unlockAllPropsById") {
        if (need(1)) {
            forAll(map_, a[0], [&](Map&, MapProp& p) {
                if (p.data->lockable) props::unlock(*this, p);
            });
        }
    } else if (name == "revealPropsById") {
        if (need(1)) forAll(map_, a[0], [&](Map& map, MapProp& p) { map.revealPoint(p.x, p.y, 1); });
    } else if (name == "setPropAnimation") {
        // DataControl.setPropAnimation: a los props con ese id del mapa actual.
        if (need(2)) {
            for (MapProp* p : map_->propsById(a[0])) Map::setPropDynamicAnimation(*p, a[1], data_, assets_);
        }

    // --- El prop de la casilla objetivo ---
    } else if (name == "deleteProp") {
        map_->deletePropAt(targetX_, targetY_);
        passRound();
    } else if (name == "setProp") {
        if (!need(1)) return true;
        if (const PropData* pd = data_.prop(a[0])) map_->placeProp(pd, targetX_, targetY_, assets_);
        result = a[0];
    } else if (name == "createPropAt") {  // (propId; x; y)
        if (!need(3)) return true;
        if (const PropData* pd = data_.prop(a[0])) map_->placeProp(pd, toInt(a[1]), toInt(a[2]), assets_);
    } else if (name == "getCurrentPropModelPath") {
        if (MapProp* p = map_->propAt(targetX_, targetY_)) result = p->modelPath;
    } else if (name == "setCurrentPropModelPath") {
        if (!need(1)) return true;
        if (MapProp* p = map_->propAt(targetX_, targetY_)) {
            p->modelPath = a[0];
            p->image = a[0].empty() ? nullptr : assets_.image("images/props/" + a[0]);
            result = "Setting path " + a[0] + " for porp " + p->data->id;
        } else {
            result = "No prop found!";
        }
    } else if (name == "applyPlayerLoadout" || name == "applyLoadoutToProps" || name == "applyLoadoutToPropsOnMap") {
        // DataControl.applyLoadoutToPropsOnMap: el equipo, al inventario de la casilla de cada prop (las casillas
        // son las del mapa actual, como en el original). applyPlayerLoadout: los equipos de jugador de la clase
        // del protagonista (o de su arquetipo).
        std::vector<std::string> loadouts;
        std::string propId, mapId = map_->id();
        if (name == "applyPlayerLoadout") {
            if (!need(1)) return true;
            propId = a[0];
            const Character* main = party_.mainCharacter();
            const FeatureDef* cls = main ? main->characterClass() : nullptr;
            if (cls && cls->playerLoadout.empty() && !cls->archetype.empty()) cls = data_.classDef(cls->archetype);
            if (cls) loadouts = cls->playerLoadout;
        } else {
            if (!need(name == "applyLoadoutToProps" ? 2 : 3)) return true;
            loadouts.push_back(a[0]);
            propId = a[1];
            if (name == "applyLoadoutToPropsOnMap") mapId = a[2];
        }
        Map* source = world_.map(mapId);
        if (!source) return true;
        for (const std::string& loadout : loadouts) {
            for (MapProp* p : source->propsById(propId)) {
                if (Inventory* inv = map_->tileInventory(p->x, p->y)) itemFactory_.applyLoadout(loadout, *inv);
            }
        }

    // --- Teletransportes ---
    } else if (name == "warpToProp" || name == "warpToPropOnMap") {
        if (!need(name == "warpToProp" ? 1 : 2)) return true;
        if (name == "warpToPropOnMap") mountMap(a[1]);
        if (MapProp* p = map_->propByIdFirst(a[0])) gotoPoint(p->x, p->y);
        else logError("Did not find prop %s on map %s", a[0].c_str(), map_->id().c_str());
    } else if (name == "warpCurrentPartyToProp" || name == "warpCurrentPartyToPropOnMap") {
        // Map.warpCurrentPartyToProp: el PNJ de la casilla objetivo va junto al prop (en otro mapa, a su casilla).
        if (!need(name == "warpCurrentPartyToProp" ? 1 : 2)) return true;
        const std::string mapId = name == "warpCurrentPartyToProp" ? map_->id() : a[1];
        Party* p = map_->partyRaw(targetX_, targetY_);
        Map* target = world_.map(mapId);
        MapProp* prop = target ? target->propByIdFirst(a[0]) : nullptr;
        if (!p || p->isEmpty() || !prop) {
            logError("No target party or prop %s on map %s", a[0].c_str(), mapId.c_str());
            return true;
        }
        Character* c = p->current();
        map_->clearParty(targetX_, targetY_);
        if (target == map_) map_->placeCharacterCloseToPoint(prop->x, prop->y, c);
        else c->setTilePosition(prop->x, prop->y, mapId);
        changed(map_);
    } else if (name == "transposeToMap") {
        if (need(1)) transposeToMap(a[0]);
    } else if (name == "gotoContainerMap") {
        if (map_->meta() && !map_->meta()->containerMapId.empty()) mountMap(map_->meta()->containerMapId);
    } else if (name == "centerViewport") {
        mapView_.center(map_->partyX(), map_->partyY());  // MapTileGrid.centerViewPort
    } else if (name == "skip") {  // (dx; dy): prepareToSnapMove, moveOverland y cortina
        if (!need(2)) return true;
        mapView_.stopScroll();
        moveOverland(toInt(a[0]), toInt(a[1]));
        mapView_.setCurtain();
    } else if (name == "fixRopeDown" || name == "fixRopeUp") {
        // Una cuerda abajo (o arriba) en la casilla de al lado y la de vuelta 3 más allá; luego se espera.
        const int dir = name == "fixRopeDown" ? -1 : 1;
        const int x = map_->partyX(), y = map_->partyY();
        if (map_->isValid(x, y + dir) && map_->isValid(x, y + 4 * dir)) {
            map_->placeProp(data_.prop(dir < 0 ? "PRO_RopeGenericDown" : "PRO_RopeGenericUp"), x, y + dir, assets_);
            map_->placeProp(data_.prop(dir < 0 ? "PRO_RopeGenericUp" : "PRO_RopeGenericDown"), x, y + 4 * dir, assets_);
            wait();
        }

    // --- El grupo ---
    } else if (name == "takeDamage") {
        if (need(1) && party_.current()) party_.current()->takeDamage(Damage(toInt(a[0])));
    } else if (name == "takeDamageType") {
        if (need(2) && party_.current()) party_.current()->takeDamage(toInt(a[0]), {a[1]});
    } else if (name == "takeDamageAll" || name == "takeDamageAllSilent") {
        if (need(1)) takeDamageAll(toInt(a[0]), {}, name == "takeDamageAllSilent");
    } else if (name == "takeDamageAllType") {
        if (!need(2)) return true;
        takeDamageAll(toInt(a[0]), {a[1]}, false);
        result = a[0];
    } else if (name == "addCondition") {
        if (need(1) && party_.current()) party_.current()->addCondition(a[0]);
    } else if (name == "addConditionToAll") {
        if (need(1)) {
            for (Character* m : party_.members) m->addCondition(a[0]);
        }
    } else if (name == "hasCondition") {
        if (need(1)) result = boolText(party_.current() && party_.current()->hasCondition(a[0]));
    } else if (name == "addVitality") {
        if (need(1) && party_.current()) result = party_.current()->addVitality(toInt(a[0]));
    } else if (name == "applyLoadout") {  // DataControl.applyLoadout: un equipo al que lleva el grupo
        if (!need(1)) return true;
        if (party_.current() && party_.current()->inventory()) itemFactory_.applyLoadout(a[0], *party_.current()->inventory());
        result = "Applying loadout!";
    } else if (name == "pushOpponent") {  // DataControl.pushOpponent
        result = combat_ ? combat_->pushTarget().result : "This only works in combat!";
    } else if (name == "resetHiddenDegree") {
        if (party_.current()) party_.current()->setHiddenDegree(100);
    } else if (name == "getPartyCount") {
        result = std::to_string(party_.members.size());
    } else if (name == "getHeShe" || name == "getHimHer") {
        const bool upper = !a.empty() && !a[0].empty();
        const bool male = !party_.current() || party_.current()->isMale();
        const char* word = name == "getHeShe" ? (male ? "he" : "she") : (male ? "him" : "her");
        result = word;
        if (party_.isEmpty()) result = name == "getHeShe" ? "He" : "Him";
        else if (upper) result[0] = static_cast<char>(result[0] - 'a' + 'A');
    } else if (name == "getRandomListEntry") {
        if (need(1)) result = processScript(randomListEntry(a[0]));
    } else if (name == "lose") {
        killAll();
    } else if (name == "setBreath") {
        // Party.setBreath: Atletismo del protagonista + 8 rondas de aire.
        const Character* main = party_.mainCharacter();
        breath_ = (main ? main->currentValue("ATT_Athletics") : 0) + 8;
        result = std::to_string(breath_) + " rounds of oxygen remaining.";
    } else if (name == "updateBreath") {
        if (--breath_ <= 0) {
            breath_ = 0;
            killAll();
        }
        result = std::to_string(breath_) + " rounds of oxygen remaining.";
    } else if (name == "conditionallyAddAbilityToParty") {
        if (!need(1)) return true;
        const AbilityDef* ability = data_.ability(a[0]);
        for (Character* m : party_.members) {  // Character.conditionallyAddAbility
            if (!ability) {
                result += "\n";
            } else if (m->hasAbility(a[0])) {
                result += m->name() + " already has Ability " + ability->title + "\n";
            } else {
                m->addAbility(a[0]);
                result += m->name() + " gained Ability: " + ability->title + "\n";
            }
        }
    } else if (name == "deleteCharacterById") {
        // DataControl.deleteCharacterById: deja el grupo (lo saqueable de un reclutable se queda en el grupo).
        if (!need(1)) return true;
        Character* c = nullptr;
        for (Character* m : party_.members) {
            if (m->id() == a[0]) c = m;
        }
        if (c) {
            removeFromParty(c);
        } else {  // getSideBench().removeCharacter
            for (auto it = sideBench_.begin(); it != sideBench_.end(); ++it) {
                if ((*it)->id() == a[0]) {
                    c = *it;
                    sideBench_.erase(it);
                    break;
                }
            }
        }
        if (!c) {
            result = "Could not find character to remove: " + a[0];
            return true;
        }
        if (c->isRecruitable() && c->inventory() && party_.inventory && c->inventory() != party_.inventory.get()) {
            c->inventory()->transferAllLootableItems(*party_.inventory);
        }
        c->restoreAllFull();
        c->clearAllConditions();
        result = "Removed " + a[0];
    } else if (name == "resetTouchTrigger") {
        if (!need(1)) return true;
        const std::vector<Character*> list = charactersById(a[0]);
        for (Character* c : list) c->resetTouchTrigger();
        result = "Reset touch trigger for " + std::to_string(list.size()) + " Characters.";
    } else if (name == "isCharacterInLove") {
        // DataControl.isCharacterInLove -> Character.isInLove: rango de relación >= 10 (ningún script lo cambia).
        if (!need(1)) return true;
        bool love = false;
        for (Character* c : charactersById(a[0])) love = love || c->def().relationshipRank >= 10;
        result = boolText(love);
    } else if (name == "testHorrynOccupation") {
        result = boolText(journal_->contains("JOU_HorrynChief1Dead") && journal_->contains("JOU_HorrynChief2Dead") &&
                          journal_->contains("JOU_HorrynChief3Dead"));
    } else if (name == "getChamberlainScene") {
        if (quests_->isCompleted("QUE_StormingTheKeep")) gotoScene("ChamberlainCastleTaken", "Intro");
        else if (quests_->isCompleted("QUE_RetakingHorryn")) gotoScene("HorrynOuterRetakenChamberlain", "Return");
        else if (quests_->evaluateSuccess("QUE_Chapter1Refugees")) gotoScene("Chapter1Iben", "Intro");
        else gotoScene("Chapter1Chamberlain", "Return");

    // --- Sistemas que aún no existen (conocidos: no son errores) ---
    } else if (name == "learnRecipe") {
        if (!need(1)) return true;
        learnRecipe(a[0]);
    } else if (name == "createVehicleAtProp") {
        // DataControl.createVehicleAtProp: un barco en la casilla de cada prop con ese id del mapa actual.
        if (!need(2)) return true;
        if (const VehicleDef* v = data_.vehicle(a[0])) {
            for (MapProp* p : map_->propsById(a[1])) map_->setVehicle(p->x, p->y, v);
        }
    } else if (name == "createVehicleAt") {
        if (!need(3)) return true;
        if (const VehicleDef* v = data_.vehicle(a[2])) map_->setVehicle(toInt(a[0]), toInt(a[1]), v);
    } else if (name == "interactWithVehicle") {
        result = interactWithVehicle();
    } else if (name == "makeCamp" || name == "makeCampRough") {
        makeCamp(CampingOrder::Rough);
    } else if (name == "makeCampWithBed") {
        makeCamp(CampingOrder::Bed);
    } else if (name == "makeCampAtInn") {
        makeCamp(CampingOrder::Inn);
    } else if (name == "dig") {
        // MapTile.dig: si el prop de la casilla del grupo tiene algo enterrado (digTrigger) y no se ha cavado aún.
        MapProp* prop = map_->propAt(map_->partyX(), map_->partyY());
        if (prop && !prop->dug && !prop->data->digTrigger.empty()) {
            prop->dug = true;  // Prop.fireDigTrigger
            processScript(prop->data->digTrigger, prop);
            addPopUpOK("You use the shovel to dig in the ground a bit and you find somehing!");
        } else {
            addPopUpOK("You use the shovel to dig in the ground a bit but you don't find anything!");
        }
    } else if (name == "winGame") {
        winGame(a.empty() ? "" : a[0]);
    } else if (name == "addGameWinScreen") {
        addGameWinScreen();
    } else if (name == "finalBossSummon") {
        finalBossSummon();
    } else {
        return false;
    }
    return true;
}

}  // namespace skald
