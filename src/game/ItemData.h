#pragma once

#include <string>
#include <vector>

namespace skald {

// Item.ItemTypes del original, en el mismo orden (es el orden en que se ordenan los inventarios).
enum class ItemType {
    MeleeWeapon,
    RangedWeapon,
    Ammo,
    Armor,
    Shield,
    Glove,
    Footwear,
    Headwear,
    Clothing,
    Jewelry,
    Ring,
    Necklace,
    Adventuring,
    Light,
    Consumable,
    Food,
    Book,
    Tome,
    Misc,
    Key,
    Reagent,
    Gems,
    Trinket,
    Idle,
    Count
};

// Nombre del tipo tal y como lo escribe C# (ItemTypes.ToString()): "MeleeWeapon", "Light"…
const char* itemTypeName(ItemType type);

// Objeto de data/itemContainer/* (SKALDProjectData.ItemDataContainers.ItemData y derivados). El tipo sale de la
// lista en la que está (GameData.instantiateItem), afinado por "slot" (accesorios), "slotJewelry" (joyas) y
// "light" (objetos de aventura que alumbran).
struct ItemDef {
    std::string id, title, description, imagePath, modelPath, parent, enchantment;
    std::string list;  // lista de origen: meleeWeapons, armor, clothing…
    ItemType type = ItemType::Misc;
    bool valid = true;  // false si el original no lo crearía (accesorio sin "slot" conocido)
    bool stackable = false, unique = false, sellable = true, questItem = false, stolen = false, lootable = true;
    int value = 0, storeStack = 1, rarity = 1, powerLevel = 1, magicLevel = 0;
    float weight = 0.0f;
    std::string use, useVerb, primaryColor, secondaryColor;
    std::vector<std::string> conferredAbilities, conferredConditions, conferredSpells;
    std::string hitTrigger;              // armas, munición y encantamientos: script al acertar
    std::vector<std::string> hitEffect;  // y efectos sobre el objetivo
    std::vector<std::string> useEffect;  // efectos al usarlo (sobre quien lo usa)
    // Armas (WeaponData) y munición
    std::string weaponType, weightCategory, attackAnimation, aimAnimation, idleAnimation, ammo, ammoType;
    bool twoHanded = false, useInMelee = false, recoverable = false;
    int minDamage = 0, maxDamage = 0, hitBonus = 0, range = 0;
    float crit = 0.0f;
    std::vector<std::string> damageType;
    // Armaduras, ropa, escudos y accesorios
    std::string slot, torsoModel, armsModel, legsModel, headModel, cloakModel, equipTrigger, firstEquipTrigger;
    int soak = 0, encumberance = 0, reactionBonus = 0, backstrapXOffset = 0, backstrapYOffset = 0;
    bool hideHair = false, hideBeard = false, hidesArmor = false;
    // Otros
    std::string slotJewelry, idleItemAnimation, content;
    std::string spellLearned;  // tomos (TomeData)
    int light = 0, foodValue = 0;
};

// Encantamiento (data/enchantmentContainers/*): cambia el nombre, el valor y la magia del objeto.
struct EnchantmentDef {
    std::string id, prefix, suffix, description, primaryColor, secondaryColor;
    int magicLevel = 0, basePrice = 0;
    float valueMultiplier = 1.0f;
    int minDamage = 0, maxDamage = 0, hitBonus = 0, soak = 0, encumberance = 0;
    float crit = 0.0f;
    std::vector<std::string> damageType;
    std::vector<std::string> conferredAbilities, conferredConditions, conferredSpells;
    std::string hitTrigger;              // armas, munición y encantamientos: script al acertar
    std::vector<std::string> hitEffect;  // y efectos sobre el objetivo
    std::vector<std::string> useEffect;  // efectos al usarlo (sobre quien lo usa)
};

// Equipo (data/loadoutContainers/*): objetos fijos o al azar y oro (LoadoutBuilder).
struct LoadoutDef {
    struct Entry {
        // Objetos fijos (SetEntry)
        int setChance = 100, setMin = 1, setMax = 1;
        bool randomizeSet = true;
        std::vector<std::string> setItems, altSetItems;
        // Objetos al azar (DynamicEntry)
        int dynamicChance = 100, dynamicMin = 1, dynamicMax = 1;
        bool randomizeDynamic = true;
        std::vector<std::string> itemTypes;
        int minRarity = 1, maxRarity = 1, minMagic = 0, maxMagic = 0;
        bool deluxeEdition = false;
    };
    std::string id;
    int minGold = 0, maxGold = 0;
    std::vector<Entry> entries;
};

}  // namespace skald
