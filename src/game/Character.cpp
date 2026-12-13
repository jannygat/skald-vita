#include "game/Audio.h"
#include "game/Store.h"
#include "game/Character.h"

#include "core/Random.h"

#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Descriptions.h"
#include "game/TextTools.h"

namespace skald {

namespace {

constexpr int kLevelIncrement = 500;  // XpContainer.LEVEL_INCREMENTOR

// CharacterAttributes.initialize: listas de atributos, en el mismo orden (también el de la ficha).
struct ListSpec {
    const char* name;
    const char* title;  // AttributeList.getName / getDescription de cada clase de lista
    const char* description;
    std::vector<const char*> ids;
};
const std::vector<ListSpec>& attributeSpecs() {
    static const std::vector<ListSpec> specs = {
        {"Primary Attributes", "Primary Stats", "The major, defining attributes for the character. These influence most other attributes in the game.", {"ATT_Strength", "ATT_Agility", "ATT_Fortitude", "ATT_Intellect", "ATT_Presence"}},
        {"Secondary Attributes", "Secondary Stats", "Secondary attributes that tend to vary during play.", {"ATT_Vitality", "ATT_Wounds"}},
        {"Skills", "Skills", "Skills are derived from primary attributes and are used to perform most non-combat tasks in the game.", {"ATT_Stealth", "ATT_Thievery", "ATT_Survival", "ATT_Lore", "ATT_Diplomacy", "ATT_Athletics",
                    "ATT_Awareness", "ATT_Crafting", "ATT_Healing"}},
        {"Combat Attributes", "Combat Stats", "Derived attributes that are used during combat.", {"ATT_Initiative", "ATT_Melee", "ATT_Ranged", "ATT_Critical", "ATT_DamageBonus"}},
        {"Defences", "Defences", "Defences are used to defend against attacks and negative effects.", {"ATT_Dodge", "ATT_Will", "ATT_Toughness"}},
        {"Damage Bonus", "Damage Bonuses", "Bonuses to specific damage-types.", {"ATT_DmgCreaturesAbominations", "ATT_DmgCreaturesAnimals", "ATT_DmgCreaturesUndead",
                          "ATT_DmgCreaturesVermin", "ATT_DmgGeneralMagic", "ATT_DmgGeneralMelee", "ATT_DmgGeneralRanged",
                          "ATT_DmgGeneralUnarmed", "ATT_DmgTypeAcid", "ATT_DmgTypeCold", "ATT_DmgTypeCorruption",
                          "ATT_DmgTypeFire", "ATT_DmgTypeKinetic", "ATT_DmgTypePiercing", "ATT_DmgTypeSlashing",
                          "ATT_DmgTypeBlunt", "ATT_DmgTypeSublime", "ATT_DmgWeaponAxes", "ATT_DmgWeaponBows",
                          "ATT_DmgWeaponClubs", "ATT_DmgWeaponHeavy", "ATT_DmgWeaponLight", "ATT_DmgWeaponMedium",
                          "ATT_DmgWeaponSwords", "ATT_DmgWeaponPolearms"}},
        {"Armor Bonus", "Armor Bonuses", "Bonuses when wearing different types of armor.", {"ATT_ArmEncHeavy", "ATT_ArmEncLight", "ATT_ArmEncMedium", "ATT_ArmDodgeUnarmored", "ATT_ArmEncMage",
                         "ATT_ArmDodgeShield"}},
        {"Hit Bonus", "To Hit Bonuses", "Bonuses to hit using specic weapons and against specific targets.", {"ATT_HitCombatManeuvers", "ATT_HitCreaturesAbominations", "ATT_HitCreaturesAnimals",
                       "ATT_HitCreaturesUndead", "ATT_HitCreaturesVermin", "ATT_HitWeaponAxes", "ATT_HitWeaponBows",
                       "ATT_HitWeaponClubs", "ATT_HitWeaponHeavy", "ATT_HitWeaponLight", "ATT_HitWeaponMedium",
                       "ATT_HitWeaponPolearms", "ATT_HitWeaponSwords", "ATT_HitWeaponUnarmed", "ATT_CriticalBonusAxes",
                       "ATT_CriticalBonusSwords", "ATT_CriticalBonusClubs", "ATT_CriticalBonusBows",
                       "ATT_CriticalBonusUnarmed", "ATT_CriticalBonusLight"}},
        {"Damage Resistance", "Damage Resistances", "Resistances to specific damage-types.", {"ATT_ResEnergyCorruption", "ATT_ResEnergyElectric", "ATT_ResEnergyFire", "ATT_ResEnergyKinetic",
                               "ATT_ResEnergySublime", "ATT_ResEnergyAcid", "ATT_ResEnergyCold", "ATT_ResEnergyPsychic",
                               "ATT_ResPhysicalBlunt", "ATT_ResPhysicalPiercing", "ATT_ResPhysicalSlashing",
                               "ATT_ResAnyNonMagical", "ATT_ResAnyPhysical", "ATT_ResAnyEnergy", "ATT_ResAnyMagic"}},
        {"Condition Resistance", "Condition Resistances", "Resistances to specific conditions.", {"ATT_ResConditionCriticalHits", "ATT_ResConditionBlindness", "ATT_ResConditionConfusion",
                                  "ATT_ResConditionDisease", "ATT_ResConditionPoison", "ATT_ResConditionPanic",
                                  "ATT_ResConditionSleep", "ATT_ResConditionDeafness", "ATT_ResConditionParalysis",
                                  "ATT_ResConditionInsanity", "ATT_ResConditionCharmed", "ATT_ResConditionSilenced",
                                  "ATT_ResConditionImmobilized"}},
        {"Secondary Combat Attributes", "Secondary Combat Stats", "Secondary combat stats are not derived from the primary attributes. Instead they are typically modified by feats.", {"ATT_Backstab", "ATT_Movement", "ATT_Soak", "ATT_Attacks", "ATT_ChargeBonus",
                                         "ATT_FlankingBonus", "ATT_Retribution", "ATT_Regeneration", "ATT_DefendBonus",
                                         "ATT_PhalanxBonus", "ATT_ArrowRecoveryChance", "ATT_CarryWeightBonus",
                                         "ATT_XPBonus", "ATT_GoldDropBonus"}},
        {"Magic Schools", "Magic Schools", "The Schools of Magic. The value of this attribute indicates the maximum tier of spell from that school the character may cast.", {"ATT_SpellListAir", "ATT_SpellListBody", "ATT_SpellListEarth", "ATT_SpellListFire",
                           "ATT_SpellListMind", "ATT_SpellListNature", "ATT_SpellListSpirit", "ATT_SpellListBardic"}},
        {"Magical Attributes", "Magical Attributes", "Attributes involved in spell-casting.", {"ATT_Attunement", "ATT_SpellAptitude", "ATT_SpellRadiusAura", "ATT_SpellRadiusLine",
                                "ATT_SpellRadiusSphere", "ATT_SpellMaxCascade"}},
    };
    return specs;
}

int roundToInt(float v) { return static_cast<int>(std::nearbyint(v)); }  // Mathf.RoundToInt

}  // namespace

int Character::Feat::maxRank() const {
    int best = 0;
    for (const FeatTierDef& tier : def->tiers) best = tier.rank > best ? tier.rank : best;
    return best;
}

Character::Character(const GameData& data, CharacterServices& services, const CharacterDef& def)
    : data_(data), services_(services), def_(&def), animations_(data, def.drawClothing) {
    // new Character(npcRawData)
    id_ = def.id;
    name_ = def.title;  // (el original lo pasa por processString; los nombres de los datos no llevan scripts)
    male_ = def.male;
    developmentPoints_ = data_.startingDP();
    ownInventory_ = services_.itemFactory().makeInventory();  // dynamicData.inventory = new Inventory()
    inventory_ = ownInventory_.get();
    createAttributes();
    look_ = defaultCharacterLook(data_, def);  // CharacterLooksControl (lo cambian los paquetes de aspecto)
    setRank("ATT_Strength", def.strength);
    setRank("ATT_Agility", def.agility);
    setRank("ATT_Fortitude", def.fortitude);
    setRank("ATT_Intellect", def.intellect);
    setRank("ATT_Presence", def.presence);
    setRank("ATT_Movement", def.combatMoves);
    restoreAllFull();
    addRace(def.race);
    addClass(def.classKit);
    addBackground(def.background);
    hostile_ = def.hostile;
    afraid_ = def.afraid;
    alert_ = def.alert;
    setAsleep(def.asleep);
    setMoveMode(def.moveMode);
    // Facciones (su equipo y su aspecto) y luego los paquetes de aspecto propios.
    for (const std::string& faction : def.factions) addFactionMembership(faction);
    for (const std::string& pack : def.appearancePacks) applyAppearancePack(data_, look_, pack);
    portraitId_ = look_.portraitId;
    setBaseAnimation(look_.baseAnimation);  // applyApperancePack -> setBaseAnimation(idleAnim)
    addFeats(def.feats);
    addAbilities(def.abilities);
    for (const std::string& spell : def.spells) addSpell(spell);
    for (const std::string& loadout : def.loadouts) applyLoadout(loadout);
    inventory_->autoEquip(*this);
    // La animación del objeto de reposo (bastón, cesta…).
    if (const Item* idle = idleItem()) {
        if (idle->def() && !idle->def()->idleItemAnimation.empty()) animations_.set(animations_.idleItem, idle->def()->idleItemAnimation);
    }
    if (def.level > 1) addLevel(def.level - 1);
    else autoDistributeFeatsIfApplicable();
    restoreAllFull();
    if (visualRandom().range(0, 100) < 50) setFacing(3);  // la mitad empieza mirando a la izquierda
}

// ---------------------------------------------------------------------------------------------
// Atributos

void Character::createAttributes() {
    for (const ListSpec& spec : attributeSpecs()) {
        AttributeList list{spec.name, spec.title, spec.description, {}};
        for (const char* id : spec.ids) list.attributes.push_back(addAttribute(id));
        lists_.push_back(std::move(list));
    }
    // setExternalAttributeData: la raíz de cada atributo es un atributo primario.
    for (Attribute& a : attributes_) {
        if (!a.def || a.def->rootAbility.empty()) continue;
        for (int primary : lists_[0].attributes) {
            if (attributes_[static_cast<size_t>(primary)].id == a.def->rootAbility) a.root = primary;
        }
    }
}

int Character::addAttribute(const std::string& id) {
    // createAttributeFromRawData: rangos y factor de nivel de los datos.
    auto it = attributeIndex_.find(id);
    if (it != attributeIndex_.end()) return it->second;
    Attribute a;
    a.id = id;
    a.def = data_.attribute(id);
    if (a.def) {
        a.ranks = static_cast<short>(a.def->ranks);
        a.levelFactor = a.def->levelFactor;
    }
    const int index = static_cast<int>(attributes_.size());
    attributes_.push_back(std::move(a));
    attributeIndex_[id] = index;
    return index;
}

int Character::findAttribute(const std::string& id) const {
    auto it = attributeIndex_.find(id);
    return it == attributeIndex_.end() ? -1 : it->second;
}

std::string Character::mainAttributeId() const {
    // CharacterClass.getCoreAttributeId: el de la clase o, si no tiene, el de su arquetipo.
    if (class_ && !class_->mainAttribute.empty()) return class_->mainAttribute;
    if (archetype_) return archetype_->mainAttribute;
    return "";
}

int Character::coreAttributeValue() const {
    const std::string id = mainAttributeId();
    return id.empty() ? 0 : currentValue(id);
}

int Character::rootAbilitySum(int index) const {
    // Attribute.getRootAbilitySum
    const Attribute& a = attributes_[static_cast<size_t>(index)];
    int root = 0;
    if (a.def && a.def->usesPrimaryAsRoot) {
        root = roundToInt(static_cast<float>(coreAttributeValue()) * a.def->rootFactor);
    } else if (a.root >= 0) {
        root = roundToInt(static_cast<float>(currentValue(a.root)) * (a.def ? a.def->rootFactor : 1.0f));
    }
    return root < 0 ? 0 : root;
}

int Character::levelBonus(int index) const {
    // Attribute.getLevelBonus: (int)(nivel * factor)
    return static_cast<int>(static_cast<float>(level_) * attributes_[static_cast<size_t>(index)].levelFactor);
}

int Character::abilityBonus(int index) const { return passiveModifier(attributes_[static_cast<size_t>(index)].id); }

int Character::equipmentModifier(int index, int which) const {
    // Attribute.getArmorEncumberance / getHelmet… / getGlove… / getShoe… (en negativo) y getOutfitModifier.
    const AttributeDef* def = attributes_[static_cast<size_t>(index)].def;
    if (!def) return 0;
    switch (which) {
        case 0: return def->countArmor ? -armorEncumbrance() : 0;
        case 1: return def->countHelmet ? -helmetEncumbrance() : 0;
        case 2: return def->countGlove ? -gloveEncumbrance() : 0;
        case 3: return def->countShoe ? -shoeEncumbrance() : 0;
        default: return def->countOutfit ? clothingReactionModifier() : 0;
    }
}

int Character::staticMaxValue(int index) const {
    if (index < 0) return 0;
    const Attribute& a = attributes_[static_cast<size_t>(index)];
    int total = a.ranks + rootAbilitySum(index) + levelBonus(index) + abilityBonus(index);
    if (a.def && (a.def->countArmor || a.def->countHelmet || a.def->countGlove || a.def->countShoe || a.def->countOutfit)) {
        for (int which = 0; which < 5; ++which) total += equipmentModifier(index, which);
    }
    return total;
}

int Character::maxValue(int index) const {
    // Attribute.getMaxValue = estático + estados (getConditionBonus).
    if (index < 0) return 0;
    if (conditions_.empty()) return staticMaxValue(index);
    return staticMaxValue(index) + conditionModifier(attributes_[static_cast<size_t>(index)].id);
}

std::string Character::attributeName(int index) const {
    if (index < 0) return "";
    const Attribute& a = attributes_[static_cast<size_t>(index)];
    return a.def && !a.def->title.empty() ? a.def->title : a.id;
}

std::string Character::printAttributeValue(int index) const {
    const int current = currentValue(index);
    const int max = maxValue(index);
    const int staticMax = staticMaxValue(index);
    std::string s = std::to_string(current);
    if (current != max && current <= max) s += "/" + std::to_string(max);
    if (max > staticMax) s += " (+)";
    else if (max < staticMax) s += " (-)";
    return s;
}

std::string Character::attributeDescription(int index) const {
    // Attribute.getDescription (AppendLine = "\n").
    const Attribute& a = attributes_[static_cast<size_t>(index)];
    const AttributeDef* def = a.def;
    std::string s;
    if (def) s += def->description;
    s += "\n\n";
    if (def && (def->countArmor || def->countHelmet || def->countGlove || def->countShoe)) {
        std::vector<std::string> list;
        if (def->countArmor) list.push_back("Armor");
        if (def->countHelmet) list.push_back("Headwear");
        if (def->countGlove) list.push_back("Gloves");
        if (def->countShoe) list.push_back("Footwear");
        s += "Counts encumberance from " + text::listLineWithAnd(list) + ".\n\n\n";
    }
    auto line = [&](const std::string& name, const std::string& value) { s += text::nameValuePair(name, value) + "\n"; };
    if (a.ranks != 0) line("Ranks", std::to_string(a.ranks));
    if (a.drain != 0) line("Drain", text::plusMinus(static_cast<int>(a.drain)));
    if (const int v = abilityBonus(index)) line("Abilities", text::plusMinus(v));
    if (const int v = conditions_.empty() ? 0 : conditionModifier(attributes_[static_cast<size_t>(index)].id)) {
        line("Conditions", text::plusMinus(v));
    }
    static const char* const kEquipment[5] = {"Armor Enc.", "Helmet Enc.", "Glove Enc.", "Shoe Enc.", "Outfit Mod."};
    for (int which = 0; which < 5; ++which) {
        if (const int v = equipmentModifier(index, which)) line(kEquipment[which], text::plusMinus(v));
    }
    if (def && def->usesPrimaryAsRoot) {
        line(attributeName(findAttribute(mainAttributeId())), text::plusMinus(rootAbilitySum(index)));
    } else if (a.root >= 0) {
        line(attributeName(a.root), text::plusMinus(rootAbilitySum(index)));
    }
    if (a.levelFactor != 0.0f) line("Level", text::plusMinus(levelBonus(index)));
    const int max = maxValue(index);
    const int uncapped = max + a.drain;
    const int minimum = def ? def->minValue : 0;
    const bool atMax = currentValue(index) == max;
    if (atMax || uncapped < minimum || minimum > max) line("TOTAL", " " + std::to_string(uncapped));
    else line("TOTAL", " " + std::to_string(uncapped) + " / " + std::to_string(max));
    if (uncapped < minimum) line("MIN. LEGAL", " " + std::to_string(minimum));
    // Los atributos que dependen de este (influences), en el orden en que se crearon.
    std::string influences;
    for (const Attribute& other : attributes_) {
        if (other.root == index) influences += std::string(tags::kYellow) + (other.def ? other.def->title : other.id) + tags::kClose + ", ";
    }
    if (!influences.empty()) s += "\n\nThis attribute influences: " + text::removeTrailingComma(influences);
    return s;
}

int Character::currentValue(int index) const {
    if (index < 0) return 0;
    const Attribute& a = attributes_[static_cast<size_t>(index)];
    const int value = maxValue(index) + a.drain;
    const int minimum = a.def ? a.def->minValue : 0;
    return value < minimum ? minimum : value;
}

int Character::maxValue(const std::string& id) const { return maxValue(findAttribute(id)); }
int Character::currentValue(const std::string& id) const { return currentValue(findAttribute(id)); }

int Character::rank(const std::string& id) const {
    const int index = findAttribute(id);
    return index < 0 ? 0 : attributes_[static_cast<size_t>(index)].ranks;
}

void Character::setRank(const std::string& id, int value) {
    const int index = findAttribute(id);
    if (index >= 0) attributes_[static_cast<size_t>(index)].ranks = static_cast<short>(value);
}

void Character::addToRank(const std::string& id, int value) {
    // Attribute.addToRank: además deja el atributo (y los que dependen de él) al máximo.
    const int index = findAttribute(id);
    if (index < 0) return;
    attributes_[static_cast<size_t>(index)].ranks = static_cast<short>(attributes_[static_cast<size_t>(index)].ranks + value);
    attributes_[static_cast<size_t>(index)].drain = 0;
    for (Attribute& a : attributes_) {
        if (a.root == index) a.drain = 0;
    }
}

void Character::setCurrentValue(const std::string& id, int value) {
    // Attribute.setCurrentValue: el gasto nunca es positivo ni deja el valor bajo su mínimo.
    const int index = findAttribute(id);
    if (index < 0) return;
    Attribute& a = attributes_[static_cast<size_t>(index)];
    const int max = maxValue(index);
    int drain = static_cast<short>(value - max);
    const int minimum = a.def ? a.def->minValue : 0;
    if (max + drain < minimum) drain = minimum - max;
    if (drain > 0) drain = 0;
    a.drain = static_cast<short>(drain);
}

void Character::addToCurrentValue(const std::string& id, int value) { setCurrentValue(id, currentValue(id) + value); }

void Character::setLevelFactor(const std::string& id, float value) {
    const int index = findAttribute(id);
    if (index >= 0) attributes_[static_cast<size_t>(index)].levelFactor = value;
}

void Character::restoreAllFull() {
    // restoreAllFull -> resetAllAttributesToAbsoluteMax (también a los muertos del grupo) y, a los PJ, se les
    // quitan los estados que se curan descansando.
    if (isDead() && !pc_) return;
    for (Attribute& a : attributes_) a.drain = 0;
    if (pc_) clearRestConditions();
}

void Character::restoreAllPartially(float degree) {
    // CharacterAttributes.restoreRestAttributesPartially (Attribute.restoreAttributePartially) y los estados.
    if (isDead() && !pc_) return;
    degree = degree > 1.0f ? 1.0f : (degree < 0.0f ? 0.0f : degree);
    for (const char* id : {"ATT_Vitality", "ATT_Wounds", "ATT_Attunement"}) {
        const int index = findAttribute(id);
        if (index < 0) continue;
        const int target = static_cast<int>(std::nearbyint(static_cast<float>(maxValue(index)) * degree));
        if (target > currentValue(index)) setCurrentValue(id, target);
    }
    if (pc_) clearRestConditions();
}

int Character::passiveModifier(const std::string& attributeId) const {
    int total = 0;
    for (const AbilityDef* ability : passive_) {
        for (const std::string& bonus : ability->bonusAttributes) {
            if (bonus == attributeId) {
                total += ability->bonusMagnitude;
                break;
            }
        }
        for (const std::string& penalty : ability->penaltyAttributes) {
            if (penalty == attributeId) {
                total -= ability->penaltyMagnitude;
                break;
            }
        }
    }
    return total;
}

// ---------------------------------------------------------------------------------------------
// Nivel y experiencia

bool Character::hasReachedLevelCap() const { return (pc_ || isRecruitable()) && level_ >= data_.levelCap(); }

int Character::addPercentageXPToNextLevel(int percentage) {
    const int xp = static_cast<int>(std::nearbyint(static_cast<float>(nextLevel_) * (static_cast<float>(percentage) / 100.0f)));
    addXp(xp);
    return xp;
}

std::string Character::addXp(int xp) {
    const int bonus = currentValue("ATT_XPBonus");
    if (bonus > 0) xp += roundToInt(static_cast<float>(xp) * (static_cast<float>(bonus) / 100.0f));
    // XpContainer.addXp
    int gained = 0;
    if (!hasReachedLevelCap()) {
        currentXp_ += xp;
        totalXp_ += xp;
        while (currentXp_ >= nextLevel_) {
            currentXp_ -= nextLevel_;
            addLevelDontLevelUp(1);
        }
        gained = xp;
    }
    services_.bark(*this, "+" + std::to_string(gained) + "XP!", CharacterServices::BarkKind::Positive);
    return std::to_string(gained);
}

void Character::addLevelDontLevelUp(int levels) {
    // XpContainer.addLevel
    for (int i = 0; i < levels; ++i) {
        if (hasReachedLevelCap()) break;
        nextLevel_ += kLevelIncrement;
        ++level_;
        ++levelUps_;
    }
}

void Character::addLevel(int levels) {
    addLevelDontLevelUp(levels);
    levelUp();
}

int Character::levelUpVitality() const {
    // CharacterClass.getLevelUpVitality: la clase más su arquetipo.
    return (class_ ? class_->levelUpHP : 0) + (archetype_ ? archetype_->levelUpHP : 0);
}

int Character::levelUpAttunement() const { return (class_ ? class_->levelUpSP : 0) + (archetype_ ? archetype_->levelUpSP : 0); }

std::string Character::levelUp() {
    const int count = levelUps_;
    levelUps_ = 0;
    adjustLevelFactorForHPAndATT();
    addDevelopmentPoints(data_.levelUpDP() * count);
    autoDistributeFeatsIfApplicable();
    restoreAllFull();
    std::string text = "<color=#75CEC8>+" + std::to_string(levelUpVitality() * count) + " Vitality</color>";
    const int attunement = levelUpAttunement() * count;
    if (attunement > 0) text += "<color=#75CEC8>\n+" + std::to_string(attunement) + " Attunement</color>";
    // (Mensajes de nivel de stringListData "LevelUpMessage": con los menús.)
    return text + "\n\nYou live to fight another day!";
}

void Character::adjustLevelFactorForHPAndATT() {
    setLevelFactor("ATT_Vitality", static_cast<float>(levelUpVitality()));
    setLevelFactor("ATT_Attunement", static_cast<float>(levelUpAttunement()));
}

void Character::autoDistributeFeatsIfApplicable() {
    // Los que no se pueden reclutar reparten solos sus puntos de desarrollo entre sus dotes (FeatContainer.autoLevel).
    if (isRecruitable()) return;
    if (pc_) logError("%s es del grupo pero no se puede reclutar", id_.c_str());
    int points = developmentPoints_;
    developmentPoints_ = 0;
    auto addAbsoluteRank = [this](Feat& feat, int ranks) {
        for (int i = 0; i < ranks; ++i) applyFeatTiers(feat, ++feat.rank);
    };
    for (Feat& feat : feats_) {
        if (points <= 0) break;
        const int open = feat.openRanks();
        if (open <= 0) continue;
        if (open >= points) {
            addAbsoluteRank(feat, points);
            break;
        }
        addAbsoluteRank(feat, open);
        points -= open;
    }
}

// ---------------------------------------------------------------------------------------------
// Raza, clase, trasfondo, dotes y habilidades

void Character::applyFeature(const FeatureDef& feature) {
    // CharacterFeature.applyData
    for (const std::string& loadout : feature.loadouts) applyLoadout(loadout);
    for (const std::string& pack : feature.appearancePacks) applyAppearancePack(data_, look_, pack);
    addFeats(feature.feats);
    for (const std::string& spell : feature.spells) addSpell(spell);
    addAbilities(feature.abilities);
    addDevelopmentPoints(feature.bonusDP);
}

void Character::clearAllCharacterData() {
    attributes_.clear();
    attributeIndex_.clear();
    lists_.clear();
    createAttributes();
    spells_.clear();
    passive_.clear();
    other_.clear();
    feats_.clear();
    spellsToLearn_.clear();
    flags_.clear();
    developmentPoints_ = data_.startingDP();
    class_ = archetype_ = nullptr;
    addRace("RAC_Human");
    background_ = nullptr;
}

void Character::clearAttributes(int strength, int agility, int fortitude, int intellect, int presence) {
    // CharacterAttributes.clearAllSkillAndPrimaryRanks + setAttributeRank + restoreAllAttributes.
    for (int list : {0, 2}) {
        for (int index : lists_[static_cast<size_t>(list)].attributes) attributes_[static_cast<size_t>(index)].ranks = 0;
    }
    setRank("ATT_Strength", strength);
    setRank("ATT_Agility", agility);
    setRank("ATT_Fortitude", fortitude);
    setRank("ATT_Intellect", intellect);
    setRank("ATT_Presence", presence);
    for (Attribute& a : attributes_) a.drain = 0;
}

void Character::resetMovementStat() {
    setRank("ATT_Movement", def_->combatMoves);
    setCurrentValue("ATT_Movement", def_->combatMoves);
}

void Character::addRace(const std::string& id) {
    race_ = data_.raceDef(id);
    if (!race_) return;
    applyFeature(*race_);
    addToRank("ATT_Wounds", race_->startingWounds);  // CharacterRace.applyData
}

void Character::addClass(const std::string& id) {
    class_ = data_.classDef(id);
    if (!class_) return;
    archetype_ = class_->archetype.empty() ? nullptr : data_.classDef(class_->archetype);
    if (archetype_) applyFeature(*archetype_);  // CharacterClass.applyData: primero el arquetipo
    applyFeature(*class_);
    adjustLevelFactorForHPAndATT();
    restoreAllFull();
}

void Character::addBackground(const std::string& id) {
    background_ = data_.backgroundDef(id);
    if (background_) applyFeature(*background_);
}

void Character::addFeats(const std::vector<std::string>& ids) {
    for (const std::string& id : ids) addFeat(id);
}

void Character::addFeat(const std::string& id) {
    // FeatContainer.createFeat: sin duplicados y con rango 0 (se compran con puntos de desarrollo).
    for (const Feat& f : feats_) {
        if (f.def->id == id) {
            logError("Dote duplicada: %s", id.c_str());
            return;
        }
    }
    const FeatDef* def = data_.feat(id);
    if (!def) return;
    Feat feat;
    feat.def = def;
    feats_.push_back(feat);
}

void Character::applyFeatTiers(Feat& feat, int newRank, bool addDefaultSpell) {
    // Feat.applyAttributeIfValid + FeatTier.apply: el escalón de ese rango da sus habilidades y, si lo compra
    // el jugador, la elección de hechizos nuevos de su escuela (si no, los hechizos por defecto).
    for (const FeatTierDef& tier : feat.def->tiers) {
        if (tier.rank != newRank) continue;
        addAbilities(tier.abilities);
        if (addDefaultSpell) {
            for (const std::string& spell : tier.spells) addSpell(spell);
        } else if (!tier.spellSchool.empty() && tier.spellsAdded != 0) {
            if (pc_) {
                addSpellsToLearn(tier.spellSchool, currentValue(tier.spellSchool), tier.spellsAdded);
            } else {
                logError("Elegir hechizos para alguien que no es del grupo: %s", id_.c_str());
                for (const std::string& spell : tier.spells) addSpell(spell);
            }
        }
    }
}

void Character::addSpellsToLearn(const std::string& school, int tier, int number) {
    // NewSpellsToLearnContainer.addSpellEntry: se juntan los de la misma escuela y nivel.
    for (SpellsToLearn& entry : spellsToLearn_) {
        if (entry.school == school && entry.tier == tier) {
            entry.number += number;
            return;
        }
    }
    spellsToLearn_.push_back({school, tier, number});
}

std::vector<Character::SpellsToLearn> Character::takeSpellsToLearn() {
    std::vector<SpellsToLearn> list;
    list.swap(spellsToLearn_);
    return list;
}

int Character::Feat::currentTierLevel() const {
    int count = 0;
    for (const FeatTierDef& tier : def->tiers) {
        if (totalRank() >= tier.rank) ++count;
    }
    return count;
}

std::vector<int> Character::Feat::tierLevels() const {
    std::vector<int> levels;
    int used = 0;
    for (const FeatTierDef& tier : def->tiers) {
        levels.push_back(tier.rank - used);
        used += levels.back();
    }
    return levels;
}

bool Character::isPrerequisiteFeatUnlocked(const std::string& id) const {
    if (id.empty()) return true;
    for (const Feat& feat : feats_) {
        if (feat.def->id == id && feat.currentTierLevel() > 0) return true;
    }
    return false;
}

void Character::updateFeatLegality() {
    // FeatContainer.updateFeatsLegality: sin la dote previa (al menos un escalón) o sin el nivel, la dote se
    // bloquea y devuelve uno de sus rangos sin confirmar.
    for (Feat& feat : feats_) {
        feat.legalLevel = feat.legalPrereq = true;
        if (!isPrerequisiteFeatUnlocked(feat.def->prereqFeat)) {
            feat.legalPrereq = false;
            addDevelopmentPoints(subtractPossibleRank(feat));
        } else if (level_ < feat.def->prereqLevel) {
            feat.legalLevel = false;
            addDevelopmentPoints(subtractPossibleRank(feat));
        }
    }
}

int Character::addPossibleRank(Feat& feat) {
    if (!feat.isLegal() || !feat.canMoreRanksBePlaced()) return 0;
    ++feat.possible;
    return 1;
}

int Character::subtractPossibleRank(Feat& feat) {
    if (feat.possible == 0) return 0;
    --feat.possible;
    return 1;
}

void Character::finalizeFeatPurchases() {
    // Feat.finalizeRanks
    for (Feat& feat : feats_) {
        if (feat.possible < 1) continue;
        for (int i = 0; i < feat.possible; ++i) applyFeatTiers(feat, ++feat.rank, false);
        feat.possible = 0;
    }
}

int Character::resetFeatRanks() {
    int total = 0;
    for (Feat& feat : feats_) {
        total += feat.possible;
        feat.possible = 0;
    }
    return total;
}

bool Character::hasPossibleFeatRanks() const {
    for (const Feat& feat : feats_) {
        if (feat.possible > 0) return true;
    }
    return false;
}

std::string Character::featLegalityMessage(const Feat& feat) const {
    if (!feat.canMoreRanksBePlaced()) return "Cannot place Rank: The maximum number of ranks have been placed for this Feat!";
    std::string s = "This Feat cannot be bought yet:";
    if (!feat.legalLevel) s += "\n\n-Character must be at least level " + std::to_string(feat.def->prereqLevel);
    if (!feat.legalPrereq) s += "\n\n-Character must be at least tier 1 in the feat " + text::upper(describe::featName(data_, feat.def->prereqFeat));
    return s;
}

std::string Character::printDevelopmentPoints() const {
    return std::string(tags::kGrayLight) + "Ranks to Distribute:" + tags::kClose + " " + std::to_string(developmentPoints_);
}

void Character::addAbilities(const std::vector<std::string>& ids) {
    for (const std::string& id : ids) addAbility(id);
}

bool Character::hasAbility(const std::string& id) const {
    for (const AbilityDef* a : passive_) {
        if (a->id == id) return true;
    }
    for (const AbilityDef* a : other_) {
        if (a->id == id) return true;
    }
    return false;
}

void Character::addAbility(const std::string& id) {
    const AbilityDef* ability = data_.ability(id);
    if (!ability) return;
    if (ability->kind == AbilityKind::Spell) {
        addSpell(id);
        return;
    }
    // AbilityContainer.addAbility: las pasivas se acumulan; las demás, una sola vez.
    if (ability->kind == AbilityKind::Passive) {
        passive_.push_back(ability);
    } else {
        if (hasAbility(id)) return;
        other_.push_back(ability);
    }
    // Ability.applyAbility: su script con el personaje como "caller" y, si es del grupo, un aviso.
    services_.runScriptAs(*this, ability->getTrigger);
    if (pc_) services_.bark(*this, "Added Ability: " + ability->title, CharacterServices::BarkKind::Positive);
}

bool Character::hasSpell(const std::string& id) const {
    return std::find(spells_.begin(), spells_.end(), id) != spells_.end();
}

std::vector<const AbilityDef*> Character::sortedSpells() const {
    // SpellList.sortList: un grupo por primera escuela (en el orden en que aparecen; los que no tienen escuela
    // se quedan fuera) y, dentro, sortListAlphabetically (solo mira la primera letra).
    std::vector<std::string> schools;
    std::vector<std::vector<const AbilityDef*>> groups;
    for (const std::string& id : spells_) {
        const AbilityDef* spell = data_.ability(id);
        if (!spell || spell->school.empty()) continue;
        const std::string& key = spell->school.front();
        size_t g = 0;
        while (g < schools.size() && schools[g] != key) ++g;
        if (g == schools.size()) {
            schools.push_back(key);
            groups.emplace_back();
        }
        groups[g].push_back(spell);
    }
    auto initial = [](const AbilityDef* a) {
        const std::string n = a->title.empty() ? (a->id.empty() ? std::string("0") : a->id) : a->title;
        return static_cast<unsigned char>(n[0]);
    };
    std::vector<const AbilityDef*> result;
    for (const auto& group : groups) {
        std::vector<const AbilityDef*> sorted;
        for (const AbilityDef* spell : group) {
            if (sorted.empty()) {
                sorted.push_back(spell);
                continue;
            }
            for (size_t i = 0; i < sorted.size(); ++i) {
                if (initial(spell) < initial(sorted[i])) {
                    sorted.insert(sorted.begin() + static_cast<long>(i), spell);
                    break;
                }
                if (i == sorted.size() - 1) {
                    sorted.push_back(spell);
                    break;
                }
            }
        }
        result.insert(result.end(), sorted.begin(), sorted.end());
    }
    return result;
}

std::vector<const AbilityDef*> Character::abilitiesOfKind(AbilityKind kind) const {
    if (kind == AbilityKind::Passive) return passive_;
    std::vector<const AbilityDef*> list;
    for (const AbilityDef* a : other_) {
        if (a->kind == kind) list.push_back(a);
    }
    return list;
}

void Character::addSpell(const std::string& id) {
    for (const std::string& s : spells_) {
        if (s == id) return;
    }
    spells_.push_back(id);
}

// ---------------------------------------------------------------------------------------------
// Inventario y equipo

void Character::applyLoadout(const std::string& loadoutId) {
    if (inventory_) services_.itemFactory().applyLoadout(loadoutId, *inventory_);
}

void Character::setInventory(Inventory* inventory) {
    inventory_ = inventory;
    if (pc_ && inventory_) inventory_->activateNewAdditionTagging();
    updateItemSlot();
}

Item* Character::slotItem(ItemType type) const {
    // ItemSlots.populateFromInventory: si hubiera dos del mismo tipo, se queda el último.
    if (!inventory_) return nullptr;
    Item* found = nullptr;
    for (const auto& item : inventory_->items()) {
        if (item->isType(type) && item->testUser(this)) found = item.get();
    }
    return found;
}

void Character::hideCharacter() {
    if (hidden_) return;
    audio::playSound("StealthActivate1");
    hidden_ = true;
}

void Character::toggleMeleeWeapon() {
    if (preferMeleeWeapon_) return;
    preferMeleeWeapon_ = true;
    if (Item* weapon = currentMeleeWeapon()) audio::playSound(weapon->useSound());  // playUseSound
}

void Character::toggleRangedWeapon() {
    if (!preferMeleeWeapon_) return;
    preferMeleeWeapon_ = false;
    if (Item* weapon = currentRangedWeapon()) audio::playSound(weapon->useSound());
}

Item* Character::currentWeapon() const {
    if (!preferMeleeWeapon_) {
        if (Item* ranged = currentRangedWeapon()) return ranged;
    }
    return currentMeleeWeapon();
}

Item* Character::currentShieldIfInHand() const {
    if (Item* weapon = currentWeapon(); weapon && weapon->isTwoHanded()) return nullptr;
    return slotItem(ItemType::Shield);
}

Item* Character::currentAmmo() const {
    // SlotAmmo: la munición preferida, la lleve quien la lleve.
    if (!inventory_ || preferredAmmo_.empty()) return nullptr;
    Item* ammo = inventory_->find(preferredAmmo_);
    return ammo && ammo->isType(ItemType::Ammo) ? ammo : nullptr;
}

void Character::updateItemSlot() {
    if (!visual_.model) return;
    visual_.model->setEquipment(modelEquipment());
}

CharacterModel::Equipment Character::modelEquipment() const {
    // Lo que el modelo por piezas dibuja de lo que lleva puesto (Character.getModelTexture).
    CharacterModel::Equipment e;
    if (const Item* c = currentClothing()) {
        const ItemDef& d = *c->def();
        e.hasClothing = true;
        e.clothing.torso = c->clothingPath("torsos/", d.torsoModel);
        e.clothing.legs = c->clothingPath("legs/", d.legsModel);
        e.clothing.arms = c->clothingPath("arms/", d.armsModel);
        e.clothing.cloak = c->clothingPath("cloaks/", d.cloakModel);
    }
    if (const Item* a = currentArmor()) {
        e.armor = a->modelPath();
        e.armorDetailColor = a->primaryColor();
        e.armorColor = a->secondaryColor();
    }
    if (const Item* h = currentHeadwear()) {
        e.headwear = h->modelPath();
        e.hasHeadwear = true;
        e.hideHair = h->hidesHair();
        e.hideBeard = h->hidesBeard();
    }
    if (const Item* w = currentWeapon()) {
        e.weaponDetailColor = w->primaryColor();
        e.weaponMetalColor = w->secondaryColor();
        e.weapon = w->modelPath();
        e.hasWeapon = true;
        e.weaponTwoHanded = w->isTwoHanded();
        e.weaponRanged = w->isRangedWeapon();
    }
    if (const Item* s = currentShieldIfInHand()) {
        e.shield = s->modelPath();
        e.hasShield = true;
        e.shieldBackX = s->backXOffset();
        e.shieldBackY = s->backYOffset();
    }
    if (const Item* l = currentLight()) {
        e.light = l->modelPath();
        e.hasLight = true;
    }
    return e;
}

ActionResult Character::isItemLegalToEquip(const Item& item, bool addPopup) const {
    if (!pc_) return {false, true, "", ""};
    // CharacterClass: lo que permiten la clase y su arquetipo (CharacterFeature.updateAllowedItems).
    auto allows = [&](std::vector<std::string> FeatureDef::*list, const std::string& value) {
        for (const FeatureDef* f : {class_, archetype_}) {
            if (!f) continue;
            const auto& l = f->*list;
            if (std::find(l.begin(), l.end(), value) != l.end()) return true;
        }
        return false;
    };
    auto fail = [&](const std::string& text) {
        if (addPopup) services_.addPopUpOK(text);
        return ActionResult{true, false, text, ""};
    };
    if (!class_) return {false, true, "", ""};
    switch (item.type()) {
        case ItemType::MeleeWeapon:
        case ItemType::RangedWeapon: {
            const std::string weight = item.weightCategory(), kind = item.weaponType();
            if (weight == "Heavy" && !allows(&FeatureDef::allowedWeaponWeights, "Heavy")) return fail("Heavy Weapons can't be equipped by this Class.");
            if (weight == "Medium" && !allows(&FeatureDef::allowedWeaponWeights, "Medium")) return fail("Medium Weapons can't be equipped by this Class.");
            if (weight == "Light" && !allows(&FeatureDef::allowedWeaponWeights, "Light")) return fail("Light Weapons can't be equipped by this Class.");
            if (kind == "Blade" && !allows(&FeatureDef::allowedWeaponTypes, "Blade")) return fail("Blades can't be equipped by this Class.");
            if (kind == "Axe" && !allows(&FeatureDef::allowedWeaponTypes, "Axe")) return fail("Axes Weapons can't be equipped by this Class.");
            if (kind == "Bow" && !allows(&FeatureDef::allowedWeaponTypes, "Bow")) return fail("Bows can't be equipped by this Class.");
            if (kind == "Club" && !allows(&FeatureDef::allowedWeaponTypes, "Club")) return fail("Clubs Weapons can't be equipped by this Class.");
            return {true, true, "", ""};
        }
        case ItemType::Armor: {
            const std::string weight = item.weightCategory();
            if (weight == "Heavy" && !allows(&FeatureDef::allowedArmors, "Heavy")) return fail("Heavy Armor can't be equipped by this Class.");
            if (weight == "Medium" && !allows(&FeatureDef::allowedArmors, "Medium")) return fail("Medium Armor can't be equipped by this Class.");
            if (weight == "Light" && !allows(&FeatureDef::allowedArmors, "Light")) return fail("Light Armor can't be equipped by this Class.");
            return {true, true, "", ""};
        }
        default:
            return {false, true, "", ""};
    }
}

std::string Character::equip() {
    if (inventory_) inventory_->equip(*this);
    return "";
}

void Character::runItemUseTrigger(const Item& item) { services_.runScriptAs(*this, item.useTrigger()); }

// ---------------------------------------------------------------------------------------------
// Valores de combate de la ficha

bool Character::isWeaponRanged() const {
    const Item* weapon = currentWeapon();
    return weapon && weapon->isRangedWeapon();
}

bool Character::needsAmmo() const {
    const Item* weapon = currentWeapon();
    if (!weapon || !weapon->isRangedWeapon()) return false;
    std::string ammoType = weapon->def()->ammo;  // ItemRangedWeapon.getAmmoType (o el de su "parent")
    if (ammoType.empty()) {
        if (const ItemDef* parent = data_.item(weapon->def()->parent)) ammoType = parent->ammo;
    }
    return !ammoType.empty();
}

bool Character::hasAmmo() const {
    const Item* weapon = currentWeapon();
    const Item* ammo = currentAmmo();
    if (!weapon || !ammo || !weapon->isRangedWeapon()) return false;
    std::string ammoType = weapon->def()->ammo;
    if (ammoType.empty()) {
        if (const ItemDef* parent = data_.item(weapon->def()->parent)) ammoType = parent->ammo;
    }
    if (ammoType != ammo->def()->ammoType) return false;
    return inventory_ && inventory_->itemCount(ammo->id()) > 0;
}

int Character::attackSkill() const {
    NumericContainer c;
    adjustedAttackSkill(c);
    return c.total();
}

void Character::adjustedAttackSkill(NumericContainer& c) const {
    // Character.getAdjustedAttackSkill
    auto attribute = [&](const char* id) { c.add(attributeName(findAttribute(id)), currentValue(id)); };
    attribute(isWeaponRanged() ? "ATT_Ranged" : "ATT_Melee");
    const Item* weapon = currentWeapon();
    if (!weapon) {
        attribute("ATT_HitWeaponUnarmed");
        return;
    }
    c.add("Weapon Accuracy", weapon->hitBonus());
    if (needsAmmo() && hasAmmo()) c.add("Ammo Accuracy", currentAmmo()->hitBonus());
    const std::string type = weapon->weaponType();
    if (type == "Axe") attribute("ATT_HitWeaponAxes");
    if (type == "Blade") attribute("ATT_HitWeaponSwords");
    if (type == "Club") attribute("ATT_HitWeaponClubs");
    if (type == "Bow") attribute("ATT_HitWeaponBows");
    if (type == "Polearm") attribute("ATT_HitWeaponPolearms");
    if (weapon->isLightWeight()) attribute("ATT_HitWeaponLight");
    if (weapon->isMediumWeight()) attribute("ATT_HitWeaponMedium");
    if (weapon->isHeavyWeight()) attribute("ATT_HitWeaponHeavy");
}

int Character::weaponAndUnarmedDamageBonus(const AbilityDef* maneuver) const {
    // Character.calculateWeaponAndUnarmedDamageBonus (con la maniobra, su bonificador).
    int total = maneuver ? maneuver->damageBonus : 0;
    if (!isWeaponRanged()) total += currentValue("ATT_DamageBonus") + currentValue("ATT_DmgGeneralMelee") + chargeBonus();
    else total += currentValue("ATT_DmgGeneralRanged");
    const Item* weapon = currentWeapon();
    if (!weapon) return total + currentValue("ATT_DmgGeneralUnarmed");
    const std::string type = weapon->weaponType();
    if (type == "Axe") total += currentValue("ATT_DmgWeaponAxes");
    if (type == "Bow") total += currentValue("ATT_DmgWeaponBows");
    if (type == "Club") total += currentValue("ATT_DmgWeaponClubs");
    if (type == "Polearm") total += currentValue("ATT_DmgWeaponPolearms");
    if (type == "Blade") total += currentValue("ATT_DmgWeaponSwords");
    if (weapon->isLightWeight()) total += currentValue("ATT_DmgWeaponLight");
    if (weapon->isMediumWeight()) total += currentValue("ATT_DmgWeaponMedium");
    if (weapon->isHeavyWeight()) total += currentValue("ATT_DmgWeaponHeavy");
    const std::vector<std::string> damage = weapon->damageTypes();
    auto has = [&](const char* t) { return std::find(damage.begin(), damage.end(), t) != damage.end(); };
    if (has("Piercing")) total += currentValue("ATT_DmgTypePiercing");
    if (has("Blunt")) total += currentValue("ATT_DmgTypeBlunt");
    if (has("Slashing")) total += currentValue("ATT_DmgTypeSlashing");
    return total;
}

std::string Character::damageRange() const {
    // printDamageRange: calculateMinimalDamage - calculateMaxDamage
    const int bonus = weaponAndUnarmedDamageBonus();
    const Item* weapon = currentWeapon();
    int lo = 1, hi = 1 + bonus;
    if (weapon) {
        const bool ammo = needsAmmo() && hasAmmo();
        lo = weapon->minDamage() + bonus + (ammo ? currentAmmo()->minDamage() : 0);
        hi = weapon->maxDamage() + bonus + (ammo ? currentAmmo()->maxDamage() : 0);
    }
    return std::to_string(lo) + "-" + std::to_string(hi);
}

int Character::soak() const {
    int total = 0;
    for (const Item* item : {currentArmor(), currentHeadwear(), currentFootwear(), currentGloves()}) {
        if (item) total += item->soak();
    }
    return total + currentValue("ATT_Soak");
}

std::string Character::soakString() const {
    const int s = soak();
    return s == 0 ? "0" : "0-" + std::to_string(s);
}

int Character::dodge() const { return dodgeSkill(); }

int Character::armorEncumbrance() const {
    const Item* armor = currentArmor();
    if (!armor) return 0;
    int enc = armor->encumbrance();
    if (armor->isHeavyWeight()) enc -= currentValue("ATT_ArmEncHeavy");
    else if (armor->isMediumWeight()) enc -= currentValue("ATT_ArmEncMedium");
    else if (armor->isLightWeight()) enc -= currentValue("ATT_ArmEncLight");
    return enc < 0 ? 0 : enc;
}

std::vector<std::string> Character::damageTypes() const {
    if (const Item* weapon = currentWeapon()) return weapon->damageTypes();
    return def_->unarmedDamageType;
}

int Character::helmetEncumbrance() const {
    const Item* item = currentHeadwear();
    return item ? item->encumbrance() : 0;
}

int Character::shoeEncumbrance() const {
    const Item* item = currentFootwear();
    return item ? item->encumbrance() : 0;
}

int Character::gloveEncumbrance() const {
    const Item* item = currentGloves();
    return item ? item->encumbrance() : 0;
}

int Character::clothingReactionModifier() const {
    const Item* item = currentClothing();
    return item ? item->reactionBonus() : 0;
}

int Character::carryingCapacity() const {
    const int base = 20 + currentValue("ATT_CarryWeightBonus");
    const int strength = currentValue("ATT_Strength");
    return strength <= 0 ? base : base + strength * 30;
}

std::string Character::printInventorySummary() const {
    auto soft = [](const std::string& name, const std::string& value) {
        return text::addColor(name, tags::kGrayLight) + tags::kAttributeValue + value + tags::kClose;
    };
    std::string s = text::nameValuePair("To Hit", text::plusMinus(attackSkill())) + "\n";
    s += soft("Damage", damageRange()) + "\n";
    s += soft("Soak", soakString()) + "\n";
    s += text::nameValuePair("Dodge", text::plusMinus(dodge())) + "\n";
    const int enc = armorEncumbrance();
    s += text::nameValuePair("Encumb.", enc != 0 ? "-" + std::to_string(enc) : std::to_string(enc)) + "\n";
    return s;
}

// ---------------------------------------------------------------------------------------------
// Listas de la ficha

DataList Character::listOfInfoObjects(int list, bool onlyNonZero) const {
    // AttributeList.getListOfInfoObjects / getListOfInfoObjectsIfNonZero
    const AttributeList& l = lists_[static_cast<size_t>(list)];
    DataList result(l.title, l.description);
    bool any = false;
    for (int index : l.attributes) {
        if (onlyNonZero && currentValue(index) == 0) continue;
        appendAttributeToList(result, index);
        any = true;
    }
    if (onlyNonZero && !any) result.addEntry("Empty", "--Empty--", "", "This list will only show entries with non-zero values.");
    return result;
}

void Character::appendAttributeToList(DataList& list, int index) const {
    if (index < 0) return;
    list.addEntry(attributes_[static_cast<size_t>(index)].id, attributeName(index), printAttributeValue(index), attributeDescription(index));
}

DataList Character::listOfPrimaryAttributes() const { return listOfInfoObjects(0, false); }
DataList Character::listOfSkills() const { return listOfInfoObjects(2, false); }
DataList Character::listOfCombatStats() const { return listOfInfoObjects(3, false); }
DataList Character::listOfDefences() const { return listOfInfoObjects(4, false); }
DataList Character::listOfSpellSchools() const { return listOfInfoObjects(11, true); }
DataList Character::listOfMagicAttributes() const { return listOfInfoObjects(12, true); }

DataList Character::listOfSecondaryAttributes() const {
    // CharacterAttributes.getInfoListOfSecondaryAttributes: con la sintonía (de los atributos mágicos).
    DataList list = listOfInfoObjects(1, false);
    appendAttributeToList(list, findAttribute("ATT_Attunement"));
    return list;
}

DataList Character::listOfConditions() const {
    // ConditionContainer.getDataList (los estados llegarán con el combate).
    DataList list("Active Conditions", "The conditions that currently affects this character.");
    list.addEntry("CONDITION", "-Empty-", "", "No conditions are currently active.");
    return list;
}

std::string Character::className() const { return class_ ? class_->title : ""; }

std::string Character::inspectDescription() const {
    if (!isSpotted() && !isPC()) return "It's too dark to make out anything!";
    const std::string gray = tags::kGrayLight;
    const std::string close = tags::kClose;
    std::string s = std::string(tags::kHeader) + text::upper(name_) + tags::kHeaderClose;
    s += "\nLvl. " + std::to_string(level_);
    if (!className().empty() && className() != "Unknown") s += " " + className();
    const std::string race = race_ ? race_->title : "";
    if (!race.empty() && race != "Unknown") s += " (" + race + ")";
    // FactionControl.printFactions: sus facciones o "Unaligned".
    std::string factions;
    for (const FactionState* f : factions_) factions += f->def->title + ", ";
    factions = factions.empty() ? "Unaligned" : text::removeTrailingComma(factions);
    s += "\n " + gray + factions + close;
    if (isHostile()) s += std::string(" ") + tags::kRedLight + "(Hostile)" + close;
    // printStatusString
    std::string status;
    if (isDead()) {
        status = "Knocked Out";
    } else {
        if (!isAlert()) status += "Not Alert, ";
        if (isFlanked()) status += "Flanked, ";
        if (isFlatFooted()) status += "Flat-Footed, ";
        status = text::removeTrailingComma(status);
    }
    if (status.empty()) status = "Ready";
    s += gray + "\n\nStatus:" + close + " " + status;
    s += "\n\n" + text::nameValuePair("To Hit", text::plusMinus(attackSkill()));
    s += "\n" + text::nameValuePair("Damage", damageRange());
    s += "\n\n" + text::nameValuePair("Vitality", std::to_string(vitality()));
    s += "\n" + text::nameValuePair("Wounds", std::to_string(wounds()));
    s += "\n" + text::nameValuePair("Soak", soakString());
    s += "\n\n" + text::nameValuePair("Dodge", text::plusMinus(dodge()));
    s += "\n" + text::nameValuePair("Will.", text::plusMinus(currentValue("ATT_Will")));
    s += "\n" + text::nameValuePair("Tough.", text::plusMinus(currentValue("ATT_Toughness")));
    s += "\n\n" + text::nameValuePair("Move/Atc", std::to_string(remainingCombatMoves()) + "/" + std::to_string(remainingAttacks()));
    if (cooldown() > 0) s += "\n" + text::nameValuePair("Cooldown", std::to_string(cooldown()));
    std::string conditions;  // ConditionContainer.printListSingleLine
    for (const ConditionDef* c : conditions_) conditions += c->title + ", ";
    conditions = text::removeTrailingComma(conditions);
    if (!conditions.empty()) s += "\n\n" + gray + "CONDITIONS" + close + "\n" + conditions;
    // printImmunityList / printResistanceList / printVulnerabilityList: estados y luego daño (abreviaturas).
    auto listOf = [&](int (*test)(int)) {
        auto part = [&](int list) {
            std::string t;
            for (int index : lists_[static_cast<size_t>(list)].attributes) {
                if (!test(currentValue(index))) continue;
                const Attribute& a = attributes_[static_cast<size_t>(index)];
                t += (a.def && !a.def->abbreviation.empty() ? a.def->abbreviation : attributeName(index)) + ", ";
            }
            return text::removeTrailingComma(t);
        };
        std::string t = part(9);  // Condition Resistance
        if (!t.empty()) t += ", ";
        return t + part(8);       // Damage Resistance
    };
    const std::string immunities = listOf([](int v) { return v >= 100 ? 1 : 0; });
    const std::string resistances = listOf([](int v) { return v > 0 && v < 100 ? 1 : 0; });
    const std::string vulnerabilities = listOf([](int v) { return v < 0 ? 1 : 0; });
    if (!immunities.empty()) s += "\n\n" + gray + "IMMUNITIES" + close + "\n" + immunities;
    if (!resistances.empty()) s += "\n\n" + gray + "RESISTANCES" + close + "\n" + resistances;
    if (!vulnerabilities.empty()) s += "\n\n" + gray + "VULNERABILITIES" + close + "\n" + vulnerabilities;
    std::string maneuvers;
    for (const AbilityDef* a : abilitiesOfKind(AbilityKind::Maneuver)) maneuvers += (a->title.empty() ? a->id : a->title) + ", ";
    maneuvers = text::removeTrailingComma(maneuvers);
    if (!maneuvers.empty()) s += "\n\n" + gray + "ABILITIES" + close + "\n" + maneuvers;
    std::string spells;
    for (const std::string& id : spells_) {
        const AbilityDef* a = data_.ability(id);
        spells += (a && !a->title.empty() ? a->title : id) + ", ";
    }
    spells = text::removeTrailingComma(spells);
    if (!spells.empty()) s += "\n\n" + gray + "SPELLS" + close + "\n" + spells;
    return s;
}

std::string Character::printNameLevelClass() const { return name_ + ", Level " + std::to_string(level_) + " " + className(); }

DataList Character::infoListOfDescriptors() const {
    // Character.getInfoListOfDescriptors
    DataList list;
    const std::string yellow = tags::kYellow;
    const std::string close = tags::kClose;
    list.addEntry("RACE", yellow + (male_ ? "Male" : "Female") + " " + (race_ ? race_->title : "") + close, "",
                  race_ ? describe::race(*race_) : "");
    list.addEntry("CLASS", yellow + className() + close, "", class_ ? describe::characterClass(data_, *class_) : "");
    if (background_) list.addEntry("BACKGROUND", yellow + background_->title + close, "", describe::background(data_, *background_));
    else list.addEntry("BACKGROUND", "-", "", "No background has been selected.");
    list.addEntry("LEVEL", yellow + "Level " + std::to_string(level_) + close, "", "The current level of this character.");
    if (hasReachedLevelCap()) {
        list.addEntry("XP", yellow + "Max Level" + close, "", "The character has reached the Level Cap and cannot advance further.");
    } else {
        list.addEntry("XP", yellow + std::to_string(xpToGo()) + " Xp To Go" + close, "",
                      "The amount of experience to go until the character levels up.");
    }
    return list;
}

}  // namespace skald
