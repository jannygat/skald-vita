#include "game/Abilities.h"

#include <algorithm>
#include <vector>

#include "game/Character.h"
#include "game/DataList.h"
#include "game/Descriptions.h"
#include "game/ItemIcons.h"
#include "game/TextTools.h"

namespace skald::abilities {

namespace {

Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

bool contains(const std::vector<std::string>& list, const char* value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

bool isActive(const AbilityDef& a) { return a.kind != AbilityKind::Passive; }

}  // namespace

// Effect.EffectDescription: lo que hacen los efectos de la lista, juntos.
std::string printEffects(const GameData& data, const std::vector<std::string>& effectIds) {
    bool removeFirstAid = false, removeMagical = false, removeRest = false, removePositive = false, removeNegative = false,
         removeAll = false;
    std::vector<std::string> added, addedRandom, removed, removedBase, damage, healing, attunement;
    int knockback = 0;
    for (const std::string& id : effectIds) {
        const EffectDef* e = data.effect(id);
        if (!e) continue;
        removeFirstAid = removeFirstAid || e->removeAllFirstAidConditions;
        removeMagical = removeMagical || e->removeAllMagicalConditions;
        removeRest = removeRest || e->removeAllRestClearsConditions;
        removePositive = removePositive || e->removeAllPositiveConditions;
        removeNegative = removeNegative || e->removeAllNegativeConditions;
        removeAll = removeAll || e->removeAllConditions;
        std::vector<std::string>& addTo = e->randomizeCondition ? addedRandom : added;
        addTo.insert(addTo.end(), e->addedConditions.begin(), e->addedConditions.end());
        removed.insert(removed.end(), e->removedConditions.begin(), e->removedConditions.end());
        removedBase.insert(removedBase.end(), e->removedBaseConditions.begin(), e->removedBaseConditions.end());
        std::string bonus;
        if (e->addNumericalBonus && !e->userAttribute.empty()) bonus = " (+" + describe::attributeName(data, e->userAttribute) + ")";
        if (e->maxDamage > 0) {
            std::string s = "Deals " + std::to_string(e->minDamage) + "-" + std::to_string(e->maxDamage) + bonus + " Damage";
            if (!e->damageTypes.empty()) s += " [" + text::listLine(e->damageTypes) + "]";
            damage.push_back(s);
        }
        if (e->maxHealing > 0) {
            healing.push_back("Heals " + std::to_string(e->minHealing) + "-" + std::to_string(e->maxHealing) + bonus + " Vitality\n\n");
        }
        if (e->maxAttunement > 0) {
            attunement.push_back("Restores " + std::to_string(e->minAttunement) + "-" + std::to_string(e->maxAttunement) + bonus +
                                 " Attunement\n\n");
        }
        knockback += e->knockback;
    }
    auto conditions = [&](const std::vector<std::string>& ids) {
        std::vector<std::string> names;
        for (const std::string& id : ids) names.push_back(data.conditionName(id));
        return text::listLine(names);
    };
    std::string s;
    if (removeFirstAid) s += "Removes all First-Aid dependent Conditions.\n\n";
    if (removeMagical) s += "Removes all magical Conditions.\n\n";
    if (removeRest) s += "Removes all Rest dependent Conditions.\n\n";
    if (removePositive) s += "Removes all Positive Conditions.\n\n";
    if (removeNegative) s += "Removes all Negative Conditions.\n\n";
    if (removeAll) s += "Removes all Conditions.\n\n";
    if (!added.empty()) s += (added.size() != 1 ? "Adds Conditions: " : "Adds Condition: ") + conditions(added) + "\n\n";
    if (!addedRandom.empty()) {
        s += (addedRandom.size() != 1 ? "Randomly Adds Conditions: " : "Randomly Adds Condition: ") + conditions(addedRandom) + "\n\n";
    }
    if (!removed.empty()) s += (removed.size() != 1 ? "Removes Conditions: " : "Removes Condition: ") + conditions(removed) + "\n\n";
    if (!removedBase.empty()) {
        s += (removedBase.size() != 1 ? "Removes Conditions with Tags: " : "Removes Conditions with Tag: ") +
             text::listLine(removedBase, "#") + "\n\n";
    }
    for (const std::string& d : damage) s += d + "\n\n";
    for (const std::string& h : healing) s += h + "\n\n";
    for (const std::string& a : attunement) s += a + "\n\n";
    if (knockback != 0) s += "Knocks opponent back " + std::to_string(knockback) + " squares.\n\n";
    while (!s.empty() && s.back() == '\n') s.pop_back();
    return s;
}

namespace {

// AbilityActive.printUseEffects / printSuccessEffects: los efectos y, si invoca criaturas, cuáles.
std::string printEffectsAndSummons(const GameData& data, const AbilityDef& a, const std::vector<std::string>& effects) {
    std::string s = printEffects(data, effects);
    if (!a.creatureSummoned.empty()) {
        if (!s.empty()) s += "\n\n";
        s += "Summons one of the following creatures in each target area tile: ";
        for (const std::string& id : a.creatureSummoned) {
            const CharacterDef* c = data.character(id);
            s += (c ? c->title : id) + ", ";
        }
        s = text::removeTrailingComma(s);
    }
    return s;
}

// "any opponent or ally" / "all allies"…
std::string targetsText(const AbilityDef& a, const char* both, const char* allies, const char* enemies, const char* none) {
    if (a.targetAllies && a.targetEnemies) return both;
    if (a.targetAllies) return allies;
    if (a.targetEnemies) return enemies;
    return none;
}

// AbilityActive.printEffectsHeader (y la de las maniobras basadas en un ataque).
std::string printEffectsHeader(const GameData& data, const AbilityDef& a) {
    const std::string& pattern = a.effectPattern;
    if (a.kind == AbilityKind::Maneuver && a.attackBased) {
        std::string s = "Executes an Attack ";
        std::vector<std::string> parts;
        if (a.toHitBonus != 0) parts.push_back("with " + text::plusMinus(a.toHitBonus) + " Accuracy");
        if (a.damageBonus != 0) parts.push_back("with " + text::plusMinus(a.damageBonus) + " bonus to Damage");
        if (a.armorPiercing) parts.push_back("that is Armor Piercing");
        if (a.autoCrit) parts.push_back("that automatically scores a Critical Hit if successful");
        s += text::listLineWithAnd(parts);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\n')) s.pop_back();  // removeTrailingWhiteSpace
        s += ".";
        if (a.successEffect.empty()) return s;
        if (pattern == "Melee") {
            s += " If the Attack is successful the following effects target the opponent:";
        } else {
            s += " If the Attack is successful the following effects trigger and target ";
            if (pattern == "Self") s += "the character themself.";
            else if (pattern == "Point") s += targetsText(a, "an opponent or ally", "an ally", "an opponent", "") + std::string(" anywhere on the battlefield.");
            else if (pattern == "Touch") s += targetsText(a, "an opponent or ally", "an ally", "an opponent", "") + std::string(" adjacent to the caster.");
            else if (pattern == "All") s += " all opponents and allies on the battlefield.";
            else if (pattern == "AllEnemies") s += " all opponents on the battlefield.";
            else if (pattern == "AllAllies") s += " all allies on the battlefield.";
            else s += targetsText(a, "all opponents and allies", "all allies", "all opponents", "") + " in the " + pattern + " target area.";
        }
        return s + "\n\n" + printEffectsAndSummons(data, a, a.successEffect);
    }
    std::string s = "Targets ";
    if (pattern == "Self") return s + "the character themself.";
    if (pattern == "Point") return s + targetsText(a, "any opponent or ally", "any ally", "any opponent", "any tile") + " anywhere on the battlefield.";
    if (pattern == "Touch" || pattern == "Melee") {
        return s + targetsText(a, "any opponent or ally", "any ally", "any opponent", "any tile") + " adjacent to the caster.";
    }
    if (pattern == "All") return s + "all opponents and allies on the battlefield.";
    if (pattern == "AllEnemies") return s + "all opponents on the battlefield.";
    if (pattern == "AllAllies") return s + "all allies on the battlefield.";
    return s + targetsText(a, "all opponents and allies", "all allies", "all opponents", "any tile") + " in the " + pattern + " target area.";
}

}  // namespace

std::string name(const AbilityDef& ability) { return ability.title.empty() ? ability.id : ability.title; }

int cascadeDC(const AbilityDef& spell) { return 10 + spell.tier * 2 + spell.cascadeDCMod; }

Image gridIcon(Assets& assets, const GameData& data, const AbilityDef& ability) {
    if (!ability.imagePath.empty()) {
        if (const Image* image = assets.image("images/guiicons/abilityicons/" + ability.imagePath)) return *image;
        return Image(16, 16);
    }
    const Image* base = assets.image("images/guiicons/abilityicons/ability1");
    Image icon = base ? *base : Image(16, 16);
    // gridIconBaseColor de cada tipo (los hechizos, según su primera escuela conocida).
    const char* textColor = "COL_Red";
    const char* highlight = "COL_RedLight";
    switch (ability.kind) {
        case AbilityKind::Passive: textColor = "COL_Cyan"; highlight = "COL_BlueLight"; break;
        case AbilityKind::Triggered: textColor = "COL_Yellow"; highlight = "COL_GrayLight"; break;
        case AbilityKind::Spell: {
            textColor = "COL_Green";
            highlight = "COL_GreenLight";
            static const char* const kSchools[9][3] = {
                {"ATT_SpellListAir", "COL_Cyan", "COL_White"},      {"ATT_SpellListFire", "COL_Yellow", "COL_RedLight"},
                {"ATT_SpellListEarth", "COL_BrownLight", "COL_GrayLight"}, {"ATT_SpellListWater", "COL_Blue", "COL_BlueLight"},
                {"ATT_SpellListNature", "COL_Green", "COL_GreenLight"}, {"ATT_SpellListBardic", "COL_Violet", "COL_BlueLight"},
                {"ATT_SpellListMind", "COL_GreenLight", "COL_Cyan"},  {"ATT_SpellListBody", "COL_RedLight", "COL_Violet"},
                {"ATT_SpellListSpirit", "COL_Yellow", "COL_White"},
            };
            bool found = false;
            for (const std::string& school : ability.school) {
                for (const auto& entry : kSchools) {
                    if (school == entry[0]) {
                        textColor = entry[1];
                        highlight = entry[2];
                        found = true;
                        break;
                    }
                }
                if (found) break;
            }
            break;
        }
        default: break;
    }
    buildGridIcon(assets, data.font("FON_TinyFont"), icon, 0, name(ability), colorOf(data, textColor, kWhite),
                  colorOf(data, highlight, kWhite));
    return icon;
}

std::string fullDescription(const GameData& data, const AbilityDef& a) {
    const std::string type = std::string(tags::kGrayLight) + "[" + describe::abilityType(a) + "]" + tags::kClose;
    if (!isActive(a)) return type + "\n\n" + describe::ability(data, a);  // BaseCharacterComponent.getFullDescription
    // AbilityActive.getFullDescription
    std::string s = type + "\n";
    // printCost
    if (a.kind == AbilityKind::Maneuver) {
        s += "\n" + text::nameValuePair("Cooldown", std::to_string(a.coolDownCost) + " turns");
    } else if (a.kind == AbilityKind::Triggered) {
        s += "\n";
    } else {
        s += "\n" + text::nameValuePair("Cost", std::to_string(a.useCost));
        const std::string resource = a.kind == AbilityKind::Spell ? "ATT_Attunement" : a.resourceType;
        if (!resource.empty()) s += " " + describe::attributeName(data, resource).substr(0, 3) + ".";
    }
    // printTimeCost
    if (a.kind == AbilityKind::Spell) s += "\n" + text::nameValuePair("Cascade", std::to_string(cascadeDC(a)));
    else if (a.kind == AbilityKind::Maneuver) s += "\n" + text::nameValuePair("Time Use", a.timeCost.empty() ? "FullRound" : a.timeCost);
    if (a.effectPattern == "Self") {
        s += text::nameValuePair("\nTargets", "Self");
    } else {
        if (a.targetAllies && a.targetEnemies) s += text::nameValuePair("\nTargets", "Anyone");
        else if (a.targetAllies) s += text::nameValuePair("\nTargets", "Allies");
        else if (a.targetEnemies) s += text::nameValuePair("\nTargets", "Enemies");
        s += text::nameValuePair("\nAoE.", a.effectPattern);
    }
    if (!a.description.empty()) return s + "\n\n" + a.description;
    return s + "\n\n" + printEffectsHeader(data, a) + "\n\n" + printEffectsAndSummons(data, a, a.useEffect);
}

std::string fullDescriptionAndHeader(const GameData& data, const AbilityDef& ability) {
    std::string s;
    const std::string n = name(ability);
    if (!n.empty()) s = std::string(tags::kHeader) + text::upper(n) + tags::kHeaderClose + "\n";
    return s + fullDescription(data, ability);
}

ActionResult canUse(const GameData& data, const Character& user, const AbilityDef& a) {
    if (!isActive(a)) return {true, true, "", ""};
    auto fail = [](const std::string& text) { return ActionResult{false, false, text, ""}; };
    auto upperName = [&a]() { return text::upper(name(a)); };  // (solo hace falta si no se puede)
    // AbilityCombatManeuver.canUserUseAbility: las que son un ataque necesitan un objetivo al alcance.
    if (a.kind == AbilityKind::Maneuver && a.attackBased && !user.hasValidTarget()) {
        return fail("Can't use " + upperName() + ". " + user.name() + " must be within reach of a valid target.");
    }
    // AbilitySpell.canUserCastThisSpellTier: al menos su nivel en una de sus escuelas.
    if (a.kind == AbilityKind::Spell && user.isPC()) {
        if (a.school.empty()) {
            // (el original lo apunta como error y la deja usar)
        } else {
            bool ok = false;
            for (const std::string& school : a.school) ok = ok || user.currentValue(school) >= a.tier;
            if (!ok) {
                std::vector<std::string> names;
                for (const std::string& school : a.school) names.push_back(describe::attributeName(data, school));
                return {true, false, "Requires at least " + std::to_string(a.tier) + " rank in one of the following Attribute(s): " +
                                         text::listLine(names), ""};
            }
        }
    }
    // isUserEligibleToUseAbility (el porcentaje de la IA lo tira Character::canUseAbility).
    const std::string who = user.name();
    const bool useable = a.kind == AbilityKind::Spell || a.kind == AbilityKind::Maneuver;
    if (!user.isPC() && useable && !a.AIUseable) return fail("Can't use " + upperName() + ". Ability is not useable by AI.");
    if (a.userMustMove && user.isImmobilized()) return fail("Can't use " + upperName() + ". " + who + " is IMMOBILIZED.");
    if (a.userMustSee && user.isBlind()) return fail("Can't use " + upperName() + ". " + who + " is BLIND.");
    if (a.userMustSpeak && user.isSilenced()) return fail("Can't use " + upperName() + ". " + who + " is SILENCED.");
    const Item* weapon = user.currentWeapon();
    const bool armed = weapon != nullptr;
    const bool rangedWeapon = user.isWeaponRanged();
    if (armed && !rangedWeapon && !a.armedMelee) return fail("Can't use " + upperName() + ". This ability cannot be used with MELEE WEAPONS.");
    if (!armed && !a.unarmed) return fail("Can't use " + upperName() + ". This ability cannot be used with UNARMED.");
    if (rangedWeapon && !a.ranged) return fail("Can't use " + upperName() + ". This ability cannot be used with RANGED WEAPONS.");
    const std::vector<std::string> damage = user.damageTypes();
    const std::string type = weapon ? weapon->weaponType() : "";
    if (a.requirePiercing && !contains(damage, "Piercing")) return fail("Can't use " + upperName() + ". " + who + " must used a PIERCING weapon.");
    if (a.requireBlunt && !contains(damage, "Blunt")) return fail("Can't use " + upperName() + ". " + who + " must used a BLUNT weapon.");
    if (a.requireSlashing && !contains(damage, "Slashing")) return fail("Can't use " + upperName() + ". " + who + " must used a SLASHING weapon.");
    if (a.requireShield && !user.currentShieldIfInHand()) return fail("Can't use " + upperName() + ". " + who + " must be using a SHIELD.");
    if (a.requirePolearm && type != "Polearm") return fail("Can't use " + upperName() + ". " + who + " must be wielding a POLEARM.");
    if (a.requireSword && type != "Blade") return fail("Can't use " + upperName() + ". " + who + " must be wielding a BLADE.");
    if (a.requireClub && type != "Club") return fail("Can't use " + upperName() + ". " + who + " must be wielding a CLUB.");
    if (a.requireAxe && type != "Axe") return fail("Can't use " + upperName() + ". " + who + " must be wielding an AXE.");
    if (a.requireBow && type != "Bow") return fail("Can't use " + upperName() + ". " + who + " must be wielding a BOW.");
    if (a.requireLight && weapon && !weapon->isLightWeight()) return fail("Can't use " + upperName() + ". " + who + " must be wielding a LIGHT weapon.");
    if (a.requireMedium && !(weapon && weapon->isMediumWeight())) return fail("Can't use " + upperName() + ". " + who + " must be wielding a MEDIUM weapon.");
    if (a.requireHeavy && !(weapon && weapon->isHeavyWeight())) return fail("Can't use " + upperName() + ". " + who + " must be wielding a HEAVY weapon.");
    if (a.requireOutOfMelee && user.isInMelee()) return fail("Can't use " + upperName() + ". " + who + " cannot use this ability whilst in MELEE.");
    // AbilityCombatManeuver.canUserAffordAbility: primero la espera.
    if (a.kind == AbilityKind::Maneuver && user.cooldown() > 0) {
        return fail(who + " cannot use combat maneuvers again for " + std::to_string(user.cooldown()) + " turns due to cooldown!");
    }
    // canUserAffordAbility: el coste (hechizos: sintonía) y los objetos que gasta (las maniobras: su espera, en combate).
    if (a.kind == AbilityKind::Spell || a.kind == AbilityKind::Maneuver) {
        const std::string resource = a.kind == AbilityKind::Spell ? "ATT_Attunement" : a.resourceType;
        if (!resource.empty() && a.useCost != 0) {
            const int current = user.currentValue(resource);
            if (current < a.useCost) {
                return fail(who + " cannot afford to use: " + upperName() + ". Requires " + std::to_string(a.useCost) + " " +
                            text::upper(describe::attributeName(data, resource)) + " (current is " + std::to_string(current) + ").");
            }
        }
        if (!a.requiredItems.empty() && a.itemUseCost != 0 && user.inventory()) {
            for (const std::string& id : a.requiredItems) {
                const int count = user.inventory()->itemCount(id);
                if (count < a.itemUseCost) {
                    const ItemDef* item = data.item(id);
                    return fail(who + " cannot afford: " + upperName() + ". Requires " + std::to_string(a.itemUseCost) + " " +
                                text::upper(item ? item->title : id) + " (current is " + std::to_string(count) + ").");
                }
            }
        }
    }
    return {true, true, "Can use " + name(a), ""};
}

}  // namespace skald::abilities
