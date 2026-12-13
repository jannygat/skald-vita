// Tiendas: la parte de DataControl que monta y quita la tienda actual, los servicios (curar, alquilar una habitación)
// y las ventanas de robar.

#include <cmath>

#include "core/Log.h"
#include "game/Audio.h"
#include "game/Descriptions.h"
#include "game/Game.h"

namespace skald {

Store* Game::characterStore(Character& c) {
    // Character.getStore: la de sus datos (el texto pasa por el intérprete) o, si no tiene, vende lo que lleva.
    if (!c.store()) {
        const std::string id = processScript(c.storeScript());
        const StoreDef* def = nullptr;
        if (!id.empty()) {
            def = data_.store(processScript(id));
            if (!def) logError("Did not find store with ID: %s", id.c_str());
        }
        c.setStore(std::make_unique<Store>(*this, def, &c));
    }
    c.store()->setOwner(&c);
    return c.store();
}

void Game::setStore(Store* store) {
    currentStore_ = store;
    if (currentStore_) currentStore_->mountUpkeep(party_);
}

std::string Game::mountStore(const std::string& storeId) {
    // DataControl.mountStore: GameData.getStore(id, null), una tienda nueva cada vez.
    const StoreDef* def = storeId.empty() ? nullptr : data_.store(storeId);
    if (!def) {
        if (!storeId.empty()) logError("Did not find store with ID: %s", storeId.c_str());
        setStore(nullptr);
        return storeId;
    }
    scriptStore_ = std::make_unique<Store>(*this, def, nullptr);
    setStore(scriptStore_.get());
    return storeId;
}

void Game::mountStoreFromCharacter() {
    // DataControl.mountStoreFromCharacter: el que habla con el grupo o el de la casilla objetivo.
    clearScene();
    if (Party* p = party_.interactParty(); p && p->current()) {
        setStore(characterStore(*p->current()));
    } else if (map_) {
        if (Party* p = map_->party(targetX_, targetY_); p && p->current()) setStore(characterStore(*p->current()));
    }
}

void Game::clearStore() {
    if (currentStore_) currentStore_->clearStoreUpkeep();
    currentStore_ = nullptr;
}

void Game::restockStore() {
    if (currentStore_) currentStore_->stockStore();
}

void Game::applyStoreService(int index) {
    // Store.applyService: "Heal" (PopUpHeal) y "Rest" (PopUpRentRoom); los demás no hacen nada en el original.
    if (!currentStore_) return;
    const std::vector<std::string> services = currentStore_->serviceList();
    if (index < 0 || index >= static_cast<int>(services.size())) return;
    const float multiplier = currentStore_->buyMultiplier();
    if (services[static_cast<size_t>(index)] == "Heal") {
        const int cost = static_cast<int>(std::nearbyint(200.0f * multiplier));
        addPopUp(std::make_unique<PopUpYesNo>(
            assets_, data_,
            "Do you wish to be healed for " + std::to_string(cost) + " Gold?\n\nHealing will restore health and cure negative conditions.",
            [this, cost](bool yes) {
                if (!yes) return;
                Inventory* inv = partyInventory();
                if (!inv || inv->money() < cost) {
                    addPopUpOK("You cannot afford healing!");
                    return;
                }
                for (Character* c : party_.members) {  // clearNegativeConditionsAll + healFullAll
                    c->clearNegativeConditions();
                    c->restoreAllFull();
                }
                inv->addMoney(-cost);
                updatePortraits();
            }));
    } else if (services[static_cast<size_t>(index)] == "Rest") {
        const int cost = static_cast<int>(std::nearbyint(10.0f * multiplier));
        addPopUp(std::make_unique<PopUpYesNo>(
            assets_, data_, "Do you wish to rent a room and rest 8 hours for " + std::to_string(cost) + " Gold??\n\nResting will restore lost health.",
            [this, cost](bool yes) {
                if (!yes) return;
                Inventory* inv = partyInventory();
                if (!inv || inv->money() < cost) {
                    addPopUpOK("You cannot afford a room here!");
                    return;
                }
                makeCampAtInn();
                clearStore();
                inv->addMoney(-cost);
            }));
    }
}

void Game::addPopUpStealing() {
    // PopUpStealing: prueba de Hurto contra la dificultad del objeto; si sale bien, se lo lleva; si no, el vendedor
    // deja de comerciar.
    Store* store = currentStore_;
    Character* pc = party_.current();
    if (!store || !pc) return;
    PopUpSceneTestRandom::Options options;
    options.description = "Trying to steal " + store->currentItemName() + " from merchant";
    options.buttons = {"Steal", "Leave"};
    options.cancelled = [] {};
    TestSubject subject{pc->name(), pc->currentValue("ATT_Thievery")};
    const std::string attribute = describe::attributeName(data_, "ATT_Thievery");
    addPopUp(std::make_unique<PopUpSceneTestRandom>(
        assets_, data_, subject, attribute, store->currentItemStealDC(), pc->isPC() ? playerAttributeRerolls() : 0, random_,
        [this](bool success) {
            if (!currentStore_) return;
            if (success) addPopUpOK(currentStore_->stealItem().verbose);
            else currentStore_->activateStealLocked();
        },
        std::move(options)));
}

void Game::addPopUpStealLocked() {
    // PopUpStealLocked: al cerrarse, la tienda se quita.
    addPopUpOK("This merchant no longer trusts you and refuses to trade. Try again later.");
    clearStore();
}

}  // namespace skald
