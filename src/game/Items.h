#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/Random.h"
#include "game/ItemData.h"

namespace skald {

class SaveData;

class Character;
class GameData;
class ItemFactory;

// SkaldActionResult: si se hizo algo, si salió bien y el texto para el jugador.
struct ActionResult {
    bool performed = false;
    bool success = false;
    std::string result;
    std::string verbose;
    bool postToCombatLog = true;  // SkaldActionResult.shouldBePostedInCombatLog
    ActionResult() = default;
    ActionResult(bool wasPerformed, bool wasSuccess, std::string text = "", std::string verboseText = "")
        : performed(wasPerformed), success(wasSuccess), result(std::move(text)), verbose(std::move(verboseText)) {}
};

// Un objeto concreto (Item y sus derivados del original). Sus datos fijos están en ItemDef; aquí va lo que cambia:
// cantidad, quién lo lleva puesto, si es robado o nuevo. El oro es un objeto especial (ItemMoney) sin ItemDef.
class Item {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    Item(const GameData& data, const ItemDef* def);
    static std::unique_ptr<Item> makeMoney(const GameData& data);  // ItemMoney: "Gold", cantidad 0

    const ItemDef* def() const { return def_; }
    const std::string& id() const { return id_; }
    bool isId(const std::string& id) const;  // sin distinguir mayúsculas (SkaldBaseObject.isId)
    bool isMoney() const { return def_ == nullptr; }
    ItemType type() const;
    bool isType(ItemType type) const { return this->type() == type; }
    bool isType(const std::string& typeName) const;  // "MeleeWeapon", "meleeweapon"…

    // --- Textos ---
    std::string name() const;            // con el prefijo/sufijo del encantamiento
    std::string nameForSorting() const;
    std::string nameAndAmount() const;   // "Arrow (12)"
    std::string nameFullColored() const; // <Header>NOMBRE</Header>
    std::string description() const;
    std::string typeString() const;      // "[Light Blade]"… (getTypeString)
    std::string useVerb(const Character* character) const;
    // printComparativeStats: ficha del objeto comparada con lo que lleva el personaje.
    std::string printComparativeStats(const Character* character) const;

    // --- Cantidad (los apilables) ---
    int count() const { return count_; }
    int setCount(int amount);
    int addCount(int amount);
    int storeStack() const;

    // --- Propiedades ---
    bool isStackable() const;
    bool isEquipable() const;
    bool isUseable() const;
    std::string useSound() const;  // Item.getUseSound y sus versiones por tipo
    bool isQuestItem() const;
    // Item.canBeTraded: se vende, no es de misión y no lo lleva nadie puesto.
    bool canBeTraded() const { return isSellable() && !isQuestItem() && !user_; }
    bool isLootable() const;
    bool isUnique() const;
    bool isSellable() const;
    int magicLevel() const;
    bool isMagical() const { return magicLevel() > 0; }
    int powerLevel() const;
    // ItemEquipable.getPrimaryColor / getSecondaryColor (el encantamiento manda) y, si no hay, el de su nivel de
    // poder (ItemWeapon / ItemArmorBase): los colores con que se pintan los marcadores del arma o la armadura.
    std::string primaryColor() const;
    std::string secondaryColor() const;
    float weight() const;  // por la cantidad
    int value() const;
    const EnchantmentDef* enchantment() const;
    std::string imagePath() const;   // InventoryIcons/<imagePath> ("Generic" si no tiene)
    std::string iconPath() const;    // images/inventoryicons/…
    std::string modelPath() const;   // images/models/<carpeta del tipo>/…
    std::string useTrigger() const;
    // ItemUseable.getUseEffects: los efectos al usarlo (los suyos, los de su padre y los del encantamiento).
    std::vector<std::string> useEffects() const;
    bool destroyOnUse() const { return type() == ItemType::Consumable; }  // ItemConsumable.destroyOnUse
    std::vector<std::string> conferredAbilities() const;
    std::vector<std::string> conferredSpells() const;  // los suyos, los de su padre y los del encantamiento
    std::vector<std::string> conferredConditions() const;

