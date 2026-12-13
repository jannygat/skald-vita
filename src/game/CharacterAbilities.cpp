// Character y sus habilidades activas: los contenedores de hechizos y de maniobras (CharacterComponentContainer,
// SpellContainer, AbilityContainer), las zonas de efecto (MapCutout*), el uso (AbilityActive.fireTrigger), el
// coste (AbilityUseable / AbilitySpell / AbilityCombatManeuver) y la IA (tryToSetCombatAutoUseComponent).
#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Abilities.h"
#include "game/Character.h"
#include "game/Audio.h"
#include "game/Descriptions.h"
#include "game/Items.h"
#include "game/Party.h"
#include "game/TextTools.h"

namespace skald {

namespace {

int signOf(int value) { return value >= 0 ? 1 : -1; }  // (int)Mathf.Sign: Sign(0) = 1

bool contains(const std::vector<std::pair<int, int>>& list, int x, int y) {
    return std::find(list.begin(), list.end(), std::make_pair(x, y)) != list.end();
}

bool isUseable(const AbilityDef& a) { return a.kind == AbilityKind::Spell || a.kind == AbilityKind::Maneuver; }

}  // namespace

// ---------------------------------------------------------------------------------------------
// Objetos puestos (ItemSlots)

std::vector<Item*> Character::equippedItems() const {
    // ItemSlots.slots, en su orden: cuerpo a cuerpo, distancia, armadura, escudo, cabeza, luz, ropa, munición,
    // calzado, guantes, anillo, collar y objeto de reposo.
    std::vector<Item*> list;
    for (ItemType type : {ItemType::MeleeWeapon, ItemType::RangedWeapon, ItemType::Armor, ItemType::Shield, ItemType::Headwear,
                          ItemType::Light, ItemType::Clothing}) {
        if (Item* item = slotItem(type)) list.push_back(item);
    }
    if (Item* ammo = currentAmmo()) list.push_back(ammo);
    for (ItemType type : {ItemType::Footwear, ItemType::Glove, ItemType::Ring, ItemType::Necklace, ItemType::Idle}) {
        if (Item* item = slotItem(type)) list.push_back(item);
    }
    return list;
}

std::vector<std::string> Character::conferredSpellsFromItems() const {
    std::vector<std::string> list;
    for (const Item* item : equippedItems()) {
        for (const std::string& id : item->conferredSpells()) list.push_back(id);
    }
    return list;
}

std::vector<std::string> Character::conferredAbilitiesFromItems() const {
    std::vector<std::string> list;
    for (const Item* item : equippedItems()) {
        for (const std::string& id : item->conferredAbilities()) list.push_back(id);
    }
    return list;
}

// ---------------------------------------------------------------------------------------------
// Contenedores

std::vector<const AbilityDef*> Character::slotComponents(Slot slot) const {
    // CharacterComponentContainer.getComponentIdList: las propias y luego las de los objetos (sin repetir).
    std::vector<const AbilityDef*> list;
    const AbilityKind kind = slot == Slot::Spells ? AbilityKind::Spell : (slot == Slot::Maneuvers ? AbilityKind::Maneuver : AbilityKind::Triggered);
    auto add = [&](const AbilityDef* a) {
        if (a && a->kind == kind && std::find(list.begin(), list.end(), a) == list.end()) list.push_back(a);
    };
    if (slot == Slot::Spells) {
        for (const std::string& id : spells_) {
            const AbilityDef* a = data_.ability(id);
            if (a && a->kind == kind) list.push_back(a);  // (las propias se guardan sin repetir al añadirlas)
        }
        for (const std::string& id : conferredSpellsFromItems()) add(data_.ability(id));
    } else {
        for (const AbilityDef* a : other_) {
            if (a->kind == kind) list.push_back(a);
        }
        for (const std::string& id : conferredAbilitiesFromItems()) add(data_.ability(id));
    }
    return list;
}

bool Character::hasComponent(Slot slot, const std::string& id) const {
    for (const AbilityDef* a : slotComponents(slot)) {
        if (a->id == id) return true;
    }
    return false;
}

std::vector<const AbilityDef*> Character::combatActivatedComponents(Slot slot) const {
    // Los hechizos que se pueden lanzar en combate (useInCombat); las maniobras, todas.
    std::vector<const AbilityDef*> list;
    for (const AbilityDef* a : slotComponents(slot)) {
        if (slot == Slot::Maneuvers || a->useInCombat) list.push_back(a);
    }
    return list;
}

bool Character::hasLegalCombatActivatedComponent(Slot slot) {
    for (const AbilityDef* a : combatActivatedComponents(slot)) {
        if (canUseAbility(*a).success) return true;
    }
    return false;
}

const AbilityDef* Character::setCombatActivatedComponentByIndex(Slot slot, int index) {
    AbilitySlot& s = abilitySlot(slot);
    s.current = nullptr;
    const std::vector<const AbilityDef*> list = combatActivatedComponents(slot);
    if (index < 0 || index >= static_cast<int>(list.size())) return nullptr;
    s.current = list[static_cast<size_t>(index)];
    return s.current;
}

std::vector<const AbilityDef*> Character::nonCombatActivatedComponents(Slot slot) const {
    std::vector<const AbilityDef*> list;
    for (const AbilityDef* a : slotComponents(slot)) {
        if (a->useOutsideCombat) list.push_back(a);
    }
    return list;
}

const AbilityDef* Character::setNonCombatActivatedComponentByIndex(Slot slot, int index) {
    AbilitySlot& s = abilitySlot(slot);
    s.current = nullptr;
    const std::vector<const AbilityDef*> list = nonCombatActivatedComponents(slot);
    if (index < 0 || index >= static_cast<int>(list.size())) return nullptr;
    s.current = list[static_cast<size_t>(index)];
    return s.current;
}

void Character::setOutOfCombatTargetSelection(Slot slot, std::vector<Character*> targets) {
    AbilitySlot& s = abilitySlot(slot);
    if (!s.current) return;
    s.area = AreaSelection{};
    s.area.outOfCombat = true;
    s.area.targets = std::move(targets);
    s.hasArea = true;
}

ActionResult Character::castSpellOutOfCombat() {
    // Character.castSpell: si la elegida se puede lanzar fuera de combate, SpellContainer.useCurrentComponent.
    const AbilitySlot& s = abilitySlot(Slot::Spells);
    if (s.current && s.current->useOutsideCombat) return useCurrentComponent(Slot::Spells);
    return {false, true, "This spell cannot be cast now."};
}

ActionResult Character::canUseAbility(const AbilityDef& a) {
    // AbilityCombatManeuver.canUserUseAbility: antes que nada, el objetivo de las que son un ataque.
    if (a.kind == AbilityKind::Maneuver && a.attackBased && !hasValidTarget()) {
        return {false, false, "Can't use " + text::upper(abilities::name(a)) + ". " + name_ + " must be within reach of a valid target."};
    }
    // AbilityUseable.testAIUseability: los PNJ solo las usan si su porcentaje lo permite (se tira cada vez).
    if (!pc_ && isUseable(a) && a.AIUseable && rollPercentile(services_.gameRandom()) > a.AIUseChance) {
        return {false, false, "Can't use " + text::upper(abilities::name(a)) + ". Ability is not useable by AI."};
    }
    return abilities::canUse(data_, *this, a);
}

// ---------------------------------------------------------------------------------------------
// Zonas de efecto (MapCutout*)

Character::AreaSelection Character::targetZoneCutout(const AbilityDef& a, int x, int y) const {
    AreaSelection area;
    const std::string pattern = text::upper(a.effectPattern);
    const int baseRadius = std::max(1, a.radius);  // MapCutoutTemplate: el radio es al menos 1
    auto exists = [&](int tx, int ty) { return services_.tileExists(tx, ty); };
    auto setBase = [&](int tx, int ty) {
        if (exists(tx, ty)) {
            area.baseX = tx;
            area.baseY = ty;
        } else {
            area.baseX = area.baseY = -1;
        }
    };
    auto square = [&](int cx, int cy, int radius, bool includeCenter) {
        setBase(cx, cy);
        for (int i = cx - radius; i < cx + radius + 1; ++i) {
            for (int j = cy - radius; j < cy + radius + 1; ++j) {
                if (!includeCenter && i == cx && j == cy) continue;
                if (exists(i, j)) area.tiles.emplace_back(i, j);
            }
        }
    };
    // MapCutoutLine / MapCutoutCone: la dirección dominante desde el usuario (empate: horizontal).
    auto line = [&](int radius, bool cone) {
        setBase(x, y);
        int xInc = 0, yInc = 0;
        const int dx = x - tileX_, dy = y - tileY_;
        if (std::abs(dx) > std::abs(dy)) xInc = signOf(dx);
        else if (std::abs(dx) < std::abs(dy)) yInc = signOf(dy);
        else xInc = signOf(dx);
        const int xFlare = cone && yInc != 0 && xInc == 0 ? 1 : 0;
        const int yFlare = cone && xInc != 0 ? 1 : 0;
        for (int i = 1; i < radius + 1; ++i) {
            const int tx = tileX_ + i * xInc, ty = tileY_ + i * yInc;
            if (exists(tx, ty) && !contains(area.tiles, tx, ty)) area.tiles.emplace_back(tx, ty);
            if (i == radius - 1) setBase(tx, ty);
            if (!cone) continue;
            if (xFlare > 0) {
                for (int j = -(xFlare * (i - 1)); j < 0; ++j) {
                    if (exists(tx + j, ty) && !contains(area.tiles, tx + j, ty)) area.tiles.emplace_back(tx + j, ty);
                }
                for (int k = 0; k < xFlare * i; ++k) {
                    if (exists(tx + k, ty) && !contains(area.tiles, tx + k, ty)) area.tiles.emplace_back(tx + k, ty);
                }
            }
            if (yFlare > 0) {
                for (int l = -(yFlare * (i - 1)); l < 0; ++l) {
                    if (exists(tx, ty + l) && !contains(area.tiles, tx, ty + l)) area.tiles.emplace_back(tx, ty + l);
                }
                for (int m = 0; m < yFlare * i; ++m) {
                    if (exists(tx, ty + m) && !contains(area.tiles, tx, ty + m)) area.tiles.emplace_back(tx, ty + m);
                }
            }
        }
    };
    // MapCutoutNPCs: las casillas de los personajes de los grupos de combate.
    auto parties = [&](bool allies, bool enemies) {
        setBase(tileX_, tileY_);
        for (const Party* p : {allies ? combatParty_ : nullptr, enemies ? opponentParty_ : nullptr}) {
            if (!p) continue;
            for (const Character* c : p->members) {
                if (exists(c->tileX(), c->tileY()) && !contains(area.tiles, c->tileX(), c->tileY())) area.tiles.emplace_back(c->tileX(), c->tileY());
            }
        }
    };
    if (pattern == "SELF") {
        setBase(tileX_, tileY_);
        if (exists(tileX_, tileY_)) area.tiles.emplace_back(tileX_, tileY_);
    } else if (pattern == "AURA") {
        square(tileX_, tileY_, baseRadius + currentValue("ATT_SpellRadiusAura"), a.isPositiveForTarget);
    } else if (pattern == "SPHERE") {
        square(x, y, baseRadius + currentValue("ATT_SpellRadiusSphere"), true);
    } else if (pattern == "MELEE") {
        line(1 + currentValue("ATT_SpellRadiusLine"), false);
    } else if (pattern == "TOUCH") {
        if (x == tileX_ && y == tileY_) {
            setBase(x, y);
            if (exists(x, y)) area.tiles.emplace_back(x, y);
        } else {
            line(1 + currentValue("ATT_SpellRadiusLine"), false);
        }
    } else if (pattern == "LINE") {
        line(baseRadius + currentValue("ATT_SpellRadiusLine"), false);
    } else if (pattern == "CONE") {
        line(baseRadius + currentValue("ATT_SpellRadiusLine"), true);
    } else if (pattern == "ALL") {
        parties(true, true);
    } else if (pattern == "ALLALLIES") {
        parties(true, false);
    } else if (pattern == "ALLENEMIES") {
        parties(false, true);
    } else {
        if (pattern != "POINT" && !pattern.empty()) logError("Patrón de efecto desconocido %s en %s", pattern.c_str(), a.id.c_str());
        setBase(x, y);
        if (exists(x, y)) area.tiles.emplace_back(x, y);
    }
    return area;
}

std::vector<Character*> Character::charactersInSelection(const AreaSelection& area) const {
    if (area.outOfCombat) return area.targets;
    std::vector<Character*> list;
    for (const auto& [x, y] : area.tiles) {
        Character* c = services_.characterOnTile(x, y);
        if (c && std::find(list.begin(), list.end(), c) == list.end()) list.push_back(c);
    }
    return list;
}

void Character::setCombatTargetSelection(Slot slot, int x, int y) {
    AbilitySlot& s = abilitySlot(slot);
    if (!s.current) return;
    s.area = targetZoneCutout(*s.current, x, y);
    s.hasArea = true;
}

void Character::setTargetSelection(Slot slot) {
    const Character* target = targetOpponent_ ? targetOpponent_ : this;
    setCombatTargetSelection(slot, target->tileX(), target->tileY());
}

void Character::clearAreaEffectSelection() {
    spellSlot_.hasArea = false;
    maneuverSlot_.hasArea = false;
}

bool Character::hasAreaEffectSelectionSet() const { return spellSlot_.hasArea || maneuverSlot_.hasArea; }

bool Character::areaEffectSelectionContains(int x, int y) const {
    for (const AbilitySlot* s : {&maneuverSlot_, &spellSlot_}) {
        if (s->hasArea && !s->area.outOfCombat && contains(s->area.tiles, x, y)) return true;
    }
    return false;
}

std::string Character::targetingString(Slot slot) const {
    // AbilityActive.getTargetingString
    const AbilitySlot& s = abilitySlot(slot);
    const std::string pattern = s.current ? text::upper(s.current->effectPattern) : "";
    if (pattern == "SELF") return "Targets user. Click anywhere to use ability!";
    if (pattern == "AURA") return "Aura effect. Click anywhere to use ability!";
    if (pattern == "ALL") return "Targets everyone. Click anywhere to use ability!";
    if (pattern == "ALLALLIES") return "Targets all allies. Click anywhere to use ability!";
    if (pattern == "ALLENEMIES") return "Targets all enemies. Click anywhere to use ability!";
    return "Select a target to use ability!";
}

// ---------------------------------------------------------------------------------------------
// IA (CharacterComponentContainer.tryToSetCombatAutoUseComponent)

void Character::setAreaEffectSelectionIfAdvantageous(Slot slot, const AbilityDef& a) {
    AbilitySlot& s = abilitySlot(slot);
    s.hasArea = false;
    const Character* target = targetOpponent_ ? targetOpponent_ : this;
    AreaSelection area = targetZoneCutout(a, target->tileX(), target->tileY());
    const std::vector<Character*> list = charactersInSelection(area);
    // isTargetCauseForAbortingUse: algo malo que alcanzaría a un aliado.
    for (const Character* c : list) {
        if (!a.isPositiveForTarget && a.targetAllies && isNPCAlly(c)) return;
    }
    // isTargetAGoodCaseForUse: algo bueno para un aliado o malo para un enemigo.
    for (const Character* c : list) {
        if ((a.isPositiveForTarget && a.targetAllies && isNPCAlly(c)) || (!a.isPositiveForTarget && a.targetEnemies && isNPCHostile(c))) {
            s.area = std::move(area);
            s.hasArea = true;
            return;
        }
    }
}

bool Character::tryToSetCombatAutoUseComponent(Slot slot) {
    AbilitySlot& s = abilitySlot(slot);
    s.current = nullptr;
    std::vector<const AbilityDef*> list;
    for (const AbilityDef* a : combatActivatedComponents(slot)) {
        if (canUseAbility(*a).success) list.push_back(a);
    }
    for (const AbilityDef* a : list) {
        setAreaEffectSelectionIfAdvantageous(slot, *a);
        if (s.hasArea) {
            s.current = a;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Uso

ActionResult Character::useCurrentComponent(Slot slot) {
    AbilitySlot& s = abilitySlot(slot);
    if (!s.current) return {false, false, "No currentComponent set!"};
    if (slot == Slot::Spells) return fireAbility(slot, *s.current);  // SpellContainer.useCurrentComponent
    // AbilityContainer.useCurrentComponent: las que son un ataque empiezan uno (la maniobra se aplica al acertar).
    const AbilityDef& a = *s.current;
    ActionResult can = canUseAbility(a);
    if (!can.success) return can;
    if (a.attackBased) {
        beginAttack(&a);  // (el original no mira si ha podido empezar)
        ActionResult r{true, true, name_ + " begun: " + abilities::name(a)};
        r.postToCombatLog = false;
        return r;
    }
    return fireAbility(slot, a);
}

ActionResult Character::fireAbility(Slot slot) {
    const AbilitySlot& s = abilitySlot(slot);
    if (!s.current) return {false, false, "Current Ability is not Activatable"};
    return fireAbility(slot, *s.current);
}

ActionResult Character::fireAbility(Slot slot, const AbilityDef& a) {
    AbilitySlot& s = abilitySlot(slot);
    if (!hasComponent(slot, a.id)) return {false, false, "Does not have component: " + a.id};
    s.current = &a;
    if (!s.hasArea) setTargetSelection(slot);
    const AreaSelection area = s.area;  // (fireTrigger puede cambiar la selección: se usa una copia)
    ActionResult result = fireTrigger(a, area);
    s.hasArea = false;
    return result;
}

ActionResult Character::fireTrigger(const AbilityDef& a, const AreaSelection& area) {
    // AbilityActive.fireTrigger
    ActionResult can = canUseAbility(a);
    if (!can.success) return can;
    payForUse(a);
    bool wasSuccess = false;
    const std::vector<Character*> targets = charactersInSelection(area);
    const std::string abilityName = abilities::name(a);
    std::string text = name_ + " used " + describe::abilityType(a) + ": " + abilityName;
    if (!targets.empty()) {
        text += "\n\nTargets: ";
        for (const Character* c : targets) text += c->nameColored() + ", ";
        text = text::removeTrailingComma(text);
    }
    services_.combatLog(nameColored() + ": " + abilityName, text);
    for (Character* c : targets) {
        if (!isTargetLegal(a, *c)) continue;
        fireEffects(a.useEffect, *c);  // fireUseTriggers
        services_.runScriptAs(*this, a.useTrigger);
        if (targetSucceededSave(a, *c)) {
            fireEffects(a.failureEffect, *c);  // fireFailureTriggers
            services_.runScriptAs(*this, a.failureTrigger);
            continue;
        }
        fireEffects(a.successEffect, *c);  // fireSuccessTriggers
        services_.runScriptAs(*this, a.successTrigger);
        wasSuccess = true;
    }
    if (!a.creatureSummoned.empty() && !area.outOfCombat) services_.summonCreatures(area.tiles, a.creatureSummoned, isHostile());
    // applyVisualEffects
    services_.bark(*this, abilityName, CharacterServices::BarkKind::Positive);
    if (!area.outOfCombat) {
        for (const auto& [x, y] : area.tiles) {
            for (const std::string& fx : a.tileParticleEffect) services_.setTileObject(x, y, fx);
        }
    }
    std::vector<std::string> particles = a.userParticleEffect;
    if (particles.empty() && a.kind == AbilityKind::Spell) particles.push_back("PositiveFlash");  // AbilitySpell.getUserParticleEffect
    for (const std::string& fx : particles) setCombatEffect(fx, targetOpponent_);
    std::string animation = a.useAnimation;
    if (animation.empty() && a.kind == AbilityKind::Spell) animation = "ANI_SpellCastingComplex";  // AbilitySpell.getUserAnimation
    setAbilityUseAnimation(animation);
    audio::playSound(a.soundEffect);
    ActionResult result{true, wasSuccess, name_ + ": " + abilityName, text};
    result.postToCombatLog = false;
    return result;
}

void Character::payForUse(const AbilityDef& a) {
    if (!isUseable(a)) return;  // (AbilityActive.payForUse no hace nada)
    // AbilityUseable.payForUse: el coste, los objetos y el tiempo.
    const std::string resource = a.kind == AbilityKind::Spell ? "ATT_Attunement" : a.resourceType;
    if (a.useCost != 0 && !resource.empty()) addToCurrentValue(resource, -a.useCost);
    if (!a.requiredItems.empty() && a.itemUseCost != 0 && inventory_) {
        for (const std::string& id : a.requiredItems) {
            for (int i = 0; i < a.itemUseCost; ++i) inventory_->deleteItem(id);
        }
    }
    // payTimeCost (los hechizos siempre gastan el turno entero: AbilitySpell.getTimeCost)
    std::string timeCost = a.kind == AbilityKind::Spell ? "FullRound" : a.timeCost;
    if (timeCost.empty()) timeCost = "FullRound";
    if (timeCost == "MoveEquivalent") {
        if (remainingCombatMoves() > 0) clearCombatMovesButNotAttacks();  // clearCombatMovesButNotAttacksIfIHaveMoves
        else clearAllCombatMoves();
    } else if (timeCost != "Free" && timeCost != "MultiRound") {
        if (timeCost != "FullRound") logError("Coste de tiempo desconocido %s en %s", timeCost.c_str(), a.id.c_str());
        clearAllCombatMoves();
    }
    if (a.kind == AbilityKind::Spell) {
        // AbilitySpell.payForUse: cascada (2d6 + Aptitud contra su dificultad) para volver a actuar.
        ++cascadeCount_;
        if (services_.isCombatActive() && hasCascadesRemaining() &&
            testRandomVsStatic(services_.gameRandom(), currentValue("ATT_SpellAptitude"), attributeName(findAttribute("ATT_SpellAptitude")),
                               abilities::cascadeDC(a), 0)
                .success) {
            restoreOneAttack();
            setTacticalHoverText("Cascade");
        }
    } else {
        setCooldown(a.coolDownCost);  // AbilityCombatManeuver.payForUse
    }
}

bool Character::hasCascadesRemaining() const { return cascadeCount_ < currentValue("ATT_SpellMaxCascade"); }

void Character::restoreOneAttack() {
    addToCurrentValue("ATT_Attacks", 1);
    if (hasRemainingCombatMovesOrAttacks()) {
        hasActed_ = false;
        planning_ = true;
        currentOrder_ = Order::None;  // combatOrders.clearOrders
    }
}

bool Character::isTargetLegal(const AbilityDef& a, Character& target) {
    // AbilityTriggered.isTargetLegal: primero su probabilidad de dispararse (una tirada por objetivo).
    if (a.kind == AbilityKind::Triggered && a.triggerChance < 100 && rollPercentile(services_.gameRandom()) > a.triggerChance) return false;
    if ((!a.targetEnemies || !isNPCHostile(&target)) && (!a.targetAllies || isNPCHostile(&target))) return false;
    if (a.targetMustHear && target.isDeaf()) return false;
    if (a.targetMustSee && target.isBlind()) return false;
    return true;
}

bool Character::targetSucceededSave(const AbilityDef& a, Character& target) {
    if (a.userAttribute.empty() || a.targetAttribute.empty()) return false;
    return testRandomVsRandom(services_.gameRandom(), target.currentValue(a.targetAttribute), a.targetAttribute,
                              currentValue(a.userAttribute), a.userAttribute)
        .success;
}

void Character::fireEffects(const std::vector<std::string>& effects, Character& target) {
    for (const std::string& id : effects) {
        if (const EffectDef* e = data_.effect(id)) target.receiveEffect(*e, this);
    }
}

void Character::fireTriggers(TriggerEvent event) {
    // getTriggeredAbilityList() + trigger*: las que se disparan con ese suceso, cada una con fireAbility.
    for (const AbilityDef* a : slotComponents(Slot::Triggered)) {
        if (a->triggersOn(event)) fireAbility(Slot::Triggered, *a);
    }
}

void Character::fireItemHitTriggers(const Item& item, Character& target) {
    // ItemDamaging.fireHitTriggers: el script y los efectos del objeto, los de su padre y los de su encantamiento.
    const ItemDef* def = item.def();
    if (!def) return;
    auto fire = [&](const std::string& trigger, const std::vector<std::string>& effects) {
        services_.runScriptAs(*this, trigger);
        fireEffects(effects, target);
    };
    fire(def->hitTrigger, def->hitEffect);
    if (const ItemDef* parent = data_.item(def->parent)) fire(parent->hitTrigger, parent->hitEffect);
    if (const EnchantmentDef* e = item.enchantment()) fire(e->hitTrigger, e->hitEffect);
}

// ---------------------------------------------------------------------------------------------
// Usar objetos

ActionResult Character::learnSpellFromTome(const Item& tome, Inventory& inventory) {
    // ItemSpellTome.useItem
    const AbilityDef* spell = tome.def() ? data_.ability(tome.def()->spellLearned) : nullptr;
    if (!spell || spell->kind != AbilityKind::Spell) return {true, false, "No spell set for this tome."};
    const std::string spellName = abilities::name(*spell);
    if (hasComponent(Slot::Spells, spell->id)) {
        ActionResult r{true, false, name_ + " already  knows " + spellName};
        services_.addPopUpOK(r.result);
        return r;
    }
    // AbilitySpell.canUserCastThisSpellTier: al menos su nivel en una de sus escuelas (los PNJ siempre).
    if (pc_ && !spell->school.empty()) {
        bool ok = false;
        std::vector<std::string> names;
        for (const std::string& school : spell->school) {
            ok = ok || currentValue(school) >= spell->tier;
            names.push_back(describe::attributeName(data_, school));
        }
        if (!ok) {
            services_.addPopUpOK("Requires at least " + std::to_string(spell->tier) + " rank in one of the following Attribute(s): " +
                                 text::listLine(names));
            return {true, false, "Cannot learn spell."};
        }
    }
    addSpell(spell->id);
    audio::playSound(tome.useSound());  // (antes de borrarlo: el original lo toca después, ya fuera del inventario)
    inventory.deleteCurrentItem();
    return {true, true, name_ + " learned " + spellName + "."};
}

void Character::receiveEffects(const std::vector<std::string>& effectIds) {
    for (const std::string& id : effectIds) {
        if (const EffectDef* e = data_.effect(id)) receiveEffect(*e, this);
    }
}

void Character::useItemInCombat() {
    if (remainingCombatMoves() > 0) {
        clearCombatMovesButNotAttacks();
        return;
    }
    clearAllCombatMoves();
    pass();
}

// ---------------------------------------------------------------------------------------------
// La luz que lleva

float Character::lightStrength() const {
    float strength = 0.0f;
    if (currentLight() && !isHidden()) strength = 1.0f;
    if (strength != 1.0f) {  // ConditionContainer.getLightDegree
        for (const ConditionDef* c : conditions_) strength = std::max(strength, c->illuminationDegree);
    }
    return strength;
}

int Character::lightDistance() const {
    int radius = 0;  // ConditionContainer.getLightRadius
    for (const ConditionDef* c : conditions_) radius = std::max(radius, c->illuminationRange);
    if (currentLight() && radius < 3) radius = 3;
    return radius;
}

std::string Character::lightImage() const {
    // ConditionContainer.getLightImage (si algún estado alumbra al menos 0,1) o "Round2Yellow".
    float degree = 0.0f;
    for (const ConditionDef* c : conditions_) degree = std::max(degree, c->illuminationDegree);
    if (degree >= 0.1f) {
        for (const ConditionDef* c : conditions_) {
            if (!c->illuminationImage.empty()) return c->illuminationImage;
        }
    }
    return "Round2Yellow";
}

void Character::setSummoned() {
    effects_.setPositiveFlash();
    effects_.particles().addSmokeMedium(emitterX(), pixelY() + 4, 75, services_.effectColors());
}

void Character::setAbilityUseAnimation(const std::string& animationId) {
    if (!isPaperDoll()) setDynamicAnimation("ANI_AttackBase");
    else setDynamicAnimation(animationId);
}

}  // namespace skald
