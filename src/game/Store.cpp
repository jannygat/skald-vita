#include "game/Store.h"

#include <cmath>

#include "game/Audio.h"
#include "game/Character.h"
#include "game/Game.h"
#include "game/Party.h"
#include "game/TextTools.h"

namespace skald {

namespace {
constexpr float kPriceMedian = 0.5f;  // Store.priceMedian
}

Store::Store(Game& game, const StoreDef* def, Character* owner, bool stock) : game_(game), def_(def), owner_(owner), inventory_(nullptr) {
    if (!def_) {
        // Store(owner): vende lo que lleva su dueño.
        if (owner_) inventory_ = owner_->inventory();
    }
    if (!inventory_) {
        ownInventory_ = game_.itemFactory_.makeInventory();
        inventory_ = ownInventory_.get();
    }
    if (def_ && stock) stockStore();
}

std::string Store::name() const {
    if (owner_) {
        if (!owner_->name().empty()) return owner_->name() + " (Vendor has " + std::to_string(inventory_->money()) + " Gold)";
        return "Trading (Vendor has " + std::to_string(inventory_->money()) + " Gold)";
    }
    return "Trading";
}

std::string Store::printInfoString() const {
    std::string text = text::nameValuePair("Gold", std::to_string(inventory_->money())) + "\n";
    text += text::nameValuePair("Sell mult.", text::fixed(buyMultiplier(), 2)) + "\n";
    text += text::nameValuePair("Buy mult.", text::fixed(salesMultiplier(), 2)) + "\n";
    if (owner_) text += text::nameValuePair("Suspicion", std::to_string(owner_->thieverySuspicion())) + "\n";
    if (!def_ || def_->restockRate <= 0) return text + "\nThis merchant does not restock.";
    return text + "\nRestocks in " + std::to_string(static_cast<long long>(restockDay_) - static_cast<long long>(game_.calendar_.dayTotal())) +
           " days.";
}

void Store::mountUpkeep(Party& customers) {
    customers_ = &customers;
    if (def_) game_.processScript(def_->mountTrigger);
    testRestock();
}

void Store::testRestock() {
    if (def_ && def_->restockRate > 0 && game_.calendar_.dayTotal() >= restockDay_) stockStore();
}

void Store::stockStore() {
    // Store.stockStore: equipos, objetos al azar de cada tipo (o todos con fullStock), montones de tienda y oro.
    if (owner_) owner_->setStealLock(false);
    if (!def_) return;
    game_.processScript(def_->restockTrigger);
    inventory_->deleteAllItems();
    for (const std::string& loadout : def_->loadouts) game_.itemFactory_.applyLoadout(loadout, *inventory_);
    for (const std::string& type : def_->itemTypes) {
        if (def_->fullStock) {
            for (const std::string& id : game_.data_.searchItems(type, def_->minRarity, def_->maxRarity, def_->minMagic, def_->maxMagic)) {
                inventory_->addItem(id);
            }
            continue;
        }
        for (const std::string& id : game_.itemFactory_.randomItemIds(type, def_->minRarity, def_->maxRarity, def_->minMagic,
                                                                      def_->maxMagic, def_->slotsPerType)) {
            inventory_->addItem(id);
        }
    }
    for (const auto& item : inventory_->items()) {  // setAllItemsToStoreStack
        if (item->count() < item->storeStack()) item->setCount(item->storeStack());
    }
    if (def_->restockRate > 0) {
        while (restockDay_ <= game_.calendar_.dayTotal()) restockDay_ += static_cast<uint64_t>(def_->restockRate);
    }
    inventory_->addMoney(def_->startingGold);
}

bool Store::isStealLocked() const { return owner_ && owner_->isStealLocked(); }

void Store::activateStealLocked() {
    if (owner_) owner_->setStealLock(true);
}

Inventory* Store::customerInventory() const { return customers_ ? customers_->inventory.get() : nullptr; }

Character* Store::customer() const { return customers_ ? customers_->current() : nullptr; }

float Store::customerReactionScore() const {
    // Store.getCustomerReactionScore: Diplomacia del que lleva el grupo − sospecha, ×4 %.
    Character* c = customer();
    if (!c) return 0.0f;
    int score = c->currentValue("ATT_Diplomacy");
    if (owner_) score -= owner_->thieverySuspicion();
    if (score <= 0) return 0.0f;
    return static_cast<float>(score * 4) / 100.0f;
}

float Store::buyMultiplier() const {
    float m = kPriceMedian;
    m = def_ ? m + def_->valueMultiplier / 2.0f : m + 1.0f;
    m -= customerReactionScore();
    return m < kPriceMedian ? kPriceMedian : m;
}

float Store::salesMultiplier() const {
    float m = kPriceMedian;
    if (def_) m *= def_->buyMultiplier + customerReactionScore();
    return m > kPriceMedian ? kPriceMedian : m;
}

int Store::buyPrice(const Item& item) const {
    float price = static_cast<float>(item.value()) * buyMultiplier();
    if (price < 1.0f) price = 1.0f;
    return static_cast<int>(std::nearbyint(price));
}

int Store::salePrice(const Item& item) const {
    float price = static_cast<float>(item.value());
    if (price != 0.0f) {
        price *= salesMultiplier();
        if (price < 1.0f) price = 1.0f;
    }
    return static_cast<int>(std::nearbyint(price));
}

std::string Store::salesOffer() {
    Inventory* inv = customerInventory();
    Item* item = inv ? inv->current() : nullptr;
    if (!item) return "";  // (el original falla y lo apunta en el registro)
    if (item->isStolen() && !(def_ && def_->fence)) return "This merchant will not buy stolen goods.";
    if (!item->canBeTraded()) return "This item can't be traded.";
    return std::string("Vendor will pay you ") + tags::kYellow + std::to_string(salePrice(*item)) + " GP</color> for this.";
}

std::string Store::currentItemDesc() {
    if (inventory_->empty() || !customer()) return "";
    std::string offer;
    if (Item* item = inventory_->current()) {
        offer = item->canBeTraded() ? std::string("Vendor wants ") + tags::kYellow + std::to_string(buyPrice(*item)) + " GP</color> for this."
                                    : "This item is not for sale. Gold, equipped items and quest items cannot be traded.";
    }
    return inventory_->printComparativeItemStats(customer()) + "\n\n" + offer;
}

std::string Store::currentItemName() {
    Item* item = inventory_->current();
    return item ? item->name() : "Nothing";
}

int Store::currentItemStealDC() {
    int dc = 7;
    if (owner_) dc = owner_->currentValue("ATT_Awareness") + 7 + owner_->thieverySuspicion();  // getStaticThieveryAwareness
    if (Item* item = inventory_->current()) dc += item->value() / 1000;                        // getStealDC
    return dc;
}

ActionResult Store::prompt(const std::string& text) {
    game_.addPopUpOK(text);
    return {false, false, "", text};
}

ActionResult Store::buyItem() {
    Item* item = inventory_->current();
    if (!item) return {false, false, "", "No items in inventory."};
    if (!item->canBeTraded()) return prompt("This item cannot be sold. Equipped items and quest items cannot be traded.");
    Inventory* customer = customerInventory();
    const int price = buyPrice(*item);
    if (!customer || customer->money() <= price - 1) return prompt("You cannot afford this item.");
    const std::string name = item->name();
    customer->addItem(inventory_->removeCurrentItem());
    customer->addMoney(-price);
    inventory_->addMoney(price);
    audio::playCoinsOutSound();
    return {true, true, "Purchased " + name, "Purchased " + text::upper(name) + " for " + std::to_string(price) + " gold!"};
}

ActionResult Store::stealItem() {
    Item* item = inventory_->current();
    if (!item) return {false, false, "", "No items in inventory."};
    const std::string name = item->name();
    const int increase = 1 + item->value() / 1000;  // getSuspicionIncreaseIfStolen
    std::unique_ptr<Item> stolen = inventory_->removeCurrentItem();
    if (stolen) stolen->setStolen(true);
    if (Inventory* customer = customerInventory(); customer && stolen) customer->addItem(std::move(stolen));
    if (owner_) owner_->increaseThieverySuspicion(increase);
    audio::playCoinsOutSound();
    const std::string text = (customer() ? customer()->name() : std::string()) + " stole " + name + ". Vendor's Suspicion increased by " +
                             std::to_string(increase) + ".";
    return {true, true, text, text};
}

ActionResult Store::sellStack() {
    Inventory* customer = customerInventory();
    Item* item = customer ? customer->current() : nullptr;
    if (!item) return {false, false, "", ""};
    if (!item->canBeTraded()) return prompt("This item cannot be sold. Equipped items and quest items cannot be traded.");
    if (item->isStolen() && !(def_ && def_->fence)) return prompt("This merchant will not buy stolen goods.");
    if (item->count() <= 1) return sellItem();
    const int total = salePrice(*item) * item->count();
    if (inventory_->money() < total) {
        return prompt("Vendor cannot afford this item.\n\n" + std::to_string(inventory_->money()) + " Gold remaining - Item is worth " +
                      std::to_string(total) + ".");
    }
    const std::string verbose = "Sold " + item->name() + "(" + std::to_string(item->count()) + ") for " + std::to_string(total) + " Gold!";
    inventory_->addItem(customer->removeCurrentItemStack());
    customer->addMoney(total);
    inventory_->addMoney(-total);
    audio::playCoinSound();
    return {true, true, "Sold for " + std::to_string(total), verbose};
}

ActionResult Store::sellItem() {
    Inventory* customer = customerInventory();
    Item* item = customer ? customer->current() : nullptr;
    if (!item) return {false, false, "", ""};
    if (!item->canBeTraded()) return prompt("This item cannot be sold. Equipped items and quest items cannot be traded.");
    if (item->isStolen() && !(def_ && def_->fence)) return prompt("This merchant will not buy stolen goods.");
    const int price = salePrice(*item);
    if (inventory_->money() < price) {
        return prompt("Vendor cannot afford this item.\n\n" + std::to_string(inventory_->money()) + " Gold remaining - Item is worth " +
                      std::to_string(price) + ".");
    }
    const std::string name = item->name();
    std::string text = "Sold " + name + " for " + std::to_string(price) + " Gold!";
    if (item->count() > 1) text += " " + std::to_string(item->count() - 1) + " " + name + " remaining.";
    inventory_->addItem(customer->removeCurrentItem());
    customer->addMoney(price);
    inventory_->addMoney(-price);
    audio::playCoinSound();
    return {true, true, "Sold for " + std::to_string(price), text};
}

std::vector<std::string> Store::serviceList() const {
    std::vector<std::string> list;
    if (!def_) return list;
    if (def_->serviceHeal) list.push_back("Heal");
    if (def_->serviceIdentify) list.push_back("Identify");
    if (def_->serviceRest) list.push_back("Rest");
    if (def_->serviceCarouse) list.push_back("Carouse");
    if (def_->serviceRepair) list.push_back("Repair");
    return list;
}

}  // namespace skald
