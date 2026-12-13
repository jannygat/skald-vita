// Game (DataControl) en lo que toca a los PNJ: hablar con ellos (InteractState), atacar a uno que no es hostil
// (AttackPromptState), empezar un combate y los métodos de script que mueven, crean o borran personajes.
#include <cstdlib>

#include "core/Log.h"
#include "game/Audio.h"
#include "game/Game.h"

namespace skald {

namespace {
std::string boolText(bool value) { return value ? "True" : "False"; }
}  // namespace

// ---------------------------------------------------------------------------------------------
// Hablar con un PNJ

void Game::mountInteractParty(Party* p) {
    // DataControl.mountInteractParty: al tocarlo salta su script de contacto; si se puede hablar con él (y no hay
    // escena, combate ni tienda), se abre la conversación.
    if (!p) return;
    p->processContactTrigger();
    if (p->isInteractable() && !isSceneMounted() && !isCombatActive()) party_.mountInteractParty(p);
}

void Game::enterInteractState() {
    // new InteractState: escena con su descripción (Character.getDescription), su imagen (si tiene) y las opciones.
    Party* p = party_.interactParty();
    if (!p || p->isEmpty()) {
        party_.clearInteractParty();
        return;
    }
    state_ = State::Interact;
    const Character& c = *p->current();
    interactText_ = c.def().description.empty() ? "You meet " + c.name() + "!" : processScript(c.def().description);
    sceneNoImage_ = c.def().imagePath.empty();  // DataControl.getSceneImagePath -> Party.getCurrentImage
    gui_.setMode(Gui::Mode::Scene);
    gui_.startScene();
    if (sceneNoImage_) gui_.clearMainImage();
    setInteractGuiData();
}

void Game::setInteractGuiData() {
    Party* p = party_.interactParty();
    if (!p || p->isEmpty()) return;
    gui_.setPrimaryHeader(map_->meta() ? map_->meta()->title : map_->id());
    gui_.setSecondaryDescription(getDescription());
    if (!sceneNoImage_) gui_.setMainImage(p->current()->def().imagePath);
    if (state_ == State::AttackPrompt) {
        gui_.setNumericButtons({"Cancel", "Attack"});
        gui_.setSceneDescription("You are about to attack a non-hostile party. Are you sure?");
    } else {
        gui_.setNumericButtons({"Talk", "Trade / Steal", "Attack", "Leave"});
        gui_.setSceneDescription(interactText_);
    }
    gui_.setPrimaryHeader(p->current()->name());
    gui_.resetSelectedOption();
}

void Game::leaveInteraction() {
    party_.clearInteractParty();
    if (scene_) enterSceneState();
    else enterOverlandState();
}

void Game::updateInteractState(const InputState& input, int option) {
    Party* p = party_.interactParty();
    if (!p || p->isEmpty()) {
        leaveInteraction();
        return;
    }
    if (input.isPressed(Action::Cancel)) {  // SkaldIO.getPressedEscapeKey
        leaveInteraction();
        return;
    }
    if (state_ == State::AttackPrompt) {
        if (option == 0) {  // Cancel: a la conversación
            state_ = State::Interact;
            setInteractGuiData();
        } else if (option == 1) {  // Attack
            p->setHostile(true);
            party_.clearInteractParty();
            enterOverlandState();
            launchCombat();
        }
        return;
    }
    switch (option) {
        case 0:  // Talk
            if (p->hasTalkTrigger()) {
                p->processTalkTrigger();
                leaveInteraction();
                return;
            }
            interactText_ = p->name() + " has nothing to talk about.";
            setInteractGuiData();
            break;
        case 1:  // Trade / Steal
            if (p->willTrade()) {
                mountStoreFromCharacter();  // (y la tienda abre su pantalla: MainControl.adjustTargetState)
                return;
            } else {
                interactText_ = p->name() + " does not want to trade.";
            }
            setInteractGuiData();
            break;
        case 2:  // Attack
            if (p->canBeAttacked()) {
                state_ = State::AttackPrompt;
                gui_.startScene();
                if (sceneNoImage_) gui_.clearMainImage();
                setInteractGuiData();
            } else {
                interactText_ = p->name() + " does not want to fight.";
                setInteractGuiData();
            }
            break;
        case 3:  // Leave
            leaveInteraction();
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------------------
// Fila de acciones al explorar

void Game::hide() {
    // DataControl.hide: esconderse (o dejar de estarlo) y pasa un rato.
    if (Character* pc = party_.current()) pc->toggleHidden();
    setOverland(-1, -1);  // passRound
    setDescription("You wait a short while.\n");
}

void Game::toggleLight() {
    Character* user = party_.current();
    if (!user || !party_.inventory) return;
    const int change = party_.inventory->toggleLight(*user);
    if (change < 0) audio::playSound("FireOff1");
    else if (change > 0) audio::playSound("FireOn2");
    else if (user->isPC() && !user->currentLight()) addPopUpOK("The party does not have a lightsource to equip. Find a lantern!");
    setupCharacterVisual(*user);  // (el muñeco lleva o no el farol)
    mapView_.refresh(*map_, party_);  // currentMap.updateDrawLogic
}

void Game::overlandActionButton(int index) {
    switch (index) {
        case 0:  // atacar
            clearOverlandSpellGrid();  // clearTooltipsAndSelectorGrids
            if (map_->areOpponentsNearBy()) {
                launchCombat();
            } else {
                addVocalBark("I don't see any enemies!");
                setDescription("You can't enter combat without enemies within combat range.");
            }
            break;
        case 1: toggleOverlandSpellGrid(); break;  // setSpellSelectorGrid
        case 2:
            hide();
            clearOverlandSpellGrid();
            break;
        case 3: wait(); break;
        case 4: enterSheetState(SheetTab::Quests); break;
        case 6:  // con barco, entrar en él; si no, acampar (makeCampRough)
            if (party_.vehicle) interactWithVehicle();
            else makeCamp(CampingOrder::Rough);
            break;
        default: break;  // (5: inventario, lo atiende quien llama)
    }
}

// ---------------------------------------------------------------------------------------------
// Combate (de momento solo el arranque: la fase 5f2 trae el combate)

bool Game::shouldILaunchCombat() const {
    // DataControl.shouldILaunchCombat: con el mapa listo, si algún enemigo cercano está alerta.
    return map_ && mapView_.isMapReady() && map_->areOpponentsAlert();
}

// ---------------------------------------------------------------------------------------------
// Métodos de script de personajes

std::vector<Character*> Game::charactersById(const std::string& id) {
    // GameData.getCharactersById
    std::vector<Character*> result;
    for (auto& c : characters_) {
        if (!c->isToBeRemoved() && c->id() == id) result.push_back(c.get());
    }
    return result;
}

void Game::clearAllNPCsWhere(Map& map, const std::function<bool(Character&)>& match) {
    // Map.clearAllNPCsById / clearAllNPCsByFaction: se quedan sin posición y salen de sus casillas.
    for (auto& owned : characters_) {
        Character& c = *owned;
        if (c.isToBeRemoved() || c.isPC() || c.mapId() != map.id() || !match(c)) continue;
        const int x = c.tileX(), y = c.tileY();
        c.clearTilePosition();
        if (map.isValid(x, y)) {
            if (map.partyRaw(x, y)) map.deleteParty(x, y);
            if (map.deadParty(x, y)) map.deleteDeadParty(x, y);
        }
    }
}

void Game::spawnByPropsOnMap(const std::string& npcId, const std::string& propId, const std::string& mapId) {
    // DataControl.spawnByPropsOnMap (y Map.spawnByProps en el mapa actual).
    if (party_.contains(npcId)) return;
    Map* target = mapId == map_->id() ? map_ : world_.map(mapId);
    if (!target) return;
    bool found = false;
    for (const MapProp& prop : target->props()) {
        if (prop.removed || prop.data->id != propId) continue;
        found = true;
        Character* c = instantiateCharacter(npcId);
        if (!c) continue;
        if (target == map_) map_->placeCharacterCloseToPoint(prop.x, prop.y, c);
        else c->setTilePosition(prop.x, prop.y, mapId);
    }
    if (!found) logError("No se ha podido poner a %s junto a %s en %s", npcId.c_str(), propId.c_str(), mapId.c_str());
    if (target == map_) {
        mapView_.refresh(*map_, party_);
        map_->getAllVisibleNPCs(true);
    }
}

bool Game::callNpcMethod(const std::string& name, const std::vector<std::string>& a, bool hasArgs, std::string& result) {
    result.clear();
    auto need = [&](size_t n) {
        if (a.size() >= n && (n == 0 || hasArgs)) return true;
        logError("Script: %s necesita %u parámetros", name.c_str(), static_cast<unsigned>(n));
        return false;
    };
    if (name == "spawnByProps") {  // (propId; npcId)
        if (!need(2)) return true;
        if (!party_.contains(a[1])) spawnByPropsOnMap(a[1], a[0], map_->id());
    } else if (name == "spawnByPropsOnMap") {  // (npcId; propId; mapId)
        if (need(3)) spawnByPropsOnMap(a[0], a[1], a[2]);
    } else if (name == "clearAllNPCs") {
        // MapTileGrid.clearAllNPCs: todos los grupos (vivos y muertos) que no son del jugador.
        for (int y = 0; y < map_->height(); ++y) {
            for (int x = 0; x < map_->width(); ++x) {
                if (Party* p = map_->party(x, y); p && !p->isPC()) map_->deleteParty(x, y);
                if (Party* d = map_->deadParty(x, y); d && !d->isPC()) map_->deleteDeadParty(x, y);
            }
        }
        map_->clearNPCLists();
    } else if (name == "clearNearbyNPCs") {
        // MapTileGrid.clearNearbyNPCs: los de la vista.
        for (int index : map_->visibleTiles()) {
            const int x = index % map_->width(), y = index / map_->width();
            if (Party* p = map_->party(x, y); p && !p->isPC()) map_->deleteParty(x, y);
        }
    } else if (name == "clearAllNPCsById") {
        if (need(1)) clearAllNPCsWhere(*map_, [&](Character& c) { return c.id() == a[0]; });
    } else if (name == "clearAllNPCsByIdOnMap") {
        if (!need(2)) return true;
        if (Map* m = world_.map(a[1])) clearAllNPCsWhere(*m, [&](Character& c) { return c.id() == a[0]; });
    } else if (name == "clearAllNPCsByFaction") {
        if (need(1)) clearAllNPCsWhere(*map_, [&](Character& c) { return c.isFactionMember(a[0]); });
    } else if (name == "clearAllNPCsByFactionOnMap") {
        if (!need(2)) return true;
        if (Map* m = world_.map(a[1])) clearAllNPCsWhere(*m, [&](Character& c) { return c.isFactionMember(a[0]); });
    } else if (name == "clearCurrentParty") {
        // DataControl.clearCurrentParty: el PNJ de la casilla objetivo desaparece.
        party_.clearInteractParty();
        map_->deleteParty(targetX_, targetY_);
    } else if (name == "killCharacter") {
        if (!need(1)) return true;
        int count = 0;
        for (Character* c : charactersById(a[0])) {
            // (dropLoot: el botín de los muertos llegará con el combate)
            c->kill();
            ++count;
        }
        result = "Killed " + std::to_string(count) + " characters.";
    } else if (name == "killTarget") {
        if (Character* c = map_->characterAt(targetX_, targetY_)) c->kill();
    } else if (name == "isCharacterAlive" || name == "isCharacterDead") {
        if (!need(1)) return true;
        // DataControl.isCharacterDead: muerto si no existe o si alguno con ese id está muerto.
        const std::vector<Character*> list = charactersById(a[0]);
        bool dead = list.empty();
        for (Character* c : list) dead = dead || c->isDead();
        result = boolText(name == "isCharacterDead" ? dead : !dead);
    } else if (name == "isCharacterNearby") {
        if (need(1)) result = boolText(map_->isCharacterNearby(a[0]));
    } else if (name == "isFactionHostile") {
        if (!need(1)) return true;
        FactionState* f = factionState(a[0]);
        result = boolText(f && f->hostile);
    } else if (name == "makeFactionHostile") {
        if (!need(1)) return true;
        if (FactionState* f = factionState(a[0])) makeFactionHostile(*f);
        // (removeHostilePartyMembers: con los compañeros que se vuelven contra el grupo)
    } else if (name == "makeAllHostile") {
        // Map.makeNearbyNPCsHostile: los de la vista se ponen alerta y hostiles.
        for (int index : map_->visibleTiles()) {
            if (Party* p = map_->party(index % map_->width(), index / map_->width()); p && !p->isPC()) {
                p->setAlert();
                p->setHostile(true);
            }
        }
    } else if (name == "makeNPCHostile" || name == "makeCharacterHostileById") {
        if (!need(1)) return true;
        for (Character* c : charactersById(a[0])) c->setHostile(true);
    } else if (name == "alertNearbyEnemies" || name == "alertNearbyAll") {
        map_->alertNearbyEnemies();
        if (name == "alertNearbyAll") {
            for (Party* p : map_->nearByFriendlies()) p->setAlert();
        }
    } else if (name == "alertNearbyFriendlies") {
        for (Party* p : map_->nearByFriendlies()) p->setAlert();
    } else if (name == "clearCharacterAlert") {
        if (!need(1)) return true;
        for (Character* c : charactersById(a[0])) c->clearAlert();
    } else if (name == "revealNearbyNPCs") {
        map_->revealNearbyNPCs();
        mapView_.refresh(*map_, party_);
    } else if (name == "setNPCMoveMode") {
        if (!need(2)) return true;
        int count = 0;
        for (Character* c : charactersById(a[0])) {
            if (c->mapId() == map_->id() && c->setMoveMode(a[1])) ++count;
        }
        result = "Set move mode " + a[1] + " for " + std::to_string(count) + " NPCs";
    } else if (name == "facePlayerAll") {
        // Map.facePointAll: los de la vista miran hacia el grupo.
        Character* pc = party_.current();
        for (int index : map_->visibleTiles()) {
            if (Party* p = map_->party(index % map_->width(), index / map_->width()); p && !p->isPC() && pc) p->turnToPoint(pc->tileX());
        }
    } else if (name == "setCharacterAnimation") {
        if (!need(2)) return true;
        for (Character* c : charactersById(a[0])) c->setDynamicAnimation(a[1]);
    } else if (name == "setPCAnimation") {
        if (!need(1)) return true;
        if (Character* main = party_.mainCharacter()) main->setDynamicAnimation(a[0]);
    } else if (name == "clearPCAnimation") {
        if (Character* main = party_.mainCharacter()) main->animations().clearDynamic();
    } else if (name == "addConditionToAllById") {  // (conditionId; npcId)
        if (!need(2)) return true;
        int count = 0;
        for (Character* c : charactersById(a[1])) {
            if (c->mapId() != map_->id()) continue;
            c->addCondition(a[0]);
            ++count;
        }
        result = "Added condition to " + std::to_string(count) + " characters.";
    } else if (name == "moveNPCToProp") {  // (propId; npcId)
        if (!need(2)) return true;
        Character* c = instantiateCharacter(a[1]);
        const MapProp* prop = nullptr;
        for (const MapProp& p : map_->props()) {
            if (!p.removed && p.data->id == a[0]) {
                prop = &p;
                break;
            }
        }
        if (!c || !prop) {
            logError("No existe el personaje %s o el prop %s", a[1].c_str(), a[0].c_str());
            return true;
        }
        if (c->mapId() == map_->id() && map_->partyRaw(c->tileX(), c->tileY())) map_->clearParty(c->tileX(), c->tileY());
        map_->placeCharacterCloseToPoint(prop->x, prop->y, c);
        mapView_.refresh(*map_, party_);
        map_->getAllVisibleNPCs(true);
    } else if (name == "launchCombat") {
        launchCombat();
    } else if (name == "isCombatActive") {
        result = boolText(isCombatActive());
    } else if (callEventMethod(name, a, hasArgs, result)) {
        return true;
    } else if (name == "mountStoreFromCharacter") {
        mountStoreFromCharacter();
        result = "Trying to mount store";
    } else if (callWorldMethod(name, a, hasArgs, result)) {
        return true;
    } else {
        return false;
    }
    return true;
}

void Game::offerMercenary(Character& mercenary) {
    // PopUpHireMerc: "Hire" (si alcanza el dinero, se paga y se crea) o "Cancel".
    const int price = mercenary.mercenaryPrice();
    Character* m = &mercenary;
    addPopUp(std::make_unique<PopUpYesNo>(
        assets_, data_,
        "Do you wish to hire this mercenary for " + std::to_string(price) +
            " gold?\n\nA mercenary is a blank character that you get to create from scratch and add to your party.",
        [this, m, price](bool hire) {
            if (hire && (!party_.inventory || party_.inventory->money() < price)) {
                hire = false;
                addPopUpOK("You can\u2019t afford to hire this mercenary at the moment.");
            }
            if (!hire) return;
            party_.inventory->addMoney(-price);
            editCharacterAsMerc(*m);
        },
        std::vector<std::string>{"Hire", "Cancel"}));
}

void Game::editCharacterAsMerc(Character& mercenary) {
    // CharacterCreatorUseCaseMercenary: se queda sin datos y pasa a ser un PJ mientras se crea.
    mercenary.clearAllCharacterData();
    mercenary.setPC(true);
    creationCharacter_ = &mercenary;
    creationMercenary_ = true;
}

}  // namespace skald
