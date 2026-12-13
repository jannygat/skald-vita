#include "game/Audio.h"
#include "game/Items.h"

#include "game/Abilities.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "core/Assets.h"
#include "core/Log.h"
#include "game/Character.h"
#include "game/GameData.h"
#include "game/TextTools.h"

namespace skald {

const char* itemTypeName(ItemType type) {
    static const char* const kNames[] = {"MeleeWeapon", "RangedWeapon", "Ammo",      "Armor",      "Shield",
                                         "Glove",       "Footwear",     "Headwear",  "Clothing",   "Jewelry",
                                         "Ring",        "Necklace",     "Adventuring", "Light",    "Consumable",
                                         "Food",        "Book",         "Tome",      "Misc",       "Key",
                                         "Reagent",     "Gems",         "Trinket",   "Idle"};
    const int i = static_cast<int>(type);
    return i >= 0 && i < static_cast<int>(ItemType::Count) ? kNames[i] : "Misc";
}

namespace {

bool equalsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

bool isEquipableType(ItemType t) {
    switch (t) {
        case ItemType::MeleeWeapon:
        case ItemType::RangedWeapon:
        case ItemType::Ammo:
        case ItemType::Armor:
        case ItemType::Shield:
        case ItemType::Glove:
        case ItemType::Footwear:
        case ItemType::Headwear:
        case ItemType::Clothing:
        case ItemType::Jewelry:
        case ItemType::Ring:
        case ItemType::Necklace:
        case ItemType::Light:
            return true;
        default:
            return false;
    }
}

bool isDamagingType(ItemType t) {
    return t == ItemType::MeleeWeapon || t == ItemType::RangedWeapon || t == ItemType::Ammo;
}

bool isArmorBaseType(ItemType t) {
    return t == ItemType::Armor || t == ItemType::Shield || t == ItemType::Glove || t == ItemType::Footwear ||
           t == ItemType::Headwear;
}

// makeComparativeColorTag y variantes (Item del original). Los números se escriben como float.ToString().
std::string comparative(float a, float b, const std::string& prefix, const std::string& suffix) {
    std::string tag = tags::kWhite;
    if (a == b) return tag + prefix + text::floatToString(a) + suffix + tags::kClose;
    tag = a > b ? tags::kGreenLight : tags::kRedLight;
    return tag + prefix + text::floatToString(a) + suffix + tags::kClose + " (Vs: " + prefix + text::floatToString(b) +
           suffix + ")";
}

std::string comparativePlusMinus(float a, float b, const std::string& prefix, const std::string& suffix) {
    std::string tag = tags::kWhite;
    if (a == b) return tag + prefix + text::plusMinus(a) + suffix + tags::kClose;
    tag = a > b ? tags::kGreenLight : tags::kRedLight;
    return tag + prefix + text::plusMinus(a) + suffix + tags::kClose + " (Vs: " + prefix + text::plusMinus(b) + suffix +
           ")";
}

std::string comparativeReversed(float a, float b, const std::string& prefix, const std::string& suffix) {
    std::string tag = tags::kWhite;
    if (a == b) return tag + text::floatToString(a) + tags::kClose;
    tag = a < b ? tags::kGreenLight : tags::kRedLight;
    return tag + prefix + text::floatToString(a) + suffix + tags::kClose + " (Vs: " + prefix + text::floatToString(b) +
           suffix + ")";
}

}  // namespace

// =============================================================================================
// Item

Item::Item(const GameData& data, const ItemDef* def) : data_(data), def_(def) {
    if (def_) {
        id_ = def_->id;
        count_ = 1;  // setCount(1)
        stolen_ = def_->stolen;
    }
}

std::unique_ptr<Item> Item::makeMoney(const GameData& data) {
    auto money = std::make_unique<Item>(data, nullptr);
    money->id_ = "Money";
    money->moneyName_ = "Gold";
    return money;
}

bool Item::isId(const std::string& id) const { return equalsIgnoreCase(id_, id); }

ItemType Item::type() const { return def_ ? def_->type : ItemType::Misc; }

bool Item::isType(const std::string& typeName) const { return equalsIgnoreCase(itemTypeName(type()), typeName); }

const ItemDef* Item::parent() const { return def_ && !def_->parent.empty() ? data_.item(def_->parent) : nullptr; }

const EnchantmentDef* Item::enchantment() const {
    return def_ && !def_->enchantment.empty() ? data_.enchantment(def_->enchantment) : nullptr;
}

std::string Item::name() const {
    if (!def_) return moneyName_;
    std::string n = def_->title;
    if (const EnchantmentDef* e = enchantment()) {
        if (!e->prefix.empty()) n = e->prefix + " " + n;
        if (!e->suffix.empty()) n = n + " " + e->suffix;
    }
    return n;
}

std::string Item::nameForSorting() const {
    std::string n = name();
    if (n.empty()) n = id_;
    if (n.empty()) n = "0";
    return n;
}

std::string Item::nameAndAmount() const {
    std::string n = name();
    if (count_ > 1) n += " (" + std::to_string(count_) + ")";
    return n;
}

std::string Item::nameFullColored() const {
    return std::string(tags::kHeader) + text::upper(nameAndAmount()) + tags::kHeaderClose;
}

namespace {
std::function<std::string(const std::string&)> gRecipeLookup;
}

void setRecipeLookup(std::function<std::string(const std::string&)> lookup) { gRecipeLookup = std::move(lookup); }

std::string Item::description() const {
    if (!def_) return "A pile of gold.";
    std::string d = def_->description;
    // ItemFood / ItemReagent.getDescription: antes, las recetas en que se usa.
    if ((type() == ItemType::Food || type() == ItemType::Reagent) && gRecipeLookup) {
        std::string usedIn = gRecipeLookup(def_->id);
        if (!usedIn.empty()) {
            std::string base = d.empty() && parent() ? parent()->description : d;
            return usedIn + "\n\n" + base;
        }
    }
    if (d.empty()) {
        if (const ItemDef* p = parent()) d += p->description;
    }
    if (const EnchantmentDef* e = enchantment()) d = d + "\n\n" + e->description;
    // ItemConsumable.getDescription: además, lo que hacen sus efectos.
    if (type() == ItemType::Consumable) {
        const std::vector<std::string> effects = useEffects();
        if (!effects.empty()) {
            if (!d.empty()) d += "\n\n";
            d += abilities::printEffects(data_, effects);
        }
    }
    return d;
}

std::string Item::typeString() const {
    const ItemType t = type();
    switch (t) {
        case ItemType::MeleeWeapon: {
            std::string s = "Melee, " + weightCategory() + " " + weaponType();
            const std::string damage = printDamageTypeString();
            if (!damage.empty()) s += ", " + damage;
            return s;
        }
        case ItemType::RangedWeapon:
            return "Ranged, " + weightCategory() + " " + weaponType();
        case ItemType::Ammo: {
            std::string s = "Ammo";
            const std::string damage = printDamageTypeString();
            if (!damage.empty()) s += ", " + damage;
            return s;
        }
        case ItemType::Armor:
            return weightCategory() + " " + itemTypeName(t);
        default:
            return itemTypeName(t);
    }
}

std::string Item::useVerb(const Character* character) const {
    if (isEquipable()) return testUser(character) ? "Unequip" : "Equip";
    if (type() == ItemType::Book) return "Read";
    if (isUseable()) return "Use";
    return "...";
}

int Item::setCount(int amount) {
    if (!isStackable() && amount > 1) {
        logError("Objeto no apilable con cantidad %d: %s", amount, id_.c_str());
        return 0;
    }
    count_ = std::max(0, amount);
    return count_;
}

int Item::addCount(int amount) {
    if (!isStackable()) {
        logError("Intentando apilar un objeto no apilable: %s", id_.c_str());
        return 0;
    }
    count_ = std::max(0, count_ + amount);
    return count_;
}

int Item::storeStack() const { return isStackable() && def_ ? def_->storeStack : 1; }

bool Item::isStackable() const {
    if (!def_) return true;  // oro
    const ItemType t = type();
    if (t == ItemType::Ammo || t == ItemType::Book) return true;
    if (isEquipableType(t)) return false;
    return def_->stackable;
}

bool Item::isEquipable() const { return def_ && isEquipableType(type()); }

bool Item::isUseable() const {
    if (!def_) return false;
    const ItemType t = type();
    return isEquipableType(t) || t == ItemType::Adventuring || t == ItemType::Book || t == ItemType::Consumable ||
           t == ItemType::Tome;
}

std::string Item::useSound() const {
    switch (type()) {
        case ItemType::MeleeWeapon: return "ItemWeapon1";
        case ItemType::RangedWeapon: return "ItemBow1";
        case ItemType::Armor:  // ItemArmorBase (armaduras, escudos y accesorios)
        case ItemType::Shield:
        case ItemType::Glove:
        case ItemType::Footwear:
        case ItemType::Headwear: return isLightWeight() ? "ItemArmorLight1" : "ItemArmorMedium1";
        case ItemType::Clothing: return "ItemArmorLight1";
        case ItemType::Consumable: return "ItemPotion1";
        case ItemType::Necklace: return "ItemJewelry1";
        case ItemType::Ring: return "ItemRing1";
        case ItemType::Book:
        case ItemType::Tome: return "ItemPaper1";
        default: return "Inventory1";
    }
}

bool Item::isQuestItem() const { return def_ ? def_->questItem : true; }
bool Item::isLootable() const { return def_ ? def_->lootable : false; }
bool Item::isUnique() const { return def_ ? def_->unique : false; }
bool Item::isSellable() const { return def_ ? def_->sellable : false; }
int Item::powerLevel() const { return def_ ? def_->powerLevel : 1; }

std::string Item::primaryColor() const {
    if (!def_) return "";
    std::string c = enchantment() ? enchantment()->primaryColor : def_->primaryColor;
    if (!c.empty()) return c;
    const int p = powerLevel();
    if (type() == ItemType::MeleeWeapon || type() == ItemType::RangedWeapon) {
        return p == 1 ? "COL_BrownLight" : p == 2 ? "COL_GrayLight" : p == 3 ? "COL_Yellow" : "COL_Cyan";
    }
    if (isArmorBaseType(type())) return p == 1 ? "COL_Brown" : p == 2 ? "COL_BrownLight" : p == 3 ? "COL_Red" : "COL_White";
    return c;
}

std::string Item::secondaryColor() const {
    if (!def_) return "";
    std::string c = enchantment() ? enchantment()->secondaryColor : def_->secondaryColor;
    if (!c.empty()) return c;
    const int p = powerLevel();
    if (type() == ItemType::MeleeWeapon || type() == ItemType::RangedWeapon) {
        return p == 1 ? "COL_GrayDark" : p == 2 ? "COL_Gray" : p == 3 ? "COL_GrayLight" : "COL_White";
    }
    if (isArmorBaseType(type())) return p == 1 ? "COL_Brown" : p == 2 ? "COL_Gray" : p == 3 ? "COL_Yellow" : "COL_Cyan";
    return c;
}

int Item::magicLevel() const {
    if (!def_) return 0;
    int level = def_->magicLevel;
    if (const ItemDef* p = parent()) level += p->magicLevel;
    if (const EnchantmentDef* e = enchantment()) level += e->magicLevel;
    return level;
}

float Item::weight() const {
    if (!def_) return 0.0f;
    float w = def_->weight;
    if (const ItemDef* p = parent()) w += p->weight;
    return w * static_cast<float>(count_);
}

int Item::value() const {
    if (!def_) return 0;
    int v = def_->value;
    if (const EnchantmentDef* e = enchantment()) {
        v = static_cast<int>(std::nearbyint(static_cast<float>(v) * e->valueMultiplier + static_cast<float>(e->basePrice)));
    }
    return v;
}

std::string Item::imagePath() const {
    if (!def_) return "Gold";
    std::string path = def_->imagePath;
    if (path.empty()) {
        if (const ItemDef* p = parent()) path = p->imagePath;
    }
    return path.empty() ? "Generic" : path;
}

std::string Item::iconPath() const { return "images/inventoryicons/" + imagePath(); }

std::string Item::modelPath() const {
    if (!def_) return "Gold";
    std::string base = "images/models/items/";
    switch (type()) {
        case ItemType::MeleeWeapon:
        case ItemType::RangedWeapon: base = "images/models/weapons/"; break;
        case ItemType::Armor: base = "images/models/armor/"; break;
        case ItemType::Clothing: base = "images/models/bodies/"; break;
        case ItemType::Headwear: base = "images/models/headwear/"; break;
        case ItemType::Shield: base = "images/models/shields/"; break;
        default: break;
    }
    std::string path = def_->modelPath;
    if (path.empty()) {
        if (const ItemDef* p = parent()) path = p->modelPath;
    }
    if (path.empty()) path = imagePath();
    return base + path;
}

std::string Item::useTrigger() const {
    if (!def_) return "";
    std::string trigger = def_->use;
    if (const ItemDef* p = parent()) trigger += p->use;
    return trigger;
}

std::vector<std::string> Item::useEffects() const {
    std::vector<std::string> list;
    if (!def_) return list;
    list = def_->useEffect;
    if (const ItemDef* p = parent()) list.insert(list.end(), p->useEffect.begin(), p->useEffect.end());
    if (const EnchantmentDef* e = enchantment()) list.insert(list.end(), e->useEffect.begin(), e->useEffect.end());
    return list;
}

std::vector<std::string> Item::conferredAbilities() const {
    std::vector<std::string> list;
    if (!def_) return list;
    list = def_->conferredAbilities;
    if (const EnchantmentDef* e = enchantment()) list.insert(list.end(), e->conferredAbilities.begin(), e->conferredAbilities.end());
    return list;
}

std::vector<std::string> Item::conferredSpells() const {
    std::vector<std::string> list;
    if (!def_) return list;
    list = def_->conferredSpells;
    if (const ItemDef* p = parent()) list.insert(list.end(), p->conferredSpells.begin(), p->conferredSpells.end());
    if (const EnchantmentDef* e = enchantment()) list.insert(list.end(), e->conferredSpells.begin(), e->conferredSpells.end());
    return list;
}

std::vector<std::string> Item::conferredConditions() const {
    std::vector<std::string> list;
    if (!def_) return list;
    list = def_->conferredConditions;
    if (const ItemDef* p = parent()) list.insert(list.end(), p->conferredConditions.begin(), p->conferredConditions.end());
    if (const EnchantmentDef* e = enchantment()) list.insert(list.end(), e->conferredConditions.begin(), e->conferredConditions.end());
    return list;
}

std::string Item::weightCategory() const {
    if (!def_ || !(isDamagingType(type()) || isArmorBaseType(type()))) return "";
    if (!def_->weightCategory.empty()) return def_->weightCategory;
    if (const ItemDef* p = parent()) return p->weightCategory;
    return "";
}

std::string Item::weaponType() const {
    if (!def_) return "";
    if (!def_->weaponType.empty()) return def_->weaponType;
    if (const ItemDef* p = parent()) return p->weaponType;
    return "";
}

bool Item::isTwoHanded() const { return def_ && def_->twoHanded; }

bool Item::competesForSlot(const Item& other) const {
    if (isOffhand() && other.isOffhand()) return true;
    return other.isType(type());
}

// Rareza conservada del original: el daño, la puntería y el bonificador del encantamiento solo se suman si el
// objeto tiene "parent".
int Item::minDamage() const {
    if (!def_ || !isDamagingType(type())) return 0;
    int v = def_->minDamage;
    if (def_->parent.empty()) return v;
    if (const ItemDef* p = parent()) v += p->minDamage;
    if (const EnchantmentDef* e = enchantment()) v += e->minDamage;
    return v;
}

int Item::maxDamage() const {
    if (!def_ || !isDamagingType(type())) return 0;
    int v = def_->maxDamage;
    if (def_->parent.empty()) return v;
    if (const ItemDef* p = parent()) v += p->maxDamage;
    if (const EnchantmentDef* e = enchantment()) v += e->maxDamage;
    return v;
}

int Item::hitBonus() const {
    if (!def_ || !isDamagingType(type())) return 0;
    int v = def_->hitBonus;
    if (def_->parent.empty()) return v;
    if (const ItemDef* p = parent()) v += p->hitBonus;
    if (const EnchantmentDef* e = enchantment()) v += e->hitBonus;
    return v;
}

float Item::critMultiplier() const {
    if (!def_ || !isDamagingType(type())) return 0.0f;
    float v = def_->crit;
    if (const ItemDef* p = parent()) v += p->crit;
    if (const EnchantmentDef* e = enchantment()) v += e->crit;
    return v;
}

std::string Item::attackAnimation() const {
    if (!def_) return "ANI_AttackBase";
    std::string text = def_->attackAnimation;
    if (!text.empty()) return text;
    if (const ItemDef* p = parent()) text = p->attackAnimation;
    return text.empty() ? "ANI_AttackBase" : text;
}

std::string Item::attackFinishAnimation() const {
    const std::string attack = attackAnimation();
    return attack.empty() ? "" : attack + "Finish";
}

std::string Item::aimingAnimation() const {
    if (!def_) return "ANI_BaseAiming";
    std::string text = def_->aimAnimation;
    if (!text.empty()) return text;
    if (const ItemDef* p = parent()) text = p->aimAnimation;
    return text.empty() ? "ANI_BaseAiming" : text;
}

std::string Item::weaponIdleAnimation() const {
    if (!def_) return "";
    if (!def_->idleAnimation.empty()) return def_->idleAnimation;
    if (const ItemDef* p = parent()) return p->idleAnimation;
    return "";
}

int Item::range() const {
    if (!def_ || !isRangedWeapon()) return 1;
    int r = 1;
    if (def_->range > r) r = def_->range;
    if (const ItemDef* p = parent()) {
        if (p->range > r) r = p->range;
    }
    return r;
}

std::string Item::ammoType() const {
    if (!def_) return "";
    if (isType(ItemType::Ammo)) return def_->ammoType;
    if (!isRangedWeapon()) return "";
    if (!def_->ammo.empty()) return def_->ammo;
    if (const ItemDef* p = parent()) return p->ammo;
    return "";
}

std::vector<std::string> Item::damageTypes() const {
    std::vector<std::string> list;
    if (!def_ || !isDamagingType(type())) return list;
    list = def_->damageType;
    auto addUnique = [&](const std::vector<std::string>& more) {
        for (const std::string& d : more) {
            if (std::find(list.begin(), list.end(), d) == list.end()) list.push_back(d);
        }
    };
    if (const ItemDef* p = parent()) addUnique(p->damageType);
    if (const EnchantmentDef* e = enchantment()) addUnique(e->damageType);
    if (isMagical()) list.push_back("Magical");
    return list;
}

int Item::soak() const {
    if (!def_ || !isArmorBaseType(type())) return 0;
    int v = def_->soak;
    if (const ItemDef* p = parent()) v += p->soak;
    if (const EnchantmentDef* e = enchantment()) v += e->soak;
    return std::max(0, v);
}

int Item::encumbrance() const {
    if (!def_ || !isArmorBaseType(type())) return 0;
    int v = def_->encumberance;
    if (const ItemDef* p = parent()) v += p->encumberance;
    if (const EnchantmentDef* e = enchantment()) v += e->encumberance;
    return std::max(0, v);
}

int Item::reactionBonus() const { return def_ && type() == ItemType::Clothing ? def_->reactionBonus : 0; }

bool Item::hidesHair() const { return !def_ || def_->hideHair; }
bool Item::hidesBeard() const { return !def_ || def_->hideBeard; }

std::string Item::clothingPath(const char* folder, const std::string& model) const {
    if (!def_ || model.empty()) return "";
    return std::string("images/models/bodies/") + folder + model;
}

void Item::setUser(Character* c) {
    if (!c) return;
    if (type() == ItemType::Ammo) {  // ItemAmmo.setUser: solo la munición preferida
        c->setPreferredAmmo(id_);
        c->updateItemSlot();
        return;
    }
    user_ = c;
    c->updateItemSlot();
    if (type() == ItemType::MeleeWeapon) c->toggleMeleeWeapon();
    else if (type() == ItemType::RangedWeapon) c->toggleRangedWeapon();
}

void Item::clearUser() {
    Character* old = user_;
    user_ = nullptr;
    if (old) old->updateItemSlot();
}

std::string Item::printDamageString() const {
    const int lo = minDamage(), hi = maxDamage();
    const std::string s = lo == hi ? std::to_string(lo) : std::to_string(lo) + "-" + std::to_string(hi);
    return type() == ItemType::Ammo ? "+" + s : s;
}

std::string Item::printDamageTypeString() const {
    std::string s;
    for (const std::string& d : damageTypes()) s += d + ", ";
    return text::removeTrailingComma(s);
}

std::string Item::printStatsHeader() const {
    std::string s = nameFullColored() + "\n" + tags::kGrayLight + "[" + typeString() + "]";
    if (isMagical()) s += " [Enchanted]";
    return s + tags::kClose + "\n\n";
}

std::string Item::printStatsTail() const {
    const float w = weight();
    std::string s = text::nameValuePair("Value", std::to_string(value()) + " GP") + "\n";
    s += text::nameValuePair("Weight", text::fixed(w, 2) + (w > 1.0f ? " lbs\n" : " lb\n"));
    s += "\n\n" + description();
    while (!s.empty() && s.back() == '\n') s.pop_back();  // TrimEnd('\n')
    return s;
}

std::string Item::armorComparativeStats(const Item* compare, bool shield) const {
    std::string s = printStatsHeader();
    if (shield) {
        s += text::nameValuePair("Dodge", (compare ? comparative(static_cast<float>(soak()), static_cast<float>(compare->soak()), "+", "")
                                                   : "+" + std::to_string(soak())) + "\n");
    } else {
        s += text::nameValuePair("Soak", (compare ? comparative(static_cast<float>(soak()), static_cast<float>(compare->soak()), "", "")
                                                  : std::to_string(soak())) + "\n");
    }
    s += text::nameValuePair("Enc.", (compare ? comparativeReversed(static_cast<float>(encumbrance()),
                                                                    static_cast<float>(compare->encumbrance()), "-", "")
                                              : std::to_string(encumbrance())) + "\n");
    return s + printStatsTail();
}

std::string Item::printComparativeStats(const Character* c) const {
    const ItemType t = type();
    if (t == ItemType::MeleeWeapon || t == ItemType::RangedWeapon) {
        const Item* other = nullptr;
        if (c) other = t == ItemType::RangedWeapon ? c->currentRangedWeapon() : c->currentMeleeWeapon();
        if (other == this) other = nullptr;
        std::string s = printStatsHeader();
        s += text::nameValuePair("Accuracy", (other ? comparativePlusMinus(static_cast<float>(hitBonus()),
                                                                           static_cast<float>(other->hitBonus()), "", "")
                                                    : text::plusMinus(hitBonus())) + "\n");
        std::string damage;
        if (!other) {
            damage = printDamageString();
        } else {
            const float mine = static_cast<float>((maxDamage() + minDamage()) / 2);  // división entera, como el original
            const float theirs = static_cast<float>((other->maxDamage() + other->minDamage()) / 2);
            if (mine == theirs) damage = printDamageString();
            else damage = std::string(mine > theirs ? tags::kGreenLight : tags::kRedLight) + printDamageString() + tags::kClose +
                          " (Vs " + other->printDamageString() + ")";
        }
        s += text::nameValuePair("Damage", damage) + "\n";
        s += text::nameValuePair("Crit.", (other ? comparative(critMultiplier(), other->critMultiplier(), "x", "")
                                                 : text::fixed(critMultiplier(), 1)) + "\n");
        return s + printStatsTail();
    }
    if (t == ItemType::Ammo) {
        const Item* other = c ? c->currentAmmo() : nullptr;
        if (other == this) other = nullptr;
        std::string s = printStatsHeader();
        s += text::nameValuePair("Accuracy", (other ? comparative(static_cast<float>(hitBonus()),
                                                                  static_cast<float>(other->hitBonus()), "", "")
                                                    : text::plusMinus(hitBonus())) + "\n");
        std::string damage;
        if (!other || maxDamage() == other->maxDamage()) damage = printDamageString();
        else damage = std::string(maxDamage() > other->maxDamage() ? tags::kGreenLight : tags::kRedLight) +
                      printDamageString() + tags::kClose + " (Vs " + other->printDamageString() + ")";
        s += text::nameValuePair("Damage", damage) + "\n";
        s += text::nameValuePair("Crit.", (other ? comparative(critMultiplier(), other->critMultiplier(), "x", "")
                                                 : text::fixed(critMultiplier(), 1)) + "\n");
        return s + printStatsTail();
    }
    if (t == ItemType::Armor) {
        const Item* other = c ? c->currentArmor() : nullptr;
        return armorComparativeStats(other == this ? nullptr : other, false);
    }
    if (t == ItemType::Shield) {
        const Item* other = c ? c->currentShieldIfInHand() : nullptr;
        return armorComparativeStats(other == this ? nullptr : other, true);
    }
    return printStatsHeader() + printStatsTail();
}

// =============================================================================================
// Inventory

Inventory::Inventory(ItemFactory& factory) : factory_(factory) {}

Item* Inventory::current() {
    if (empty()) current_ = nullptr;
    if (!current_ && !empty()) current_ = items_[0].get();
    return current_;
}

void Inventory::setCurrent(Item* item) {
    if (item && indexOf(item) >= 0) current_ = item;
}

Item* Inventory::selectByIndex(int index) {
    if (Item* item = at(index)) current_ = item;
    return current_;
}

int Inventory::indexOf(const Item* item) const {
    for (int i = 0; i < size(); ++i) {
        if (items_[i].get() == item) return i;
    }
    return -1;
}

void Inventory::setNextObject(int step) {
    if (empty()) {
        current_ = nullptr;
        return;
    }
    const int count = size();
    int i = 0;
    while (i < count && items_[i].get() != current_) ++i;
    i += step;
    if (i < 0) i = count - 1;
    if (i >= count) i = 0;
    current_ = items_[i].get();
}

Item* Inventory::find(const std::string& id) const {
    if (id.empty()) return nullptr;
    for (const auto& item : items_) {
        if (item->isId(id)) return item.get();
    }
    return nullptr;
}

void Inventory::sortList() {
    // SkaldBaseList.sortList con Inventory.doesObjectSortBeforeAnotherItem: nuevos primero, luego por tipo
    // (orden de ItemTypes) y por nombre. La inserción del original equivale a una ordenación estable.
    std::stable_sort(items_.begin(), items_.end(), [](const std::unique_ptr<Item>& a, const std::unique_ptr<Item>& b) {
        if (a->isNewAddition() != b->isNewAddition()) return a->isNewAddition();
        const int ta = static_cast<int>(a->type()), tb = static_cast<int>(b->type());
        if (ta != tb) return ta < tb;
        return text::cultureLess(a->nameForSorting(), b->nameForSorting());
    });
}

void Inventory::add(std::unique_ptr<Item> item) {
    current_ = item.get();
    items_.push_back(std::move(item));
    sortList();
}

std::string Inventory::addItem(std::unique_ptr<Item> item) {
    if (!item) return "";
    const std::string name = item->name();
    if (item->isStackable()) {
        if (Item* existing = find(item->id())) {
            existing->addCount(item->count());
            current_ = existing;
            return name;  // el objeto añadido desaparece
        }
    }
    if (tagNewAdditions_) item->markAsNewAddition();
    else item->clearNewAddition();
    add(std::move(item));
    return name;
}

std::string Inventory::addItem(const std::string& id) { return addItem(factory_.instantiate(id)); }

std::string Inventory::addItem(const std::string& id, int amount) {
    if (amount <= 0) return "";
    std::string name;
    for (int i = 0; i < amount; ++i) {
        auto item = factory_.instantiate(id);
        if (item) name = item->name();
        addItem(std::move(item));
    }
    return "You get some items: " + name + "(" + std::to_string(amount) + ")";
}

std::unique_ptr<Item> Inventory::take(Item* item) {
    for (auto it = items_.begin(); it != items_.end(); ++it) {
        if (it->get() == item) {
            std::unique_ptr<Item> result = std::move(*it);
            items_.erase(it);
            return result;
        }
    }
    return nullptr;
}

std::unique_ptr<Item> Inventory::removeCurrentItem() {
    Item* item = current();
    if (!item) return nullptr;
    if (item->count() > 1) {
        item->addCount(-1);
        // copyItem
        if (item->isMoney()) {
            auto money = factory_.money();
            money->setCount(1);
            return money;
        }
        return factory_.instantiate(item->id());
    }
    setNextObject(1);
    std::unique_ptr<Item> result = take(item);
    if (current_ == item) current_ = nullptr;
    if (result) result->clearUser();
    return result;
}

std::unique_ptr<Item> Inventory::removeCurrentItemStack() {
    Item* item = current();
    if (!item) return nullptr;
    std::unique_ptr<Item> result = take(item);
    if (result) result->clearUser();
    current_ = nullptr;
    setNextObject(1);  // con current_ nulo, el original pasa al primero
    return result;
}

std::string Inventory::deleteItem(const std::string& id) {
    if (empty()) return "";
    Item* item = find(id);
    if (!item) return "";
    current_ = item;
    return deleteCurrentItem();
}

std::string Inventory::deleteCurrentItem() {
    if (empty() || !current()) return "";
    std::unique_ptr<Item> removed = removeCurrentItem();
    return removed ? "Deleted " + removed->name() : "";
}

void Inventory::transferInventory(Inventory& source) {
    if (&source == this) return;
    std::vector<std::unique_ptr<Item>> moving = std::move(source.items_);
    source.items_.clear();
    source.current_ = nullptr;
    for (auto& item : moving) {
        if (item->count() > 0) addItem(std::move(item));
    }
}

int Inventory::toggleLight(Character& user) {
    const bool before = user.currentLight() != nullptr;
    if (equippedItem(ItemType::Light, user)) unequipItem(ItemType::Light, user);
    else autoEquipItem(ItemType::Light, user);  // autoEquipLight
    const bool after = user.currentLight() != nullptr;
    return before == after ? 0 : (after ? 1 : -1);
}

void Inventory::transferAllLootableItems(Inventory& target) {
    if (&target == this) return;
    std::vector<Item*> list;
    for (auto& item : items_) {
        if (item->count() > 0 && item->isLootable()) list.push_back(item.get());
    }
    for (Item* item : list) {
        setCurrent(item);
        target.addItem(removeCurrentItemStack());
    }
}

void Inventory::transferInventoryAndClearUser(Inventory& source) {
    if (&source == this) return;
    source.clearAllUsers();
    transferInventory(source);
}

void Inventory::dropAllLootableItems(Inventory& target, Random& random, int goldDropBonus) {
    if (&target == this) return;
    std::vector<Item*> list;
    for (auto& item : items_) {
        if (item->count() <= 0 || !item->isLootable()) continue;
        // Item.TestLootChance
        const ItemType t = item->type();
        bool loot = item->isUnique() || item->isQuestItem() || t == ItemType::Key || t == ItemType::Misc || t == ItemType::Book ||
                    t == ItemType::Ammo || item->magicLevel() >= 2;
        if (!loot) loot = random.range(0, 100) < (item->powerLevel() + item->magicLevel()) * 10;
        if (loot) {
            list.push_back(item.get());
            continue;
        }
        // getGoldLootEquivalent
        const float worth = static_cast<float>(item->value() * item->count());
        if (worth == 0.0f) continue;
        float top = worth / 5.0f;
        if (top < 1.0f) top = 1.0f;
        const float amount = random.rangeFloat(worth / 10.0f, top);
        target.addMoney(static_cast<int>(std::nearbyint(amount * (1.0f + static_cast<float>(goldDropBonus) / 100.0f))));
    }
    for (Item* item : list) {
        setCurrent(item);
        std::unique_ptr<Item> taken = removeCurrentItemStack();
        if (taken) target.addItem(std::move(taken));
    }
}

void Inventory::clearAllUsers() {
    for (auto& item : items_) item->clearUser();
}

void Inventory::checkIntegrity() {
    std::vector<std::pair<Item*, int>> fix;
    for (auto& item : items_) {
        if (!item->isStackable() && item->count() > 1) {
            logError("Objetos no apilables apilados: %s", item->id().c_str());
            fix.emplace_back(item.get(), item->count() - 1);
        }
    }
    for (auto& [item, extra] : fix) {
        item->setCount(1);
        addItem(item->id(), extra);
    }
}

void Inventory::clearNewAdditions() {
    for (auto& item : items_) item->clearNewAddition();
}

int Inventory::money() const {
    const Item* m = find("Money");
    return m && m->isMoney() ? m->count() : 0;
}

int Inventory::addMoney(int amount) {
    if (amount == 0) return 0;
    Item* m = find("Money");
    if (!m || !m->isMoney()) {
        addItem(factory_.money());
        m = find("Money");
    }
    return m ? m->addCount(amount) : 0;
}

ActionResult Inventory::equip(Character& user) {
    Item* item = current();
    if (!item) return {};
    ActionResult legal = user.isItemLegalToEquip(*item, true);
    if (!legal.success) return legal;
    clearAllCompetingItems(user);
    item->setUser(&user);
    return {true, true, "Equipped " + item->name(), ""};
}

void Inventory::clearAllCompetingItems(Character& user) {
    if (empty()) return;
    Item* item = current();
    for (auto& other : items_) {
        if (other->testUser(&user) && item && other->competesForSlot(*item)) other->clearUser();
    }
}

void Inventory::autoEquipItem(ItemType type, Character& user) {
    for (auto& item : items_) {
        if (item->isType(type) && !item->hasUser()) {
            current_ = item.get();
            equip(user);
            break;
        }
    }
}

void Inventory::autoEquip(Character& user) {
    for (ItemType t : {ItemType::Armor, ItemType::MeleeWeapon, ItemType::RangedWeapon, ItemType::Clothing,
                       ItemType::Headwear, ItemType::Light, ItemType::Shield, ItemType::Ammo, ItemType::Ring,
                       ItemType::Necklace, ItemType::Idle}) {
        autoEquipItem(t, user);
    }
}

void Inventory::unequipCurrentItem() {
    if (Item* item = current()) item->clearUser();
}

void Inventory::unequipItem(ItemType type, Character& user) {
    while (Item* item = equippedItem(type, user)) item->clearUser();
}

Item* Inventory::equippedItem(ItemType type, const Character& user) const {
    for (const auto& item : items_) {
        if (item->isType(type) && item->testUser(&user)) return item.get();
    }
    return nullptr;
}

void Inventory::moveOwnedItemsTo(const Character& owner, Inventory& target) {
    // Inventory.removeOwnedItems: lo que usa ese personaje pasa al otro inventario.
    for (Item* item : listOfOwnedItems(owner)) {
        if (item == current_) current_ = nullptr;
        if (std::unique_ptr<Item> taken = take(item)) target.add(std::move(taken));
    }
}

std::vector<Item*> Inventory::listOfOwnedItems(const Character& owner) const {
    std::vector<Item*> list;
    for (const auto& item : items_) {
        if (item->testUser(&owner)) list.push_back(item.get());
    }
    if (!owner.preferredAmmoId().empty()) {
        if (Item* ammo = find(owner.preferredAmmoId())) list.push_back(ammo);
    }
    return list;
}

std::vector<Item*> Inventory::listByType(const std::vector<ItemType>& types, bool includeEquipped) const {
    std::vector<Item*> list;
    for (const auto& item : items_) {
        const bool typeOk = types.empty() || std::find(types.begin(), types.end(), item->type()) != types.end();
        if (typeOk && (includeEquipped || !item->hasUser())) list.push_back(item.get());
    }
    return list;
}

ActionResult Inventory::useCurrentItem(Character& user) {
    Item* item = current();
    if (!item) return {false, false, "No item available", ""};
    ActionResult result{false, false, item->name() + " cannot be used like this.", ""};
    if (item->type() == ItemType::Tome) return user.learnSpellFromTome(*item, *this);  // ItemSpellTome.useItem
    if (item->isUseable()) audio::playSound(item->useSound());  // ItemUseable.useItem: playUseSound
    if (item->isUseable()) {
        // ItemUseable.useItem: se gasta (los consumibles), su script "use" y sus efectos sobre quien lo usa.
        // (Se copia todo antes: al gastarlo el objeto puede desaparecer.)
        const bool destroy = item->destroyOnUse();
        const std::string name = item->name();
        const std::string trigger = item->useTrigger();
        const std::vector<std::string> effects = item->useEffects();
        if (item->type() == ItemType::Book) user.openBook(item->def() ? item->def()->content : "");  // ItemBook: PopUpBook
        if (destroy) deleteCurrentItem();  // DataControl.deleteCurrentItem
        user.runUseTrigger(trigger);
        user.receiveEffects(effects);
        if (destroy) return {true, true, "Consumed 1 " + name, ""};  // ItemConsumable (el objeto ya no se toca)
        result = {true, true, "Used " + name, ""};
    }
    if (item->isEquipable()) {
        if (item->type() == ItemType::Ammo) {
            if (user.preferredAmmoId() == item->id()) {
                user.setPreferredAmmo("");
                user.updateItemSlot();
                result = {true, true, "Unequipped " + item->name(), ""};
            } else {
                result = equip(user);
            }
        } else if (item->testUser(&user)) {
            unequipCurrentItem();
            result = {true, true, "Unequipped " + item->name(), ""};
        } else {
            result = equip(user);
        }
    }
    return result;
}

std::string Inventory::useVerb(const Character& user) {
    Item* item = current();
    return item ? item->useVerb(&user) : "...";
}

bool Inventory::hasItemOfType(const std::string& typeName) const {
    for (const auto& item : items_) {
        if (item->isType(typeName)) return true;
    }
    return false;
}

int Inventory::itemCount(const std::string& id) const {
    int n = 0;
    for (const auto& item : items_) {
        if (item->id() == id) n += item->count();
    }
    return n;
}

float Inventory::weight() const {
    float w = 0.0f;
    for (const auto& item : items_) w += item->weight();
    return w;
}

std::string Inventory::currentItemNameAndAmount() {
    Item* item = current();
    return item ? item->nameAndAmount() : "";
}

std::string Inventory::printGold() const {
    return std::string(tags::kGrayLight) + "Gold:" + tags::kClose + " " + std::to_string(money()) + " GP";
}

std::string Inventory::printCountList() const {
    if (empty()) return "Empty";
    // createCountDictionary: por nombre, en el orden en que aparecen.
    std::vector<std::pair<std::string, int>> counts;
    for (const auto& item : items_) {
        if (item->count() <= 0 || item->id() == "Money") continue;
        auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& e) { return e.first == item->name(); });
        if (it != counts.end()) it->second += item->count();
        else counts.emplace_back(item->name(), item->count());
    }
    std::string s;
    for (const auto& [name, n] : counts) {
        s += std::string(tags::kYellow) + " " + name + (n > 1 ? " (" + std::to_string(n) + ")" : "") + tags::kClose + "\n";
    }
    if (money() > 0) s += printGold();
    return s;
}

