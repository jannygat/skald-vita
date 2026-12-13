#include "game/Descriptions.h"

#include <algorithm>
#include <vector>

#include "game/TextTools.h"

namespace skald::describe {

std::string attributeName(const GameData& data, const std::string& id) {
    const AttributeDef* def = data.attribute(id);
    return def && !def->title.empty() ? def->title : id;
}

std::string attributeSuffix(const GameData& data, const std::string& id) {
    const AttributeDef* def = data.attribute(id);
    return def ? def->suffix : "";
}

std::string featName(const GameData& data, const std::string& id) {
    const FeatDef* def = data.feat(id);
    return def ? def->title : id;
}

const char* abilityType(const AbilityDef& ability) {
    switch (ability.kind) {
        case AbilityKind::Passive: return "Passive Ability";
        case AbilityKind::Maneuver: return "Maneuver";
        case AbilityKind::Spell: return "Spell";
        case AbilityKind::Triggered: return "Triggered Ability";
    }
    return "Ability";
}

std::string ability(const GameData& data, const AbilityDef& ability) {
    if (ability.kind != AbilityKind::Passive) return ability.description;
    // AbilityPassive.getDescription (las penalizaciones también llevan "+": así lo hace el original).
    std::string s;
    if (!ability.bonusAttributes.empty()) {
        for (const std::string& id : ability.bonusAttributes) {
            s += text::plusMinus(ability.bonusMagnitude) + attributeSuffix(data, id) + " " + attributeName(data, id) + "\n";
        }
    }
    if (!ability.penaltyAttributes.empty()) {
        if (!s.empty()) s += "\n";
        for (const std::string& id : ability.penaltyAttributes) {
            s += text::plusMinus(ability.penaltyMagnitude) + attributeSuffix(data, id) + " " + attributeName(data, id) + "\n";
        }
    }
    if (!ability.staticConditions.empty()) {
        if (!s.empty()) s += "\n";
        s += "Confers Conditions: ";
        for (const std::string& id : ability.staticConditions) s += attributeName(data, id) + ", ";
        s = text::removeTrailingComma(s);
    }
    if (!ability.description.empty()) {
        if (!s.empty()) s += "\n";
        s += ability.description;
    }
    return s;
}

namespace {

// CharacterFeature.getDescription
std::string featureBase(const FeatureDef& feature) {
    if (!feature.selectable) return "[This feature cannot be selected for now.]\n\n";
    return feature.description;
}

// CharacterFeature.updateAllowedItems: sin repetir, primero los de la clase y luego los de su arquetipo.
void mergeUnique(std::vector<std::string>& into, const std::vector<std::string>& from) {
    for (const std::string& s : from) {
        if (std::find(into.begin(), into.end(), s) == into.end()) into.push_back(s);
    }
}

}  // namespace

std::string race(const FeatureDef& race) { return featureBase(race); }

std::string background(const GameData& data, const FeatureDef& background) {
    std::string s = featureBase(background) + "\n";
    for (const std::string& id : background.abilities) {
        if (const AbilityDef* a = data.ability(id)) s += "\n" + ability(data, *a);
    }
    return s;
}

std::string characterClass(const GameData& data, const FeatureDef& cls) {
    if (!cls.selectable) return "";
    const FeatureDef* archetype = cls.archetype.empty() ? nullptr : data.classDef(cls.archetype);
    std::string s;
    // CharacterClassArchetype.setClassArchetype: el primero de los arquetipos cuyo nombre está en el id.
    if (archetype) {
        static const char* const kArchetypes[5] = {"Warrior", "Rogue", "Cleric", "Wanderer", "Magos"};
        const std::string id = text::upper(archetype->id);
        for (const char* name : kArchetypes) {
            if (id.find(text::upper(name)) != std::string::npos) {
                s += text::nameValuePair("Archetype", name);
                break;
            }
        }
    }
    if (!s.empty()) s += "\n\n";
    s += featureBase(cls);
    if (!s.empty()) s += "\n\n";
    // printCoreAttributes: el atributo principal de la clase o, si no tiene, el de su arquetipo.
    std::string core = cls.mainAttribute;
    if (core.empty() && archetype) core = archetype->mainAttribute;
    s += "The Main Attribute for this Class is " + attributeName(data, core) + ".";
    s += "\n\n" + text::nameValuePair("Start. DP", std::to_string(cls.bonusDP + data.startingDP()));
    const int hp = cls.levelUpHP + (archetype ? archetype->levelUpHP : 0);
    const int sp = cls.levelUpSP + (archetype ? archetype->levelUpSP : 0);
    s += "\n" + text::nameValuePair("HP/Lvl.", text::plusMinus(hp));
    s += "\n" + text::nameValuePair("Magic/Lvl.", text::plusMinus(sp));

    std::vector<std::string> armors = cls.allowedArmors, weights = cls.allowedWeaponWeights, types = cls.allowedWeaponTypes;
    if (archetype) {
        mergeUnique(armors, archetype->allowedArmors);
        mergeUnique(weights, archetype->allowedWeaponWeights);
        mergeUnique(types, archetype->allowedWeaponTypes);
    }
    // printAllowedArmor
    std::string armorText;
    if (armors.empty()) armorText = "May not wear armor.";
    else if (armors.size() == 3) armorText = "May use any armor.";
    else armorText = "May wear " + text::listLineWithAnd(armors) + " armor.";
    // printAllowedWeapons
    std::string weaponText;
    if (types.empty() || weights.empty()) {
        weaponText = "May not use weapons.";
    } else {
        const std::string w = weights.size() != 3 ? text::listLineWithAnd(weights) : "all";
        weaponText = "May use " + w + " weapons of type " + text::listLineWithAnd(types) + ".";
    }
    s += "\n\n" + std::string(tags::kGrayLight) + armorText + tags::kClose;
    s += "\n\n" + std::string(tags::kGrayLight) + weaponText + tags::kClose;
    return s;
}

std::string condition(const GameData& data, const ConditionDef& c) {
    const std::string gray = tags::kGrayLight, close = tags::kClose;
    const std::string nl(1, '\n');
    std::string text;
    if (!c.baseConditionsCaused.empty()) {
        std::string list;
        for (const std::string& b : c.baseConditionsCaused) list += "#" + b + ", ";
        text += gray + "Adds Status Tag:" + close + " " + text::removeTrailingComma(list) + nl + nl;
    }
    if (!c.primaryAffectedAttributes.empty()) {
        if (!text.empty()) text += nl;
        for (const std::string& a : c.primaryAffectedAttributes) text += text::plusMinus(c.primaryMagnitude) + " " + attributeName(data, a) + nl;
    }
    if (!c.secondaryAffectedAttributes.empty()) {
        if (!text.empty()) text += nl;
        for (const std::string& a : c.secondaryAffectedAttributes) {
            text += text::plusMinus(c.secondaryMagnitude) + " " + attributeName(data, a) + nl;
        }
    }
    if (!text.empty()) text += nl + nl;
    if (c.singleTurnEndOfTurn) {
        text += "Lasts until end of turn." + nl + nl;
    } else if (c.singleTurnStartOfTurn) {
        text += "Lasts until start of next turn." + nl + nl;
    } else if (c.chanceToSaveEachTurn) {
        if (!c.saveAttribute.empty()) {
            text += "Roll a successful " + attributeName(data, c.saveAttribute) + " Saving Throw vs DC " + std::to_string(c.saveDifficulty) +
                    " at end of each turn to remove." + nl + nl;
        }
    } else if (c.autoClearAtEndOfCombat) {
        text += "Lasts until end of combat." + nl + nl;
    } else if (c.restClears) {
        text += "Lasts until next rest." + nl + nl;
    }
    if (c.magicClears) text += "Can be removed by magic." + nl + nl;
    if (!c.description.empty() && !text.empty()) text += c.description;
    return gray + "[" + (c.isAdvantage ? "Positive Condition" : "Negative Condition") + "]" + close + nl + nl + text;
}

}  // namespace skald::describe
