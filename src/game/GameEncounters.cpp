// Encuentros aleatorios (EncounterControl + RandomEncounterState): al andar por el mapa del mundo, en las casillas
// con probabilidad de encuentro, salta uno de los activos que cumpla sus condiciones (los opcionales, cada 11-21
// de esas veces). Se muestra como una escena con su imagen y su texto: Attack / Flee / Sneak Away / Parlay si los
// enemigos son hostiles (Approach / Avoid si no); atacar monta el mapa de combate de la casilla con los enemigos
// alrededor y empieza el combate. Huir, escabullirse o parlamentar es una prueba (Atletismo, Sigilo o Diplomacia)
// contra lo mejor de los enemigos + 4; si falla, combate.

#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Game.h"
#include "game/Descriptions.h"
#include "game/PopUps.h"

namespace skald {

void Game::resetEncounters() {
    // EncounterControl(): todos los de los datos con su "active"; EventTimer(11).
    encounters_.clear();
    for (const EncounterDef& e : data_.encounters()) {
        EncounterState s;
        s.def = &e;
        s.active = e.event.active;
        encounters_.push_back(s);
    }
    encounterCounter_ = random_.range(11, 22);
    randomEncounter_ = nullptr;
    encounterScene_.reset();
}

Game::EncounterState* Game::findEncounter(const std::string& id) {
    for (EncounterState& e : encounters_) {
        if (e.def->event.id == id) return &e;
    }
    return nullptr;
}

void Game::partiallyResetEventCounters() {
    // MasterEventManager.partiallyResetCounters (DataControl.mountMapDirect): EventTimer.partialReset de cada uno.
    auto partial = [this](int& counter, int max) {
        const int n = random_.range(1, max);
        if (n > counter) counter = n;
    };
    partial(encounterCounter_, 11);
    partial(eventCounter_, 10);
}

std::string Game::launchEncounter() {
    // DataControl.launchEncounter -> EncounterControl.triggerEncounter: primero la probabilidad de la casilla
    // (MapTile.testRandomEncounter), luego los esenciales y, si toca el contador, los opcionales.
    const MapCell& cell = map_->cell(map_->partyX(), map_->partyY());
    const int chance = cell.encounterChance;
    if (!(random_.range(0, 100) < chance)) return "No encounter found!";
    auto pick = [&](bool essential) -> EncounterState* {
        // SkaldEventContainer.getEvent
        std::vector<EncounterState*> ready;
        int total = 0;
        for (EncounterState& e : encounters_) {
            if (e.deleted || e.def->event.essential != essential || !e.active || !testEventCondition(e.def->event)) continue;
            ready.push_back(&e);
            total += e.def->event.weight;
        }
        if (ready.empty()) return nullptr;
        const int roll = random_.range(0, total);
        if (ready.size() == 1) return ready[0];
        int sum = 0;
        for (EncounterState* e : ready) {
            sum += e->def->event.weight;
            if (sum > roll) return e;
        }
        return nullptr;
    };
    EncounterState* e = pick(true);
    if (!e) {
        if (encounterCounter_ > 0) {  // EventTimer.testCounter
            --encounterCounter_;
        } else {
            encounterCounter_ = random_.range(11, 22);
            e = pick(false);
        }
    }
    if (!e) return "No encounter found!";
    randomEncounter_ = e->def;
    logInfo("Encuentro: %s", e->def->event.id.c_str());
    return "Mounted encounter: " + e->def->event.id;
}

void Game::enterRandomEncounter() {
    // RandomEncounterState(): los enemigos según el poder del grupo (Encounter.getListOfOpponents) y su escena.
    const EncounterDef& e = *randomEncounter_;
    randomEncounter_ = nullptr;
    auto scene = std::make_unique<EncounterScene>();
    scene->def = &e;
    int partyPower = 0;
    for (const Character* c : party_.members) partyPower += c->powerLevel();
    // calculatePowerlevel: el del grupo por un factor al azar entre minFactor y maxFactor.
    const int target = static_cast<int>(std::floor(static_cast<float>(partyPower) * random_.rangeFloat(e.minFactor, e.maxFactor)));
    if (!e.enemiesList.empty()) {
        int power = 0, failures = 0;
        auto add = [&](const std::string& id) {
            Character* c = instantiateCharacter(id);
            if (!c) return false;
            c->levelScale();
            scene->npcs.push_back(c);
            power += c->powerLevel();
            return true;
        };
        for (const std::string& id : e.setEnemiesList) add(id);
        while (power < target && failures < 20 && static_cast<int>(scene->npcs.size()) <= e.maxCreatureNumber) {
            if (!add(e.enemiesList[static_cast<size_t>(random_.range(0, static_cast<int>(e.enemiesList.size())))])) ++failures;
        }
    }
    scene->text = e.event.description;
    encounterScene_ = std::move(scene);
    refreshEncounterScene();
}

bool Game::encounterHostile() const {
    // Party.isHostile: el primero del grupo de enemigos.
    return encounterScene_ && !encounterScene_->npcs.empty() && encounterScene_->npcs.front()->isHostile();
}

void Game::refreshEncounterScene() {
    // RandomEncounterState.setGUIData: el título del encuentro, su texto y las opciones según el momento.
    const EncounterScene& s = *encounterScene_;
    SceneNode node;
    node.id = "randomEncounter";
    node.name = s.def->event.title;  // getNameSimple
    node.description = s.text;
    node.imagePath = s.def->event.imagePath;
    node.noImage = s.def->event.imagePath.empty();  // setNoImage: se ve el mapa
    std::vector<std::string> options;
    if (s.terminate) options = {"Continue"};
    else if (encounterHostile()) options = {"Attack", "Flee", "Sneak Away", "Parlay"};
    else options = {"Approach", "Avoid"};
    for (size_t i = 0; i < options.size(); ++i) {
        SceneNode::Exit exit;
        exit.option = options[i];
        exit.exitTrigger = "{encounterOption|" + std::to_string(i) + "}";
        node.exits.push_back(exit);
    }
    setScene(std::move(node));
}

void Game::encounterOption(int index) {
    // RandomEncounterState.update
    if (!encounterScene_) return;
    EncounterScene& s = *encounterScene_;
    if (s.terminate) {
        if (index == 0) endEncounter();  // leave
        return;
    }
    if (encounterHostile()) {
        if (index == 0) mountEncounter();
        else if (index == 1) encounterTest(s.def->flee, "You cannot flee from this foe.", "You attempt to flee your opponents.",
                                           "You manage to flee your opponents!", "You fail to flee. Combat erupts!", "ATT_Athletics",
                                           "ATT_Athletics");
        else if (index == 2) encounterTest(s.def->stealth, "You cannot sneak away from this foe.", "You attempt to evade your opponents.",
                                           "You managed to sneak away from your opponents!",
                                           "You failed to sneak away from your opponents. Combat erupts!", "ATT_Awareness", "ATT_Stealth");
        else if (index == 3) encounterTest(s.def->diplomacy, "You cannot parlay with this foe.", "You attempt to parlay with your opponents.",
                                           "You successfully parlay your way out of trouble!",
                                           "You fail to resolve the situation peacefully. Combat erupts!", "ATT_Will", "ATT_Diplomacy");
    } else if (index == 0) {
        mountEncounter();
    } else if (index == 1) {
        encounterSuccess("You avoid the encounter...");
    }
    if (encounterScene_ && !combat_) refreshEncounterScene();
}

void Game::encounterTest(bool legal, const char* notLegal, const char* description, const char* success, const char* failure,
                         const char* opponentAttribute, const char* attribute) {
    // RandomEncounterState.flee / stealth / diplomacy -> PopUpRandomEncounterTest: el que lleva el grupo contra lo
    // mejor de los enemigos (estático: + 7) + 4.
    if (!legal) {
        addPopUpOK(notLegal);
        return;
    }
    Character* pc = party_.current();
    if (!pc || !encounterScene_) return;
    int best = 0;
    for (const Character* c : encounterScene_->npcs) best = std::max(best, c->currentValue(opponentAttribute) + 7);
    PopUpSceneTestRandom::Options options;
    options.description = description;
    options.buttons = {"Continue"};
    TestSubject subject{pc->name(), pc->currentValue(attribute)};
    const std::string successText = success, failureText = failure;
    addPopUp(std::make_unique<PopUpSceneTestRandom>(
        assets_, data_, subject, describe::attributeName(data_, attribute), best + 4, pc->isPC() ? playerAttributeRerolls() : 0, random_,
        [this, successText, failureText](bool ok) {
            if (!encounterScene_) return;
            if (ok) {
                encounterSuccess(successText);
            } else {  // setFailure: el combate
                mountEncounter();
                if (encounterScene_) encounterScene_->text = failureText;
            }
            if (encounterScene_ && !combat_) refreshEncounterScene();
        },
        std::move(options)));
}

void Game::encounterSuccess(const std::string& text) {
    // RandomEncounterState.setSuccess
    encounterScene_->text = text;
    encounterScene_->terminate = true;
}

void Game::mountEncounter() {
    // RandomEncounterState.mountEncounter: el mapa del encuentro (o uno de los de la casilla), el grupo a (5, 3), el
    // prop con su equipo, los enemigos alerta alrededor de (3-8, 5-7) y, si son hostiles, el combate.
    EncounterScene& s = *encounterScene_;
    const EncounterDef& e = *s.def;
    std::string mapId;
    if (!e.maps.empty()) {
        mapId = e.maps[static_cast<size_t>(random_.range(0, static_cast<int>(e.maps.size())))];
    } else {
        const MapCell& cell = map_->cell(map_->partyX(), map_->partyY());
        if (const std::vector<std::string>* maps = cell.encounterMaps) {  // MapTile.getEncounterMap
            mapId = (*maps)[static_cast<size_t>(random_.range(0, static_cast<int>(maps->size())))];
        }
    }
    if (mapId.empty() || !mountMap(mapId, true)) return;
    setOverland(5, 3);
    // Encounter.getProp: con la probabilidad del encuentro, uno de sus props (y, si es un contenedor, un equipo).
    if (!e.props.empty() && !(random_.range(0, 100) > e.propChance)) {
        const PropData* pd = data_.prop(e.props[static_cast<size_t>(random_.range(0, static_cast<int>(e.props.size())))]);
        const int x = random_.range(4, 7), y = random_.range(8, 10);
        if (pd && map_->isValid(x, y)) {
            map_->placeProp(pd, x, y, assets_);
            const std::string loadout =
                e.loadouts.empty() ? "" : e.loadouts[static_cast<size_t>(random_.range(0, static_cast<int>(e.loadouts.size())))];
            if (!loadout.empty() && pd->container) {
                if (Inventory* inv = map_->tileInventory(x, y)) itemFactory_.applyLoadout(loadout, *inv);
            }
        }
    }
    for (Character* c : s.npcs) {
        if (c->isDead()) continue;
        c->setAlert();
        const int x = random_.range(3, 9), y = random_.range(5, 8);
        map_->placeCharacterCloseToPoint(x, y, c);
    }
    s.placed = true;
    const bool hostile = encounterHostile();
    if (hostile) {
        passRound();
        launchCombat();
        s.text = "You attack your foes!";
    }
    refreshMap();  // Map.updateDrawLogic
    processScript(e.event.trigger);
    s.terminate = true;
    if (combat_) {
        // MainControl.adjustTargetState: con el combate en marcha, se deja la escena del encuentro.
        encounterScene_.reset();
        scene_.reset();
    }
}

void Game::endEncounter() {
    // RandomEncounterState.leave: a explorar. Los enemigos que no llegaron a ponerse en un mapa dejan de existir.
    if (encounterScene_ && !encounterScene_->placed) {
        for (Character* c : encounterScene_->npcs) c->setToBeRemoved();
    }
    encounterScene_.reset();
    scene_.reset();
}

void Game::deleteMapInstancesOnLeave() {
    // Map.clearMapUpkeep con deleteAllOnLeave (MapTileGrid.clearInstancesAndDelete): los PNJ, los props y los
    // objetos del mapa dejan de existir.
    if (!map_ || !map_->meta() || !map_->meta()->deleteAllOnLeave) return;
    for (auto& owned : characters_) {
        if (!owned->isPC() && owned->mapId() == map_->id() && !party_.contains(owned->id())) owned->setToBeRemoved();
    }
    map_->deleteAllInstances();
}

}  // namespace skald