    // --- Equipables ---
    std::string weightCategory() const;
    bool isLightWeight() const { return weightCategory() == "Light"; }
    bool isMediumWeight() const { return weightCategory() == "Medium"; }
    bool isHeavyWeight() const { return weightCategory() == "Heavy"; }
    std::string weaponType() const;
    bool isTwoHanded() const;
    bool isRangedWeapon() const { return isType(ItemType::RangedWeapon); }
    bool isOffhand() const { return isType(ItemType::Shield); }
    bool competesForSlot(const Item& other) const;  // doesItemCompeteForSlot
    int minDamage() const;
    int maxDamage() const;
    int hitBonus() const;
    float critMultiplier() const;
    // ItemWeapon: animaciones del arma (las suyas o las de su "parent"; si no, las de por defecto) y alcance.
    std::string attackAnimation() const;        // getAttackAnimation ("ANI_AttackBase")
    std::string attackFinishAnimation() const;  // getAttackFinishAnimation (la de ataque + "Finish")
    std::string aimingAnimation() const;        // getAimingAnimation ("ANI_BaseAiming")
    std::string weaponIdleAnimation() const;    // getIdleAnimation ("" si no tiene)
    int range() const;                          // getRange: 1 cuerpo a cuerpo; las de distancia, la suya
    std::string ammoType() const;               // ItemRangedWeapon.getAmmoType / ItemAmmo.getAmmoType
    bool isRecoverable() const { return def_ && def_->recoverable; }  // ItemAmmo.isRecoverable
    std::vector<std::string> damageTypes() const;
    int soak() const;
    int encumbrance() const;
    int reactionBonus() const;  // ItemClothing.getReactionBonus (solo la ropa)
    bool hidesHair() const;
    bool hidesBeard() const;
    int backXOffset() const { return def_ ? def_->backstrapXOffset : 0; }
    int backYOffset() const { return def_ ? def_->backstrapYOffset : 0; }
    // Rutas de las prendas (ItemClothing): "" si la prenda no tiene esa parte.
    std::string clothingPath(const char* folder, const std::string& model) const;

    // --- Quién lo lleva puesto ---
    Character* user() const { return user_; }
    bool hasUser() const { return user_ != nullptr; }
    bool testUser(const Character* c) const { return user_ && user_ == c; }
    void setUser(Character* c);
    void clearUser();

    // Item.setInventoryPosition (UIGridBase.setButtons): la casilla donde se dibujó, para sus textos flotantes.
    void setInventoryPosition(int x, int y) {
        gridX_ = x + 10;
        gridY_ = y - 10;
    }
    int inventoryGridX() const { return gridX_; }
    int inventoryGridY() const { return gridY_; }

    bool isNewAddition() const { return newAddition_; }
    void markAsNewAddition() { newAddition_ = true; }
    void clearNewAddition() { newAddition_ = false; }
    bool isStolen() const { return stolen_; }
    void setStolen(bool value) { stolen_ = value; }

private:
    int gridX_ = 0, gridY_ = 0;
    const ItemDef* parent() const;
    std::string printStatsHeader() const;
    std::string printStatsTail() const;
    std::string printDamageString() const;
    std::string printDamageTypeString() const;
    std::string armorComparativeStats(const Item* compare, bool shield) const;

    const GameData& data_;
    const ItemDef* def_;
    std::string id_, moneyName_;
    int count_ = 0;
    Character* user_ = nullptr;
    bool stolen_ = false;
    bool newAddition_ = false;
};

// Inventory (SkaldObjectList + SkaldWorldObjectList + Inventory): lista ordenada con un objeto "actual".
// Los objetos son suyos (unique_ptr) y pasan de un inventario a otro.
class Inventory {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    explicit Inventory(ItemFactory& factory);

    const std::string& name() const { return name_; }
    void setName(std::string name) { name_ = std::move(name); }
    bool empty() const { return items_.empty(); }
    int size() const { return static_cast<int>(items_.size()); }
    const std::vector<std::unique_ptr<Item>>& items() const { return items_; }
    Item* at(int index) const { return index >= 0 && index < size() ? items_[index].get() : nullptr; }

    // Objeto actual (getCurrentObject: el primero si no hay ninguno elegido).
    Item* current();
    void setCurrent(Item* item);
    Item* selectByIndex(int index);  // getObjectByIndex: también lo hace actual
    void setNextObject(int step);
    Item* find(const std::string& id) const;  // getObject
    bool contains(const std::string& id) const { return find(id) != nullptr; }
    int indexOf(const Item* item) const;

