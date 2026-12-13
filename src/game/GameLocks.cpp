// Cerraduras y trampas de los props (PropLockable / PropActivatable): forzar o abrir con ganzúas (PopUpLock), la
// trampa que salta al abrir y la facción que se enfada si ve a alguien abrir lo suyo.

#include "game/Audio.h"
#include "game/Descriptions.h"
#include "game/Game.h"
#include "game/Props.h"
#include "game/TextTools.h"

namespace skald {

namespace {
constexpr int kLockMaxHP = 5;  // Prop.getMaxHP

AttributeTest autoFail(const std::string& text) {
    AttributeTest t;  // SkaldTestAutoFail: no tira dados
    t.success = false;
    t.text = text;
    return t;
}
}  // namespace

void Game::triggerTrap(MapProp& prop) {
    // PropActivatable.triggerTrap: takeDamage("5") al que lleva el grupo, shakeScreen("30") y la trampa desaparece.
    if (Character* pc = party_.current()) pc->takeDamage(Damage(5));
    mapView_.setScreenShake(30);
    prop.trap.clear();
}

void Game::makeFactionHostileIfSpotted(const std::string& factionId) {
    // DataControl.makeFactionHostileIfSpotted: si algún amigo cercano, alerta, es de esa facción.
    if (!map_) return;
    for (Party* p : map_->nearByFriendlies()) {
        Character* c = p ? p->current() : nullptr;
        if (c && c->isAlert() && c->isFactionMember(factionId)) {
            if (FactionState* f = factionState(factionId)) makeFactionHostile(*f);
            return;
        }
    }
}

void Game::addPopUpLock(MapProp& prop) {
    MapProp* p = &prop;  // (los props de un mapa van en una deque: la dirección no cambia)
    PopUpLock::Hooks hooks;
    hooks.description = [p] {  // PropLockable.getDescription
        return p->data->description + " (" + tags::kWhite + std::to_string(p->hitPoints) + " HP</color>)";
    };
    hooks.lockDescription = [this, p] {  // PropLockable.getLockDescription
        Character* pc = party_.current();
        const int thievery = pc ? pc->currentValue("ATT_Thievery") : 0;
        const int athletics = pc ? pc->currentValue("ATT_Athletics") : 0;
        std::string text = p->data->pickable ? std::string(tags::kAttributeName) + "PICK</color>: Thievery " + tags::kWhite +
                                                   std::to_string(thievery) + "</color> vs Difficulty " + tags::kWhite +
                                                   std::to_string(p->data->pickDifficulty) + "</color>\n"
                                             : "Not Pickable.\n";
        if (p->data->forceable) {
            return text + tags::kAttributeName + "FORCE</color>:  Athletics " + tags::kWhite + std::to_string(athletics) +
                   "</color> vs Difficulty " + tags::kWhite + std::to_string(p->data->forceDifficulty) + "</color>\n";
        }
        return text + "Not Forceable.\n\n";
    };
    hooks.lockpickCount = [this] {  // PopUpLock.getLockpickCount
        Character* pc = party_.current();
        const int n = pc && pc->inventory() ? pc->inventory()->itemCount("ITE_MiscLockpick") : 0;
        return std::string("\nParty has ") + tags::kWhite + std::to_string(n) + "</color> Thieves' Tools";
    };
    hooks.locked = [p] { return p->locked; };
    hooks.health = [p] { return std::make_pair(p->hitPoints, kLockMaxHP); };
    hooks.pick = [this, p] {
        // PropLockable.pick + Character.pickLock: gasta una ganzúa y prueba de Hurto.
        if (!p->data->pickable) return autoFail("This lock cannot be picked!");
        if (!p->locked) return autoFail("This lock is already open!");
        Character* pc = party_.current();
        if (!pc) return autoFail("");
        AttributeTest test;
        if (!pc->inventory() || pc->inventory()->itemCount("ITE_MiscLockpick") <= 0) {
            test = autoFail(pc->name() + " does not have Thieves Tools!");
        } else {
            audio::playLockpickSound();
            pc->inventory()->deleteItem("ITE_MiscLockpick");
            test = testRandom(describe::attributeName(data_, "ATT_Thievery"), pc->currentValue("ATT_Thievery"), p->data->pickDifficulty,
                              pc->isPC() ? playerAttributeRerolls() : 0, random_);
            test.text += "\nSpends 1 Thieves Tools";
        }
        map_->playMoveSound(p->x, p->y);  // getMapTile().playMoveSound
        if (test.success) props::unlock(*this, *p);
        if (!p->locked) {
            for (Character* m : party_.members) m->addXp(p->data->pickDifficulty);  // getParty().addXp
        }
        return test;
    };
    hooks.force = [this, p] {
        // PropLockable.force + Character.forceLock: prueba de Atletismo (cuesta 1 de vitalidad y hace ruido).
        if (!p->data->forceable) return autoFail("This lock cannot be forced!");
        if (!p->locked) return autoFail("This lock is already open!");
        Character* pc = party_.current();
        if (!pc) return autoFail("");
        AttributeTest test;
        if (pc->vitality() <= 0) {
            test = autoFail(pc->name() + " is too hurt to force a lock.");
        } else {
            test = testRandom(describe::attributeName(data_, "ATT_Athletics"), pc->currentValue("ATT_Athletics"), p->data->forceDifficulty,
                              pc->isPC() ? playerAttributeRerolls() : 0, random_);
            test.text += "\nForcing the lock makes a lot of noise!" + pc->name() + " loses 1 Vitality.";
            pc->takeDamage(Damage(1));
        }
        if (test.success) {
            // dealDamageToStructure: la cerradura pierde el grado del resultado; a 0 cede, tiembla y se abre.
            p->hitPoints -= test.degree;
            if (p->hitPoints <= 0) {
                props::unlock(*this, *p);
                mapView_.setScreenShake(30);
                props::deactivate(*this, *p);
            }
            map_->alertNearbyEnemies();  // alertNearbyAll
            for (Party* friendly : map_->nearByFriendlies()) friendly->setAlert();
        }
        if (!p->locked) {
            for (Character* m : party_.members) m->addXp(p->data->forceDifficulty);
            audio::playSound("ChestBreaking1");
        } else {
            audio::playSound("ChestHit1");
        }
        updatePortraits();
        return test;
    };
    addPopUp(std::make_unique<PopUpLock>(assets_, data_, visualRandom(), std::move(hooks)));
}

void Game::addPropTestPopUp(MapProp& prop) {
    // PopUpTestPropRandom: la descripción del prop, su verbo y "Leave" (y, si el grupo lleva el objeto que ayuda,
    // un tercer botón que lo usa sin tirar); al terminar, el script de éxito o de fallo.
    const PropData& d = *prop.data;
    Character* pc = party_.current();
    if (!pc) return;
    const bool bonusUsable = !d.bonusItem.empty() && party_.inventory && party_.inventory->itemCount(d.bonusItem) > 0;
    PopUpSceneTestRandom::Options options;
    options.description = d.description;
    options.buttons = {d.verb, "Leave"};
    if (bonusUsable) {
        std::string verb = d.bonusItemVerb;
        if (verb.empty()) {
            const ItemDef* item = data_.item(d.bonusItem);
            verb = item ? item->title : d.bonusItem;  // GameData.getItemName
        }
        options.buttons.push_back(verb);
        MapProp* p = &prop;
        options.extra = [this, p] {  // processBonusItemTrigger
            processScript(p->data->bonusItemTrigger, p);
            if (p->data->consumeBonusItem && party_.inventory) party_.inventory->deleteItem(p->data->bonusItem);
        };
    }
    options.cancelled = [] {};
    options.successText = d.successDescription;
    options.failureText = d.failureDescription;
    TestSubject subject{pc->name(), pc->currentValue(d.testAttribute)};
    MapProp* p = &prop;
    addPopUp(std::make_unique<PopUpSceneTestRandom>(
        assets_, data_, subject, describe::attributeName(data_, d.testAttribute), d.testDifficulty,
        pc->isPC() ? playerAttributeRerolls() : 0, random_,
        [this, p](bool success) { processScript(success ? p->data->successTrigger : p->data->failureTrigger, p); },
        std::move(options)));
}

}  // namespace skald
