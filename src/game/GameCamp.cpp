// Campamento y descanso: DataControl.makeCamp* / restFull / restPartial y CampActivityContainer (las actividades
// que hace cada personaje mientras el grupo descansa).

#include <algorithm>

#include "core/Log.h"
#include "game/Audio.h"
#include "game/Descriptions.h"
#include "game/Game.h"
#include "game/TextTools.h"

namespace skald {

namespace {

// CampActivityContainer.getActivityList: Train, Forage, Fletch y Entertain, en ese orden.
struct CampActivityDef {
    const char* name;
    const char* attribute;
    int difficulty;
    const char* description;
};
const CampActivityDef kActivities[] = {
    {"Train", "ATT_Lore", 10, "The character attempts to instruct the party using their Lore skill. Success gives a small XP reward."},
    {"Forage", "ATT_Survival", 10,
     "The character has a chance to find some extra food depending on their Survival skill. The food found cannot be consumed until the "
     "next rest period."},
    {"Fletch", "ATT_Crafting", 10, "The character has a chance to create a small number of Hunting Arrows depending on their Crafting skill."},
    {"Entertain", "ATT_Diplomacy", 12,
     "The character tries to lift their comrades' spirits using their Diplomacy skill.\n\nSuccess adds the Motivated Condition to all "
     "party-members."},
};
constexpr int kActivityCount = 4;

const CampActivityDef& activity(int index) { return kActivities[index >= 0 && index < kActivityCount ? index : 0]; }

}  // namespace

std::vector<std::string> Game::campActivityNames() {
    std::vector<std::string> names;
    for (const CampActivityDef& a : kActivities) names.push_back(a.name);
    return names;
}

std::string Game::campActivityDescription(int index, const Character& c) const {
    // getCampActivityDescription: "ACTIVITY: X" + su texto + la tirada que hará.
    const CampActivityDef& a = activity(index);
    return std::string("ACTIVITY: ") + a.name + "\n\n" + a.description + "\n\n" + c.name() + " must roll" + tags::kCyan + " 2d6 + " +
           std::to_string(c.currentValue(a.attribute)) + " " + describe::attributeName(data_, a.attribute) + "</color> versus " +
           tags::kWhite + std::to_string(a.difficulty) + "</color> Difficulty.";
}

ActionResult Game::performCampActivity(Character& c) {
    // CampActivity.performActivity: SkaldTestRandomVsStatic(c, atributo, dificultad) (con 1 repetición).
    const CampActivityDef& a = activity(c.preferredCampActivity());
    const AttributeTest test = testRandom(describe::attributeName(data_, a.attribute), c.currentValue(a.attribute), a.difficulty, 1, random_);
    std::string text;
    const std::string name = c.name();
    if (std::string(a.name) == "Train") {
        if (test.success) {
            const int xp = c.level() * 2 + test.degree * 4;
            for (Character* m : party_.members) m->addXp(xp);  // getMainParty().addXp
            text = name + " successfully instructed their companions giving them " + tags::kCyan + std::to_string(xp) + "</color> XP!";
        } else {
            text = name + " failed to instruct their companions.";
        }
    } else if (std::string(a.name) == "Forage" || std::string(a.name) == "Fletch") {
        const bool forage = std::string(a.name) == "Forage";
        if (test.success) {
            int n = forage ? test.degree / 4 : test.degree / 2;
            if (n == 0) n = 1;
            text = name + (forage ? " found " : " fletched ") + tags::kCyan + std::to_string(n) + "</color> " +
                   (forage ? (n > 1 ? "rations" : "ration") : (n > 1 ? "arrows" : "arrow")) + "!";
            if (auto item = itemFactory_.instantiate(forage ? "ITE_FoodRation" : "ITE_ArrowHunting"); item && c.inventory()) {
                item->setCount(n);
                c.inventory()->addItem(std::move(item));
            }
        } else {
            text = name + (forage ? " failed to find any food." : " failed to fletch arrows.");
        }
    } else {
        if (test.success) {
            text = name + " successfully entertained their companions!";
            for (Character* m : party_.members) m->addCondition("CON_Motivated");  // addConditionToAll
        } else {
            text = name + " failed to entertain their companions.";
        }
    }
    return {true, test.success, text};
}

bool Game::makeCamp(CampingOrder order) {
    // DataControl.makeCampAtInn / makeCampWithBed / makeCampRough: ¿se puede aquí?, autoguardado y el campamento.
    const MapMeta* meta = map_ ? map_->meta() : nullptr;
    const bool canCamp = !meta || meta->canRestHere;
    const bool canBed = !meta || meta->canRestInBedHere;
    if (order == CampingOrder::Bed && !canBed) {
        addPopUpOK("You cannot rest anywhere in this area. You must look for a suitable camp-site elsewhere.");
        return false;
    }
    if (order == CampingOrder::Rough) {
        if (!canCamp && !canBed) {
            addPopUpOK("You cannot rest anywhere in this area. You must look for a suitable camp-site elsewhere.");
            return false;
        }
        if (!canCamp) {
            addPopUpOK("You cannot make camp in this area. However, you can sleep in a bed if you can find one!");
            return false;
        }
    }
    if (settings().gameplay.autoSaveOnRest) saveGame("Auto_Save");  // GlobalSettings: "Rest Auto Save"
    campingOrder_ = order;
    return true;
}

void Game::makeCampAtInn() { makeCamp(CampingOrder::Inn); }

void Game::makeCampWithBed() { makeCamp(CampingOrder::Bed); }

int Game::foodRequirement() const {
    // Party.getFoodRequiement: 10 por personaje (0 con la comida desactivada en la dificultad, o en una posada).
    if (campingOrder_ == CampingOrder::Inn) return 0;
    const DifficultyDef* d = difficulty();
    if (d && d->ignoreFood) return 0;
    return 10 * static_cast<int>(party_.members.size());
}

std::vector<std::string> Game::beginRest(Inventory& cookingPot) {
    // CampActivityState.beginRest: se come lo que haya en la olla; si comieron al menos la mitad, cada uno hace su
    // actividad (salvo los malheridos); luego 8 horas de descanso: completo si comieron todo, parcial si no.
    std::vector<std::string> summary;
    const int required = foodRequirement();
    int food = 0;
    for (const auto& item : cookingPot.items()) {  // Inventory.getFoodCount
        if (item->isType(ItemType::Food)) food += (item->def() ? item->def()->foodValue : 1) * item->count();  // getFoodValue
    }
    float fed = 0.0f;
    if (required == 0) fed = 1.0f;
    else if (food > 0) fed = static_cast<float>(food) / static_cast<float>(required);
    cookingPot.deleteAllItems();
    summary.push_back("Camp activities begin.");
    std::vector<Character*> live;
    for (Character* m : party_.members) {
        if (!m->isDead()) live.push_back(m);
    }
    for (Character* m : live) m->removeCondition("CON_Motivated");
    for (Character* m : live) {
        if (m->isBloodied()) summary.push_back(m->name() + " is too heavily wounded to work.");
        else if (fed >= 0.5f) summary.push_back(performCampActivity(*m).result);
        else summary.push_back(m->name() + " is too hungry to work.");
    }
    summary.push_back("Z");
    summary.push_back("Z z");
    summary.push_back("Z z Z");
    if (fed >= 1.0f) {
        summary.push_back("The party was well-fed and rested 8 hours, recovering fully.");
        summary.push_back("The party was well-fed and rested 8 hours, recovering fully.");
        for (Character* m : party_.members) m->restoreAllFull();  // restFull -> healFullAll
    } else {
        summary.push_back("The party rested 8 hours and recovered partially.");
        summary.push_back("The party rested 8 hours and recovered partially.");
        for (Character* m : party_.members) m->restoreAllPartially(fed);  // restPartial -> healPartialAll
    }
    // DataControl.restUpkeep
    calendar_.addHours(8);
    wait();
    setOverland(-1, -1);
    setDescription("You rest for 8 hours.");
    mapView_.setCurtain();
    updatePortraits();
    return summary;
}

std::string Game::campingDescription() const {
    // CampingOrder.getDescription
    switch (campingOrder_) {
        case CampingOrder::Inn: return "A Comfortable Room";
        case CampingOrder::Bed: return "A Comfortable Camp";
        default: return "A Rough Camp";
    }
}

std::string Game::campingImage() const {
    // CampingOrder.getRestingPopUpImagePath
    switch (campingOrder_) {
        case CampingOrder::Inn: return "CampInn";
        case CampingOrder::Bed: return "CampBed";
        default: return "Campfire1";
    }
}

void Game::sendCharacterToBench(Character* c) {
    // DataControl.sendCharacterToBench: ni el protagonista ni el último del grupo.
    if (!c || !party_.contains(c->id())) return;
    if (c->isMainCharacter()) {
        addPopUpOK("The main character can never be removed from the Main Party.");
        return;
    }
    if (party_.members.size() == 1) {
        addPopUpOK("There must always be at least 1 character remaining in the Main Party.");
        return;
    }
    if (Character* removed = removeFromParty(c)) sideBench_.push_back(removed);  // SideBench.add
    updatePortraits();
}

void Game::getCharacterFromBench(Character* c) {
    // DataControl.getCharacterFromBench: si cabe, vuelve al grupo (recruit sin subirle de nivel).
    if (!party_.canFitMoreMembers()) {
        addPopUpOK("There cannot be more than 6 characters in the active party.\n\nThis character is sent to the camp.");
        return;
    }
    auto it = std::find(sideBench_.begin(), sideBench_.end(), c);
    if (it == sideBench_.end()) return;
    sideBench_.erase(it);
    recruit(c, false);
    updatePortraits();
}

bool Game::isOnSideBench(const std::string& id) const {
    for (const Character* c : sideBench_) {
        if (c->id() == id) return true;
    }
    return false;
}

}  // namespace skald