std::string Inventory::pickedUpBark() {
    if (empty()) return "Nothing here.";
    if (size() == 1) {
        Item* item = current();
        std::string s = "Picked up: " + item->name();
        if (item->count() > 1) s += " (" + std::to_string(item->count()) + ")";
        return s;
    }
    return "Picked up some items.";
}

std::string Inventory::printComparativeItemStats(const Character* c) {
    Item* item = current();
    return item ? "\n" + item->printComparativeStats(c) : "";
}

// =============================================================================================
// ItemFactory

std::unique_ptr<Item> ItemFactory::instantiate(const std::string& id) {
    if (id.empty()) return nullptr;
    const ItemDef* def = data_.item(id);
    if (!def) {
        logError("No existe el objeto %s", id.c_str());
        return nullptr;
    }
    if (!def->valid) return nullptr;
    if (def->unique) {
        // El original devuelve el objeto único que ya existe (y lo avisa como error); aquí no se duplica.
        if (uniques_.count(def->id)) {
            logError("Objeto único ya creado: %s", id.c_str());
            return nullptr;
        }
        uniques_.insert(def->id);
    }
    return std::make_unique<Item>(data_, def);
}

std::vector<std::string> ItemFactory::randomItemIds(const std::string& type, int minRarity, int maxRarity, int minMagic,
                                                    int maxMagic, int count) {
    // GameData.getRandomItemIdList
    std::vector<std::string> result;
    if (type.empty()) return result;
    std::vector<std::string> pool = data_.searchItems(type, minRarity, maxRarity, minMagic, maxMagic);
    if (pool.empty()) return result;
    for (int i = 0; i < count; ++i) {
        if (pool.empty()) break;
        const int index = random_.range(0, static_cast<int>(pool.size()));
        result.push_back(pool[static_cast<size_t>(index)]);
        if (static_cast<int>(pool.size()) >= count - i) pool.erase(pool.begin() + index);
    }
    return result;
}

