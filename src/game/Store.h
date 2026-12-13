#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "game/GameData.h"
#include "game/Items.h"

namespace skald {

class Game;
class Character;
class Party;

// Store: una tienda. Con datos (data/storeData), su propio inventario que se repone cada 'restockRate' días con sus
// equipos y objetos al azar de sus tipos, y su oro inicial; sin datos, vende lo que lleva su dueño. Compra a
// valor × (0,5 × multiplicador de compra + reacción, como mucho 0,5) y vende a valor × (0,5 + mult. de valor / 2 −
// reacción, al menos 0,5). La reacción es la Diplomacia del que lleva el grupo menos la sospecha del dueño (×4 %).
class Store {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    // 'stock' = false al cargar una partida (el inventario y la fecha de reposición vienen guardados).
    Store(Game& game, const StoreDef* def, Character* owner, bool stock = true);

    const StoreDef* def() const { return def_; }
    void setOwner(Character* owner) { owner_ = owner; }
    Inventory& inventory() { return *inventory_; }
    std::string name() const;              // getName (con el oro del vendedor)
    std::string printInfoString() const;
    void mountUpkeep(Party& customers);    // mountTrigger y reposición si toca
    void clearStoreUpkeep() { customers_ = nullptr; }
    void stockStore();
    void testRestock();
    bool isStealLocked() const;
    void activateStealLocked();

    std::string salesOffer();              // getSalesOffer: cuánto pagaría por lo elegido del grupo
    std::string currentItemDesc();         // getCurrentItemDesc: ficha del objeto de la tienda y su precio
    std::string currentItemName();
    int currentItemStealDC();
    ActionResult buyItem();
    ActionResult sellItem();
    ActionResult sellStack();
    ActionResult stealItem();
    std::vector<std::string> serviceList() const;  // Heal, Identify, Rest, Carouse, Repair
    float buyMultiplier() const;                    // getBuyMultiplier (también el precio de los servicios)

private:
    float salesMultiplier() const;
    float customerReactionScore() const;
    int buyPrice(const Item& item) const;
    int salePrice(const Item& item) const;
    ActionResult prompt(const std::string& text);
    Inventory* customerInventory() const;
    Character* customer() const;

    Game& game_;
    const StoreDef* def_;
    Character* owner_;
    std::unique_ptr<Inventory> ownInventory_;
    Inventory* inventory_;
    Party* customers_ = nullptr;
    uint64_t restockDay_ = 0;
};

}  // namespace skald