    // --- Añadir y quitar ---
    std::string addItem(std::unique_ptr<Item> item);
    std::string addItem(const std::string& id);
    std::string addItem(const std::string& id, int amount);
    std::unique_ptr<Item> removeCurrentItem();       // uno (si es un montón, una copia)
    std::unique_ptr<Item> removeCurrentItemStack();  // el montón entero
    std::string deleteItem(const std::string& id);
    std::string deleteCurrentItem();
    void transferInventory(Inventory& source);       // todo lo de 'source' pasa aquí
    void deleteAllItems() {
        items_.clear();
        current_ = nullptr;
    }
    void transferInventoryAndClearUser(Inventory& source);
    // Inventory.transferAllLootableItems: los montones saqueables pasan a 'target' (con su usuario, como el original).
    void transferAllLootableItems(Inventory& target);
    // Inventory.dropAllLootableItems: lo saqueable pasa a 'target'; lo que no supera su probabilidad de botín se
    // convierte en oro (Item.TestLootChance / getGoldLootEquivalent, con el bonificador de oro del protagonista).
    void dropAllLootableItems(Inventory& target, Random& random, int goldDropBonus);
    void clearAllUsers();
    void checkIntegrity();  // separa montones de objetos no apilables
    void sortList();
    void activateNewAdditionTagging() { tagNewAdditions_ = true; }
    void clearNewAdditions();

    // --- Oro ---
    int money() const;
    int addMoney(int amount);

    // --- Equipo ---
    ActionResult equip(Character& user);           // equipa el objeto actual
    void autoEquip(Character& user);
    void unequipCurrentItem();
    void unequipItem(ItemType type, Character& user);
    // Inventory.toggleLight: guarda la luz que lleva o se pone la primera libre. Devuelve -1 si se apaga, 1 si se
    // enciende y 0 si no cambia (el que llama pone el sonido o el aviso).
    int toggleLight(Character& user);
    Item* equippedItem(ItemType type, const Character& user) const;
    std::vector<Item*> listOfOwnedItems(const Character& owner) const;
    void moveOwnedItemsTo(const Character& owner, Inventory& target);  // removeOwnedItems
    std::vector<Item*> listByType(const std::vector<ItemType>& types, bool includeEquipped) const;
    ActionResult useCurrentItem(Character& user);
    std::string useVerb(const Character& user);

    // --- Consultas ---
    bool hasItemOfType(const std::string& typeName) const;
    int itemCount(const std::string& id) const;
    float weight() const;

    // --- Textos ---
    std::string currentItemNameAndAmount();
    std::string printCountList() const;
    std::string printGold() const;
    std::string pickedUpBark();
    std::string printComparativeItemStats(const Character* c);

private:
    void add(std::unique_ptr<Item> item);  // SkaldObjectList.add: lo hace actual y ordena
    std::unique_ptr<Item> take(Item* item);
    void autoEquipItem(ItemType type, Character& user);
    void clearAllCompetingItems(Character& user);

    ItemFactory& factory_;
    std::string name_ = "Inventory";
    std::vector<std::unique_ptr<Item>> items_;
    Item* current_ = nullptr;
    bool tagNewAdditions_ = false;
};

// CraftingControl.getRecipesContainingIngredient: "Used in: …" para la descripción de comida y reactivos (lo pone el
// juego; vacío si no hay recetas).
void setRecipeLookup(std::function<std::string(const std::string&)> lookup);

// GameData.instantiateItem + applyLoadoutData (LoadoutBuilder): crea objetos y llena inventarios con equipos.
class ItemFactory {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    ItemFactory(const GameData& data, Random& random) : data_(data), random_(random) {}

    std::unique_ptr<Item> instantiate(const std::string& id);
    std::unique_ptr<Item> money() { return Item::makeMoney(data_); }
    // Aplica el equipo 'loadoutId' (objetos fijos, al azar y oro). false si no existe.
    bool applyLoadout(const std::string& loadoutId, Inventory& inventory);
    std::unique_ptr<Inventory> makeInventory() { return std::make_unique<Inventory>(*this); }
    const GameData& data() const { return data_; }
    // GameData.getRandomItemIdList: 'count' objetos al azar de un tipo (sin repetir mientras haya bastantes).
    std::vector<std::string> randomItemIds(const std::string& type, int minRarity, int maxRarity, int minMagic,
                                           int maxMagic, int count);

private:
    const GameData& data_;
    Random& random_;
    std::unordered_set<std::string> uniques_;  // objetos únicos ya creados
};

}  // namespace skald