bool ItemFactory::applyLoadout(const std::string& loadoutId, Inventory& inventory) {
    // GameData.applyLoadoutData + LoadoutBuilder: primero todos los objetos fijos, luego los de al azar y el oro.
    if (loadoutId.empty()) return false;
    const LoadoutDef* loadout = data_.loadout(loadoutId);
    if (!loadout) {
        logError("No existe el equipo %s", loadoutId.c_str());
        return false;
    }
    auto add = [&](const std::string& itemId) {
        if (auto item = instantiate(itemId)) inventory.addItem(std::move(item));
        else logError("Objeto %s mal escrito en el equipo %s", itemId.c_str(), loadoutId.c_str());
    };
    auto iterations = [&](int min, int max) { return random_.range(min, max + 1); };
    const bool deluxe = data_.isDeluxeEdition();  // MainControl.isDeluxeEdition
    std::vector<const LoadoutDef::Entry*> entries;
    for (const auto& e : loadout->entries) {
        if (deluxe || !e.deluxeEdition) entries.push_back(&e);
    }
    for (const LoadoutDef::Entry* e : entries) {  // SetEntry.addItems
        const std::vector<std::string>* list = &e->setItems;
        if (!(random_.range(0, 100) < e->setChance)) list = &e->altSetItems;
        if (list->empty()) continue;
        if (e->randomizeSet) {
            const std::string itemId = (*list)[static_cast<size_t>(random_.range(0, static_cast<int>(list->size())))];
            const int n = iterations(e->setMin, e->setMax);
            for (int i = 0; i < n; ++i) add(itemId);
        } else {
            for (const std::string& itemId : *list) {
                const int n = iterations(e->setMin, e->setMax);
                for (int i = 0; i < n; ++i) add(itemId);
            }
        }
    }
    for (const LoadoutDef::Entry* e : entries) {  // DynamicEntry.addItems
        if (!(random_.range(0, 100) < e->dynamicChance) || e->itemTypes.empty()) continue;
        const int types = static_cast<int>(e->itemTypes.size());
        if (e->randomizeDynamic) {
            const int n = iterations(e->dynamicMin, e->dynamicMax);
            for (int i = 0; i < n; ++i) {
                const std::string& type = e->itemTypes[static_cast<size_t>(random_.range(0, types))];
                for (const std::string& itemId : randomItemIds(type, e->minRarity, e->maxRarity, e->minMagic, e->maxMagic, 1)) {
                    add(itemId);
                }
            }
        } else {
            const std::string& type = e->itemTypes[static_cast<size_t>(random_.range(0, types))];
            const std::vector<std::string> ids = randomItemIds(type, e->minRarity, e->maxRarity, e->minMagic, e->maxMagic, 1);
            const int n = iterations(e->dynamicMin, e->dynamicMax);
            for (int i = 0; i < n; ++i) {
                for (const std::string& itemId : ids) add(itemId);
            }
        }
    }
    inventory.addMoney(random_.range(loadout->minGold, loadout->maxGold));  // Random.Range(int, int): sin el máximo
    return true;
}

}  // namespace skald
