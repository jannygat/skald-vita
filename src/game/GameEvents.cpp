// Sucesos (MasterEventManager / DynamicEventControl / BaseEventControl del original): scripts o escenas que saltan
// al dar un paso cuando están activos y se cumplen sus condiciones. Los "esenciales" se miran en cada paso; los
// opcionales, cada 10-19 pasos (EventTimer). Si no salta ninguno en el mapa del mundo, un encuentro aleatorio
// (GameEncounters.cpp).
#include "core/Log.h"
#include "game/Game.h"

namespace skald {

namespace {
std::string boolText(bool value) { return value ? "True" : "False"; }
}  // namespace

void Game::resetEvents() {
    // MasterEventManager(): primero los encuentros (EncounterControl) y luego los sucesos (DynamicEventControl).
    resetEncounters();
    events_.clear();
    for (const EventDef& e : data_.events()) {
        EventState s;
        s.def = &e;
        s.active = e.active;
        events_.push_back(s);
    }
    eventCounter_ = random_.range(10, 20);  // EventTimer(10): Random.Range(max, max * 2)
}

Game::EventState* Game::findEvent(const std::string& id) {
    for (EventState& e : events_) {
        if (!e.deleted && e.def->id == id) return &e;
    }
    return nullptr;
}

bool Game::testEventCondition(const EventDef& e) {
    // BaseEvent.testCondition
    const DifficultyDef* difficulty = this->difficulty();
    if (difficulty && difficulty->ignoreTrashMobs && e.trashMob) return false;
    const bool onWater = map_->isWater(map_->partyX(), map_->partyY());
    if (e.seaEvent != onWater) return false;
    if (e.overlandEvent && !(map_->meta() && map_->meta()->overland)) return false;
    const int level = mainCharacterLevel();
    if (level < e.minLevel || level > e.maxLevel) return false;
    if (!e.condition.empty() && processScript(e.condition).find("False") != std::string::npos) return false;
    for (const std::string& id : e.requiredCharacters) {
        if (!party_.contains(id)) return false;
    }
    if (!e.requiredMaps.empty()) {
        bool found = false;
        for (const std::string& id : e.requiredMaps) found = found || id == map_->id();
        if (!found) return false;
    }
    if (!e.requiredTiles.empty()) {
        // MapTile.getId: el de la casilla de información de su terreno.
        const MapCell& cell = map_->cell(map_->partyX(), map_->partyY());
        const std::string tileId = cell.idTile ? cell.idTile->id : std::string();
        bool found = false;
        for (const std::string& id : e.requiredTiles) found = found || id == tileId;
        if (!found) return false;
    }
    return true;
}

std::string Game::triggerEvent() {
    // DataControl.triggerEvent -> DynamicEventControl.triggerEvent
    if (map_->meta() && !map_->meta()->dynamicEnc) return map_->id() + " does not allow dynamic events!";
    auto pick = [&](bool essential) -> EventState* {
        // SkaldEventContainer.getEvent: uno de los listos, al azar según su peso.
        std::vector<EventState*> ready;
        int total = 0;
        for (EventState& e : events_) {
            if (e.deleted || e.def->essential != essential || !e.active || !testEventCondition(*e.def)) continue;
            ready.push_back(&e);
            total += e.def->weight;
        }
        if (ready.empty()) return nullptr;
        if (ready.size() == 1) return ready[0];
        const int roll = random_.range(0, total);
        int sum = 0;
        for (EventState* e : ready) {
            sum += e->def->weight;
            if (sum > roll) return e;
        }
        return nullptr;
    };
    EventState* e = pick(true);
    if (!e) {
        // EventTimer.testCounter: los opcionales solo de vez en cuando.
        if (eventCounter_ > 0) {
            --eventCounter_;
        } else {
            eventCounter_ = random_.range(10, 20);
            e = pick(false);
        }
    }
    if (e) return executeEvent(*e);
    if (map_->meta() && map_->meta()->overland) return launchEncounter();
    return "No event triggered.";
}

std::string Game::executeEvent(EventState& e) {
    // DataControl.executeEvent
    const EventDef& d = *e.def;
    // BaseEvent.getName (lo que el original usa como título de la escena)
    const std::string title = d.id + (e.active ? " - Active - " : " - Inactive - ") + std::to_string(d.weight) + " - " +
                              boolText(testEventCondition(d));
    if (!d.description.empty()) {
        if (!d.imagePath.empty()) {
            SceneNode node;
            node.name = title;
            node.description = processScript(d.description);
            node.imagePath = d.imagePath;
            SceneNode::Exit exit;
            exit.option = "Continue";
            exit.target = "{clearScene}";
            exit.exitTrigger = d.trigger;
            node.exits.push_back(exit);
            setScene(std::move(node));
        } else {
            mountSimpleScene(title, d.description);
        }
    } else {
        processScript(d.trigger);
    }
    logInfo("Suceso: %s", d.id.c_str());
    if (!d.repeatable) e.deleted = true;  // deleteEvent
    return "Triggered event: " + d.id;
}

bool Game::callEventMethod(const std::string& name, const std::vector<std::string>& a, bool hasArgs, std::string& result) {
    result.clear();
    const bool argOk = !a.empty() && hasArgs;
    if (name == "activateEvent") {
        if (argOk) {
            if (EventState* e = findEvent(a[0])) e->active = true;
            result = "Event activated: " + a[0];
        }
    } else if (name == "deactivateEvent") {
        if (argOk) {
            if (EventState* e = findEvent(a[0])) e->active = false;
            result = "Event deactivated: " + a[0];
        }
    } else if (name == "deleteEvent") {
        if (argOk) {
            if (EventState* e = findEvent(a[0])) e->deleted = true;
            result = "Deleted event: " + a[0];
        }
    } else if (name == "triggerEventDirect") {
        if (!argOk) return true;
        EventState* e = findEvent(a[0]);
        if (!e) result = "No event triggered!";
        else if (testEventCondition(*e->def)) result = executeEvent(*e);
        else result = "Event condition not met for: " + e->def->id;
    } else if (name == "triggerEvent") {
        result = triggerEvent();
    } else if (name == "activateEncounter") {  // MasterEventManager.activateEncounter
        if (argOk) {
            if (EncounterState* e = findEncounter(a[0])) e->active = true;
            result = "Event activated: " + a[0];
        }
    } else if (name == "launchEncounter") {
        result = launchEncounter();
    } else {
        return false;
    }
    return true;
}

}  // namespace skald
