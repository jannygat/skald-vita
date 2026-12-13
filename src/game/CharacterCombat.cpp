// Character en combate: estados (ConditionContainer/Condition), turnos y órdenes (CombatOrders), ataques
// (AttackResolution), daño, moral y efectos (Effect.fireEffect). En el original está casi todo en Character.cs.
// Las maniobras, los hechizos y las habilidades activadas están en CharacterAbilities.cpp.
#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Character.h"
#include "game/Audio.h"
#include "game/Store.h"
#include "game/Party.h"

namespace skald {

namespace {

float linearDistance(int x1, int y1, int x2, int y2) {
    // NavigationTools.getLinearDistance
    const float dx = static_cast<float>(x1 - x2), dy = static_cast<float>(y1 - y2);
    return std::fabs(std::sqrt(dx * dx + dy * dy));
}

// Damage.getResistance: el atributo de resistencia de cada tipo de daño.
const char* resistanceAttribute(const std::string& type) {
    static const std::pair<const char*, const char*> kTable[] = {
        {"Electric", "ATT_ResEnergyElectric"},   {"Kinetic", "ATT_ResEnergyKinetic"},     {"Sublime", "ATT_ResEnergySublime"},
        {"Corruption", "ATT_ResEnergyCorruption"}, {"Acid", "ATT_ResEnergyAcid"},       {"Cold", "ATT_ResEnergyCold"},
        {"Magical", "ATT_ResAnyMagic"},          {"Fire", "ATT_ResEnergyFire"},           {"Energy", "ATT_ResAnyEnergy"},
        {"Psychic", "ATT_ResEnergyPsychic"},     {"Blunt", "ATT_ResPhysicalBlunt"},       {"Slashing", "ATT_ResPhysicalSlashing"},
        {"Piercing", "ATT_ResPhysicalPiercing"},
    };
    if (type.empty()) return nullptr;
    for (const auto& e : kTable) {
        if (type == e.first) return e.second;
    }
    logError("Tipo de daño sin resistencia: %s", type.c_str());
    return nullptr;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// AttackResolution: lo que se calcula al empezar el ataque (daño, armadura, esquiva) y se resuelve cuando el
// atacante termina su amago (Character.updatePhysics).

struct Character::AttackResolution {
    Character* attacker = nullptr;
    Character* target = nullptr;
    std::unique_ptr<Item> missile;  // la flecha gastada (sus efectos al acertar)
    const AbilityDef* maneuver = nullptr;  // la maniobra con la que se ataca (AbilityCombatManeuver)
    Damage baseDamage{0};
    NumericContainer combatSkill, targetDodge;
    int targetSoak = 0;
    bool charge = false;
    static constexpr int kBarkDelay = 15;

    ActionResult resolve();
    SkaldTest resolveToHit();
    bool resolveCritical(std::string& text);
    bool resolveBackstab(std::string& text);
    void resolveDamage();
    bool targetEligibleForBackstab() const {
        return (target->isVulnerable() || target->isFlanked()) && attacker->isBackstabber() && !maneuver;
    }
};

Character::~Character() = default;

void Character::setStore(std::unique_ptr<Store> store) { store_ = std::move(store); }

void Character::AttackDeleter::operator()(AttackResolution* attack) const { delete attack; }

void Character::clearUpcomingAttack() { upcomingAttack_.reset(); }

SkaldTest Character::AttackResolution::resolveToHit() {
    SkaldTest t;
    if (target->isVulnerable()) {
        // SkaldTestAutoSucceed
        t.success = true;
        t.body = attacker->fullNameUpper() + " automatically hit " + target->fullNameUpper();
        return t;
    }
    t = testRandomVsRandom(attacker->services_.gameRandom(), combatSkill.total(), "Attack Roll", targetDodge.total(), "Defence Roll",
                           attacker->toHitRerolls());
    t.header = attacker->fullNameUpper() + (t.success ? " hits " : " misses ") + target->fullNameUpper();
    return t;
}

bool Character::AttackResolution::resolveCritical(std::string& text) {
    Random& random = attacker->services_.gameRandom();
    bool crit = testPercentile(random, attacker->criticalChance());  // testCritical
    if (maneuver && maneuver->autoCrit) crit = true;
    if (!crit || (maneuver && !maneuver->allowCrit)) return false;
    const int resistance = target->currentValue("ATT_ResConditionCriticalHits");
    if (resistance == 100) {
        target->services_.bark(*target, "Immune: Criticals", CharacterServices::BarkKind::Negative);
        return false;
    }
    if (rollPercentile(random) < resistance) {  // testCriticalHitsResistance
        target->services_.bark(*target, "Resisted Critical", CharacterServices::BarkKind::Negative);
        return false;
    }
    attacker->fireTriggers(TriggerEvent::CriticalHit);
    baseDamage.multiply(attacker->critMultiplier(), "Critical hit multiplies damage by ");
    text = std::string(tags::kRedLight) + "CRITICAL HIT: </color>Target took extra damamge\n\n";
    target->effects_.setShaken();
    return true;
}

bool Character::AttackResolution::resolveBackstab(std::string& text) {
    if (!attacker->isBackstabber()) return false;
    if (!(targetEligibleForBackstab() || attacker->isHidden()) || (maneuver && !maneuver->allowBackstab)) return false;
    const int resistance = target->currentValue("ATT_ResConditionCriticalHits");
    if (resistance == 100) {
        target->services_.bark(*target, "Immune: Backstab", CharacterServices::BarkKind::Negative);
        return false;
    }
    if (rollPercentile(attacker->services_.gameRandom()) < resistance) {
        target->services_.bark(*target, "Resisted Backstab", CharacterServices::BarkKind::Negative);
        return false;
    }
    attacker->fireTriggers(TriggerEvent::BackstabHit);
    const int bonus = attacker->currentValue("ATT_Backstab");
    const int mod = static_cast<int>(std::nearbyint(static_cast<float>(bonus) * attacker->critMultiplier() - static_cast<float>(bonus)));
    baseDamage.add(bonus, "Base Backstab Bonus: ");
    baseDamage.add(mod, "Weapon Backstab Mod: ");
    text = std::string(tags::kRedLight) + "BACKSTABBED: </color>Target took extra damamge\n\n";
    target->effects_.setShaken();
    return true;
}

ActionResult Character::AttackResolution::resolve() {
    if (!attacker->hasValidTarget()) {
        return {false, false, attacker->name() + " does not have a valid target.", "Attack failed: " + attacker->name() + " does not have a valid target."};
    }
    const SkaldTest toHit = resolveToHit();
    const std::string text = "\nATTACK ROLL MODIFIERS: \n" + combatSkill.print() + "\n\nDEFENCE ROLL MODIFIERS: \n" + targetDodge.print() +
                             "\n\n---\n\n" + toHit.returnString();
    attacker->setWeaponAttackFinishAnimation();
    ActionResult result;
    if (toHit.success) {
        attacker->misses_ = 0;  // resetMissCounter
        // fireHitTriggers: el arma y la flecha (sus efectos al acertar) y las habilidades activadas del atacante.
        if (const Item* weapon = attacker->currentWeapon()) attacker->fireItemHitTriggers(*weapon, *target);
        if (missile) attacker->fireItemHitTriggers(*missile, *target);
        if (attacker->isWeaponRanged()) attacker->fireTriggers(TriggerEvent::RangedHit);
        else if (attacker->currentMeleeWeapon()) attacker->fireTriggers(TriggerEvent::MeleeHit);
        else attacker->fireTriggers(TriggerEvent::UnarmedHit);
        if (charge) attacker->fireTriggers(TriggerEvent::ChargeHit);
        if (maneuver) attacker->fireTriggers(TriggerEvent::ManeuverHit);
        if (const int retribution = target->currentValue("ATT_Retribution"); retribution > 0) {
            attacker->takeDamage(Damage(retribution, std::vector<std::string>{"Piercing"}));
        }
        std::string text2, critText, backstabText;
        const bool crit = resolveCritical(critText);
        if (crit) text2 += critText;
        const bool backstab = resolveBackstab(backstabText);
        if (backstab && text2.empty()) text2 = backstabText;
        if (attacker->isPC()) {
            if (crit && backstab) attacker->setTacticalHoverText("Critical Backstab!!!");
            else if (crit) attacker->setTacticalHoverText("Critical Hit!");
            else if (backstab) attacker->setTacticalHoverText("Backstab!");
            else if (charge) attacker->setTacticalHoverText("Charge +" + std::to_string(attacker->chargeBonus()));
        }
        result = {true, true, toHit.header, text + "\n\n" + text2};
        attacker->services_.combatLogResult(attacker->name(), result);
        if (maneuver) attacker->fireAbility(Slot::Maneuvers);  // combatManeuverContainer.fireAbility
        resolveDamage();
        if (target->isDead()) {
            attacker->fireTriggers(TriggerEvent::KilledTarget);
            if (target->isMarked()) attacker->fireTriggers(TriggerEvent::KilledMarkedTarget);
            if (!attacker->isWeaponRanged()) {
                attacker->applyImpulsePush(*target);
                attacker->services_.overrunOpponent();
            }
        }
    } else {
        ++attacker->misses_;  // incrementMissCounter
        // fireMissTriggers: la esquiva del objetivo (y la de cuerpo a cuerpo) y el fallo del atacante.
        target->fireTriggers(TriggerEvent::Dodge);
        if (attacker->rangeToTargetOpponent() <= 1.0f) target->fireTriggers(TriggerEvent::DodgeMelee);
        attacker->fireTriggers(TriggerEvent::Miss);
        result = {true, false, toHit.header, text};
        attacker->services_.combatLogResult(attacker->name(), result);
        if (attacker->isPC()) attacker->services_.bark(*attacker, "Miss", CharacterServices::BarkKind::Negative, kBarkDelay);
    }
    attacker->clearHidden();
    return result;
}

void Character::AttackResolution::resolveDamage() {
    // Con maniobra: solo si hace daño de combate al acertar, y la armadura solo si no la atraviesa.
    if (maneuver && !maneuver->addCombatDamageOnHit) return;
    if (!maneuver || !maneuver->armorPiercing) baseDamage.applySoak(targetSoak);
    target->takeDamage(baseDamage);
}

// ---------------------------------------------------------------------------------------------
// Estados (ConditionContainer / Condition)

bool Character::hasCondition(const std::string& id) const {
    for (const ConditionDef* c : conditions_) {
        if (c->id == id) return true;
    }
    return false;
}

bool Character::testResistance(const ConditionDef& c) {
    // Condition.testResistance
    if (c.resistanceAttribute.empty()) return false;
    const int value = currentValue(c.resistanceAttribute);
    if (value == 0) return false;
    if (value >= 100) {
        services_.bark(*this, "Immune: " + c.title, CharacterServices::BarkKind::Positive);
        services_.combatLog(name_ + " immune to: " + c.title,
                            name_ + " immune to the condition: " + c.title + ". Characters resistance is " + std::to_string(value) + "%.");
        return true;
    }
    if (rollPercentile(services_.gameRandom()) < value) {
        services_.bark(*this, "Resisted: " + c.title, CharacterServices::BarkKind::Positive);
        services_.combatLog(name_ + " resisted: " + c.title,
                            name_ + " resisted the condition: " + c.title + ". Characters resistance is " + std::to_string(value) + "%.");
        return true;
    }
    return false;
}

void Character::applyCondition(const ConditionDef& c) {
    // Condition.applyCondition
    services_.bark(*this, text::upper(c.title), c.isAdvantage ? CharacterServices::BarkKind::Positive : CharacterServices::BarkKind::Negative);
    services_.combatLog(nameColored() + ": " + c.title, nameColored() + " gained the condition: " + c.title);
    if (c.targetParticleEffects.empty()) {
        setCombatEffect(c.isAdvantage ? "PositiveFlash" : "NegativeFlash", targetOpponent_);
        return;
    }
    for (const std::string& effect : c.targetParticleEffects) setCombatEffect(effect, targetOpponent_);
}

void Character::addCondition(const std::string& id) {
    // ConditionContainer.addCondition: si no lo tiene ya y no lo resiste.
    if (hasCondition(id)) return;
    const ConditionDef* c = data_.condition(id);
    if (!c || testResistance(*c)) return;
    applyCondition(*c);
    conditions_.push_back(c);
}

void Character::removeCondition(const std::string& id) {
    conditions_.erase(std::remove_if(conditions_.begin(), conditions_.end(), [&](const ConditionDef* c) { return c->id == id; }),
                      conditions_.end());
}

void Character::deleteCondition(const ConditionDef* c) {
    // ConditionContainer.deleteCondition: con aviso y registro.
    services_.bark(*this, text::upper(c->title) + " ended", CharacterServices::BarkKind::Info);
    services_.combatLog(nameColored() + ": " + c->title + " ended", nameColored() + ": " + c->title + " ended");
    removeCondition(c->id);
}

bool Character::hasBaseCondition(const char* base) const {
    for (const ConditionDef* c : conditions_) {
        if (c->causes(base)) return true;
    }
    return false;
}

// Condition.isImmobilized / isDefenceless / isFlatFooted / isOccupied (cada estado combina sus etiquetas; el
// contenedor mira si alguno lo cumple).
bool Character::isImmobilized() const {
    for (const ConditionDef* c : conditions_) {
        if (c->causes("Stun") || c->causes("Asleep") || c->causes("Paralysis") || c->causes("Immobile")) return true;
    }
    return false;
}

bool Character::isDefenceless() const {
    for (const ConditionDef* c : conditions_) {
        if (c->causes("Asleep") || c->causes("Paralysis") || c->causes("Defenceless")) return true;
    }
    return false;
}

bool Character::isFlatFooted() const {
    if (conditions_.empty()) return false;
    if (isImmobilized() || isDefenceless()) return true;
    for (const ConditionDef* c : conditions_) {
        if (c->causes("Blindness") || c->causes("Stun") || c->causes("Panic") || c->causes("Flat Footed")) return true;
    }
    return false;
}

bool Character::isOccupied() const {
    if (conditions_.empty()) return false;
    if (isImmobilized()) return true;
    for (const ConditionDef* c : conditions_) {
        if (c->causes("Blindness") || c->causes("Panic") || c->causes("Insanity") || c->causes("Stun") || c->causes("Asleep") ||
            c->causes("Paralysis") || c->causes("Confusion") || c->causes("Occupied")) {
            return true;
        }
    }
    return false;
}

int Character::conditionModifier(const std::string& attributeId) const {
    // AbilityContainerPassive.getModifierToAttributeFromComponents + Condition.getModifierToAttribute
    int total = 0;
    for (const ConditionDef* c : conditions_) {
        for (const std::string& a : c->primaryAffectedAttributes) {
            if (a == attributeId) {
                total += c->primaryMagnitude;
                break;
            }
        }
        for (const std::string& a : c->secondaryAffectedAttributes) {
            if (a == attributeId) {
                total += c->secondaryMagnitude;
                break;
            }
        }
    }
    return total;
}

bool Character::clearAtEndOfTurn(const ConditionDef& c) {
    // Condition.clearAtEndOfTurn: los de un turno, o una salvación (2d6 + atributo, 1 repetición) si se puede.
    if (c.singleTurnEndOfTurn) return true;
    if (c.chanceToSaveEachTurn && !c.saveAttribute.empty()) {
        return testRandomVsStatic(services_.gameRandom(), currentValue(c.saveAttribute), attributeName(findAttribute(c.saveAttribute)),
                                  c.saveDifficulty)
            .success;
    }
    return false;
}

bool Character::clearAtEndOfCombat(const ConditionDef& c) {
    if (!c.autoClearAtEndOfCombat && !clearAtEndOfTurn(c)) return c.singleTurnStartOfTurn;
    return true;
}

void Character::clearStartOfTurnConditions() {
    const std::vector<const ConditionDef*> list = conditions_;
    for (const ConditionDef* c : list) {
        if (c->singleTurnStartOfTurn) deleteCondition(c);
    }
}

void Character::clearEndOfTurnConditions() {
    const std::vector<const ConditionDef*> list = conditions_;
    for (const ConditionDef* c : list) {
        if (clearAtEndOfTurn(*c)) deleteCondition(c);
    }
}

void Character::clearEndOfCombatConditions() {
    const std::vector<const ConditionDef*> list = conditions_;
    for (const ConditionDef* c : list) {
        if (clearAtEndOfCombat(*c)) deleteCondition(c);
    }
}

void Character::clearRestConditions() {
    const std::vector<const ConditionDef*> list = conditions_;
    for (const ConditionDef* c : list) {
        if (c->restClears || clearAtEndOfCombat(*c)) deleteCondition(c);
    }
}

// ---------------------------------------------------------------------------------------------
// Muerte, curación y efectos

void Character::kill() {
    setCurrentValue("ATT_Vitality", 0);
    setCurrentValue("ATT_Wounds", 0);
    deathTrigger();
}

std::string Character::deathTrigger() {
    if (!deathTriggerFired_) {
        deathTriggerFired_ = true;
        services_.runScriptAs(*this, def_->deathTrigger);
    }
    fireTriggers(TriggerEvent::Dead);
    if (combatParty_) {
        const std::vector<Character*> members = combatParty_->members;
        for (Character* m : members) {
            if (m != this) m->fireTriggers(TriggerEvent::AllyDead);  // fireAllyDeadTrigger
        }
    }
    return name_ + " is out of this fight!\n";
}

void Character::makeBloody() {
    if (vitality() > 0 && wounds() > 1) takeDamage(Damage(vitality() + 1));
}

void Character::resurrect() {
    if (isDead()) setCurrentValue("ATT_Wounds", 1);
}

std::string Character::addVitality(int amount) {
    const int damage = maxVitality() - vitality();  // getCurrentVitalityDamage
    addToCurrentValue("ATT_Vitality", amount);
    const std::string text = damage == 0 ? "+0 Vitality." : (damage < amount ? "+" + std::to_string(damage) + " Vitality." : "+" + std::to_string(amount) + " Vitality.");
    services_.bark(*this, text, CharacterServices::BarkKind::Positive);
    services_.combatLog(nameColored() + ": " + text, nameColored() + " healed " + text);
    return text;
}

void Character::addAttunement(int amount) {
    // Character.addAttunement (con su aviso)
    const int missing = maxAttunement() - attunement();
    addToCurrentValue("ATT_Attunement", amount);
    const std::string text = missing == 0 ? "+0 Attunement." : (missing < amount ? "+" + std::to_string(missing) + " Attunement." : "+" + std::to_string(amount) + " Attunement.");
    services_.bark(*this, text, CharacterServices::BarkKind::Positive);
}

void Character::fireEffectOnSelf(const std::string& effectId) {
    if (const EffectDef* e = data_.effect(effectId)) receiveEffect(*e, this);
}

void Character::receiveEffect(const EffectDef& e, Character* user) {
    // Effect.fireEffect(user, target = this)
    Random& random = services_.gameRandom();
    services_.runScriptAs(*this, e.triggerOnTarget);
    // testSave: 2d6 + atributo del objetivo contra 2d6 + atributo del que lo lanza.
    if (user && !e.targetAttribute.empty() && !e.userAttribute.empty()) {
        if (testRandomVsRandom(random, currentValue(e.targetAttribute), e.targetAttribute, user->currentValue(e.userAttribute), e.userAttribute)
                .success) {
            services_.bark(*this, "Saved: " + e.title, CharacterServices::BarkKind::Positive);
            return;
        }
    }
    if (e.randomizeCondition && !e.addedConditions.empty()) {
        addCondition(e.addedConditions[static_cast<size_t>(random.range(0, static_cast<int>(e.addedConditions.size())))]);
    } else {
        for (const std::string& c : e.addedConditions) addCondition(c);
    }
    for (const std::string& c : e.removedConditions) removeCondition(c);
    for (const std::string& base : e.removedBaseConditions) {
        conditions_.erase(std::remove_if(conditions_.begin(), conditions_.end(), [&](const ConditionDef* c) { return c->causes(base.c_str()); }),
                          conditions_.end());
    }
    if (user) {
        for (const std::string& fx : e.tileParticleEffects) services_.setTileObject(user->tileX(), user->tileY(), fx);
        for (const std::string& fx : e.userParticleEffects) user->setCombatEffect(fx, this);
    }
    for (const std::string& fx : e.targetParticleEffects) setCombatEffect(fx, nullptr);
    int bonus = 0;
    if (user && e.addNumericalBonus && !e.userAttribute.empty()) bonus = user->currentValue(e.userAttribute);
    audio::playSound(e.soundEffects);
    if (e.maxDamage != 0) {
        const int lo = e.minDamage + bonus;
        const int hi = std::max(lo, e.maxDamage + bonus);
        takeDamage(Damage(rollVariable(random, lo, hi), e.damageTypes, nameColored(), user ? user->nameColored() : ""));
    }
    if (e.maxHealing != 0) {
        const int lo = e.minHealing + bonus;
        const int hi = std::max(lo, e.maxHealing + bonus);
        addVitality(rollVariable(random, lo, hi));
    }
    if (e.maxAttunement != 0) {
        const int lo = e.minAttunement + bonus;
        const int hi = std::max(lo, e.maxAttunement + bonus);
        addAttunement(rollVariable(random, lo, hi));
    }
}

void Character::setCombatEffect(const std::string& effectName, Character* target) {
    // VisualEffectsControl.setCombatEffectFromString: destellos, partículas (rayos, relámpagos, auras, bolas de
    // fuego, rociadas…) y la luz que dan algunos.
    if (effectName.empty()) return;
    if (!target) target = this;
    const std::string effect = text::upper(effectName);
    const EffectColors& colors = services_.effectColors();
    Particles& p = effects_.particles();
    // getAreaOfEffectBaseTile: la casilla base de la zona del hechizo o de la maniobra (en píxeles).
    int baseX = 0, baseY = 0;
    auto baseTile = [&]() {
        for (const AbilitySlot* s : {&spellSlot_, &maneuverSlot_}) {
            if (s->hasArea && s->area.baseX >= 0) {
                baseX = s->area.baseX * 16;
                baseY = s->area.baseY * 16;
                return true;
            }
        }
        return false;
    };
    const int ox = emitterX(), oy = emitterY();
    const int tx = target->emitterX(), ty = target->emitterY();
    if (effect == "POSITIVEFLASH") {
        effects_.setPositiveFlash();
    } else if (effect == "NEGATIVEFLASH") {
        effects_.setNegativeFlash();
    } else if (effect == "DAMAGEFLASH") {
        effects_.setDamageFlash();
    } else if (effect == "RAY") {
        p.addRay(ox, oy, tx, ty, colors);
    } else if (effect == "LIGHTNING") {
        effects_.setEffectsLighting(1.0f);
        p.addLightning(ox, oy, tx, ty, colors);
    } else if (effect == "BLOOD") {
        p.addBlood(static_cast<float>(ox), static_cast<float>(oy), colors);
    } else if (effect == "SPARKS" || effect == "ACID") {
        p.addSweat(static_cast<float>(ox), static_cast<float>(oy + 4), colors);
    } else if (effect == "FIREFLASHMEDIUM") {
        p.addFireFlashMedium(tx, ty, colors);  // (en el sistema del que lo lanza, sobre el objetivo)
        effects_.setEffectsLighting(1.0f);
    } else if (effect == "HOMING") {
        p.addHoming(ox, oy, tx, ty, colors);
    } else if (effect == "SHAKESCREEN") {
        effects_.setShaken();
    } else if (effect == "FIREBALL") {
        // setFireball: en la casilla base de la zona o, si no hay, en el objetivo.
        int fx = ox, fy = oy;
        if (baseTile()) {
            fx = baseX;
            fy = baseY;
        } else if (targetOpponent_) {
            fx = targetOpponent_->pixelX();
            fy = targetOpponent_->pixelY();
        }
        p.addFireball(fx, fy, colors);
    } else if (effect == "AURAGREEN") {
        p.addAura(Particles::Aura::Green, ox, oy, colors);
    } else if (effect == "AURARED") {
        p.addAura(Particles::Aura::Red, ox, oy, colors);
    } else if (effect == "AURAFIRE") {
        p.addFireball(ox, oy, colors);
    } else if (effect == "AURAICE") {
        p.addAura(Particles::Aura::Ice, ox, oy, colors);
    } else if (effect == "SPRAYFIRELINE" || effect == "SPRAYFIRECONE" || effect == "SPRAYICECONE" || effect == "SPRAYACIDLINE" ||
               effect == "SPRAYICELINE" || effect == "SPRAYACIDCONE") {
        if (baseTile()) {  // (solo con una zona elegida)
            Particles::Spray kind = Particles::Spray::FireLine;
            if (effect == "SPRAYFIRECONE") kind = Particles::Spray::FireCone;
            else if (effect == "SPRAYICECONE") kind = Particles::Spray::IceCone;
            else if (effect == "SPRAYACIDLINE") kind = Particles::Spray::AcidLine;
            else if (effect == "SPRAYICELINE") kind = Particles::Spray::IceLine;
            else if (effect == "SPRAYACIDCONE") kind = Particles::Spray::AcidCone;
            p.addSpray(kind, ox, oy, baseX, baseY, colors);
        }
    } else if (effect == "SPLASHACIC") {  // (sic: con la errata del original, "SplashAcid" no hace nada)
        p.addSplashAcid(ox, oy, colors);
    } else if (effect == "SPLASHPOISON") {
        p.addSplashPoison(ox, oy, colors);
    } else if (effect != "SHIELDGREEN") {
        static std::vector<std::string> reported;  // MainControl.logError("Malformed visual effect id")
        if (std::find(reported.begin(), reported.end(), effect) == reported.end()) {
            reported.push_back(effect);
            logInfo("Efecto visual desconocido: %s (también en el original)", effect.c_str());
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Daño (Character.takeDamage) y moral

void Character::playAttackSound() {
    // Character.playAttackSound: el del arma (golpe o arco), el del personaje o un puñetazo.
    if (Item* weapon = currentWeapon()) {
        if (weapon->isType(ItemType::RangedWeapon)) audio::playRandomSound({"WeaponBow1", "WeaponBow2", "WeaponBow3"});
        else audio::playRandomSound({"WeaponSwing1", "WeaponSwing2", "WeaponSwing3", "WeaponSwing4"});
    } else if (!def_ || def_->attackSound.empty()) {
        audio::playSound("WeaponUnarmed1");
    } else {
        audio::playSound(def_->attackSound);
    }
}

void Character::playDeathSound() {
    // Character.playDeathSound: el del personaje, el de su raza o "DeathNormal".
    std::string sound = def_ ? def_->deathSound : "";
    if (sound.empty()) {
        if (race_) sound = race_->deathSound;
    }
    audio::playSound(sound.empty() ? "DeathNormal" : sound);
}

void Character::takeDamage(Damage damage, bool addBark) {
    // Damage.modulateDamageByResistance
    if (damage.isPhysical()) damage.modulate(currentValue("ATT_ResAnyPhysical"), "Physical");
    else damage.modulate(currentValue("ATT_ResAnyEnergy"), "Energy");
    if (damage.isMagical()) damage.modulate(currentValue("ATT_ResAnyMagic"), "Magical");
    else damage.modulate(currentValue("ATT_ResAnyNonMagical"), "Non-Magical");
    for (const std::string& type : damage.types()) {
        if (const char* attribute = resistanceAttribute(type)) damage.modulate(currentValue(attribute), type);
    }
    int amount = damage.amount();
    services_.combatLog(nameColored() + " took damage: " + std::to_string(amount), damage.verbose());
    if (isDead()) amount = 0;
    if (addBark) {
        for (const std::string& line : damage.resultStrings()) services_.bark(*this, line, CharacterServices::BarkKind::Negative);
    }
    if (amount == 0) return;
    effects_.setDamageFlash();
    // (triggerAnyDamage: pendiente)
    int woundDamage = 0;
    if (vitality() > amount) {
        addToCurrentValue("ATT_Vitality", -amount);
    } else if (vitality() > 0) {
        woundDamage = amount - vitality();
        setCurrentValue("ATT_Vitality", 0);
    } else {
        woundDamage = amount;
    }
    if (woundDamage > 0) {
        if (woundDamage < wounds() && !isBloodied()) {
            fireEffectOnSelf("EFF_CauseInjury");
            services_.bark(*this, "Bloodied!", CharacterServices::BarkKind::Negative);
            rollMoral();
        }
        addToCurrentValue("ATT_Wounds", -woundDamage);
        effects_.particles().addBlood(static_cast<float>(emitterX()), static_cast<float>(emitterY()), services_.effectColors());
        if (damage.isSlashing()) audio::playRandomSound({"HitSevereSlashing1", "HitSevereSlashing2"});
        else audio::playRandomSound({"HitSevereGeneric1", "HitSevereBlunt1"});
    } else if (currentArmor() && damage.hasSoaked()) {
        if (currentArmor()->isHeavyWeight()) audio::playRandomSound({"HitArmorHeavy1", "HitArmorHeavy2"});
        else audio::playRandomSound({"HitArmorLight1", "HitArmorLight2"});
    } else {
        audio::playRandomSound({"HitLight1", "HitLight2", "HitLight3"});
    }
    const DifficultyDef* difficulty = services_.difficultySettings();
    if (difficulty && difficulty->cannotDie && mainCharacter_ && wounds() <= 0) setCurrentValue("ATT_Wounds", 1);
    if (isPaperDoll()) setDynamicAnimation(inCombat_ && isAlert() ? "ANI_WoundedComplex" : "ANI_WoundedComplexUnarmed");
    else setDynamicAnimation("ANI_BaseWounded");
    if (isDead()) {
        playDeathSound();
        effects_.setShaken();
        fireEffectOnSelf("EFF_CauseInjury");
        services_.combatLog(nameColored() + (pc_ ? " is Knocked Out" : " is Dead"), nameColored() + (pc_ ? " is Knocked Out" : " is Dead"));
        if (combatParty_) {
            for (Character* m : combatParty_->members) m->rollMoral();
        }
        deathTrigger();
    }
}

void Character::rollMoral() {
    // Character.rollMoral: Voluntad contra 6 (+1 malherido, +1 si es el último en pie, +3 si no está en cuerpo
    // a cuerpo). Los PJ que se quedan solos no la tiran.
    if (isDead() || !inCombat_) return;
    int alive = 0;
    if (combatParty_) {
        for (const Character* m : combatParty_->members) alive += m->isDead() ? 0 : 1;
    }
    const bool alone = combatParty_ != nullptr && alive <= 1;
    if (alone && pc_) return;
    int difficulty = 6;
    if (isBloodied()) ++difficulty;
    if (alone) ++difficulty;
    if (!inMelee_) difficulty += 3;
    if (!testRandomVsStatic(services_.gameRandom(), currentValue("ATT_Will"), attributeName(findAttribute("ATT_Will")), difficulty).success) {
        addCondition("CON_Panic");
    }
}

void Character::applyBleedingOrPoison(const char* name) {
    // applyBleeding / applyPoison: 1 a máx(1, techo(vitalidad máxima / 5)) (con la división entera del original).
    int top = static_cast<int>(std::ceil(static_cast<float>(maxVitality() / 5)));
    if (top < 1) top = 1;
    Damage damage(rollVariable(services_.gameRandom(), 1, top));
    services_.bark(*this, name, CharacterServices::BarkKind::Negative);
    takeDamage(damage);
}

// ---------------------------------------------------------------------------------------------
// Turnos

void Character::startOfCombatUpkeep() {
    clearEffectsBarksAndAnimations();
    inCombat_ = true;
    resetPhysics();
    fireTriggers(TriggerEvent::CombatStart);
}

void Character::endOfCombatUpkeep() {
    inMelee_ = false;
    inCombat_ = false;
    flanked_ = false;
    deathTriggerFired_ = false;
    fireTriggers(TriggerEvent::CombatEnd);
    endOfTurnUpkeep();
    startOfRoundUpkeep();
    opponentParty_ = nullptr;  // clearCombatParties
    combatParty_ = nullptr;
    cooldown_ = 0;
    clearTargetOpponent();
    clearNavigationCourse();
    clearUpcomingAttack();
    clearEffectsBarksAndAnimations();
    currentOrder_ = lastAction_ = Order::None;  // new CombatOrders
    physics_.clearStates();
    clearEndOfCombatConditions();
}

void Character::startOfRoundUpkeep() {
    hasActed_ = false;
    planning_ = false;
    passing_ = false;
    waitInCombat_ = false;
    holdingAction_ = false;
    currentOrder_ = Order::None;
    autoResolveRemainingTurn_ = false;
    moveAlongCombatPath = false;
    hasHeldActionThisTurn_ = false;
    clearNavigationCourse();
    resetCombatMoves();
}

void Character::startOfTurnUpkeep() {
    planning_ = true;
    if (holdingAction_) {
        holdingAction_ = false;
        resetCombatMoves();
        return;
    }
    fireTriggers(TriggerEvent::StartOfTurn);
    clearStartOfTurnConditions();
    // applyRegeneration
    if (const int regeneration = currentValue("ATT_Regeneration"); regeneration > 0 && maxVitality() - vitality() != 0) addVitality(regeneration);
    if (hasBaseCondition("Bleeding")) applyBleedingOrPoison("Bleeding");
    if (hasBaseCondition("Poison")) applyBleedingOrPoison("Poison");
    decrementCooldown();
}

void Character::endOfTurnUpkeep() {
    if (holdingAction_) return;
    clearEndOfTurnConditions();
    chargeDirection_ = -1;  // clearChargeMoveCounter
    chargeCount_ = 0;
    clearAreaEffectSelection();
    cascadeCount_ = 0;  // clearCascadeCounter
}

int Character::rollInitiative() {
    int value = rollStandard(services_.gameRandom(), 0, currentValue("ATT_Initiative")).result();
    if (isVulnerable()) value -= 7;
    currentInitiative_ = value;
    return currentInitiative_;
}

void Character::resetCombatMoves() {
    // resetAttributeToAbsoluteMax de los movimientos y los ataques.
    for (const char* id : {"ATT_Movement", "ATT_Attacks"}) {
        const int index = findAttribute(id);
        if (index >= 0) attributes_[static_cast<size_t>(index)].drain = 0;
    }
}

void Character::clearAllCombatMoves() {
    clearCombatMovesButNotAttacks();
    setCurrentValue("ATT_Attacks", 0);
}

void Character::decrementCombatMoves() {
    if (remainingCombatMoves() > 0) {
        addToCurrentValue("ATT_Movement", -1);
        if (remainingAttacks() > 1) setCurrentValue("ATT_Attacks", 1);
    } else {
        setCurrentValue("ATT_Attacks", 0);
    }
}

bool Character::canCharacterCombatMove() const {
    if (isDead() || isImmobilized() || !isAlert()) return false;
    return hasRemainingCombatMovesOrAttacks();
}

void Character::combatMove() {
    // ChargeMoveCounter.updateCounter: hasta 3 pasos seguidos en la misma dirección (al 4.º vuelve a 0).
    if (chargeDirection_ == facing_ && chargeCount_ < 3) {
        ++chargeCount_;
    } else {
        chargeDirection_ = facing_;
        chargeCount_ = 0;
    }
    currentOrder_ = Order::Moving;
}

int Character::chargeBonus() const {
    if (!charging()) return 0;
    return chargeCount_ + currentValue("ATT_ChargeBonus");
}

bool Character::shouldYouAutoResolveMyActions() const {
    if (!pc_) return true;
    if (isOccupied()) return true;
    return autoResolveRemainingTurn_;
}

std::string Character::printInitiativeStatus() const {
    if (isDead()) return "KO";
    if (hasActed_) return "Acted";
    return "Ready";
}

bool Character::shouldIMove() {
    if (isPanicked() && inMelee_ && hasRemainingCombatMovesOrAttacks()) return true;
    // hasSpellToAutoCast / hasManueverToAutoUse: si tiene algo que usar desde donde está, no se mueve.
    if (hasRemainingCombatMovesOrAttacks() && !isTargetInRange() && !tryToSetCombatAutoUseComponent(Slot::Spells)) {
        return !tryToSetCombatAutoUseComponent(Slot::Maneuvers);
    }
    return false;
}

ActionResult Character::resolveActionAutomated() {
    if (tryToSetCombatAutoUseComponent(Slot::Spells)) {
        castSpellOrder();
        return resolveAction();
    }
    if (tryToSetCombatAutoUseComponent(Slot::Maneuvers)) {
        useAbilityOrder();
        return resolveAction();
    }
    return resolveAction();
}

ActionResult Character::dealWithIllegalOrder(ActionResult action) {
    if (pc_) {
        currentOrder_ = Order::None;
        services_.addPopUpOK(action.result);
    } else {
        defend();
        logError("A la IA se le dio una orden imposible: %s", action.result.c_str());
    }
    return action;
}

std::string Character::setDefendCondition() {
    addCondition("CON_Defending");
    return nameColored() + " fights defensivly and gains +" + std::to_string(currentValue("ATT_DefendBonus")) + " to Dodge until next turn!";
}

ActionResult Character::resolveAction() {
    if (waitInCombat_) {
        waitInCombat_ = false;
        return {true, true, ""};
    }
    Order order = currentOrder_;
    if (order == Order::Repeating) {
        if (lastAction_ == Order::None) return {false, false, "There is no valid action to repeat!"};
        order = lastAction_;
    }
    hasActed_ = true;
    planning_ = false;
    auto info = [&](const std::string& text) { services_.bark(*this, text, CharacterServices::BarkKind::Info); };
    if (isDead()) {
        clearAllCombatMoves();
        return {true, true, ""};
    }
    if (passing_) {
        clearAllCombatMoves();
        passing_ = false;
        autoResolveRemainingTurn_ = true;
        return {true, true, name_ + " passes!"};
    }
    if (!isAlert()) {
        clearAllCombatMoves();
        setAlert();
        autoResolveRemainingTurn_ = true;
        return {true, true, name_ + " recovers from surprise!"};
    }
    if (isOccupied()) {
        clearAllCombatMoves();
        autoResolveRemainingTurn_ = true;
        info(isPanicked() ? "!" : "?");
        return {true, true, name_ + " is occupied!"};
    }
    if (holdingAction_) {
        clearAllCombatMoves();
        info("Holding");
        return {true, true, name_ + " Holds", name_ + " holds " + hisHer() + " action."};
    }
    auto keepPlanning = [&]() {
        if (hasRemainingCombatMovesOrAttacks()) {
            hasActed_ = false;
            planning_ = true;
            currentOrder_ = Order::None;
            return true;
        }
        return false;
    };
    switch (order) {
        case Order::Defending:
            clearAllCombatMoves();
            autoResolveRemainingTurn_ = true;
            fireTriggers(TriggerEvent::Defending);
            return {true, true, name_ + " Defends", setDefendCondition()};
        case Order::Swap:
            if (hasFlag("activateFreeSwap")) decrementCombatMoves();
            else clearAllCombatMoves();
            if (keepPlanning()) clearHidden();
            else autoResolveRemainingTurn_ = true;
            info("Shifting");
            return {true, true, name_ + " Shifts ", name_ + " forces " + himHer() + "self forwards!"};
        case Order::Moving:
            if (inMelee_ && !hasFlag("activateEvasion")) {
                clearAllCombatMoves();
                info("Disengages");
                return {true, true, name_ + " Disengages", name_ + " disengages from melee."};
            }
            decrementCombatMoves();
            if (!keepPlanning()) autoResolveRemainingTurn_ = true;
            return {true, true, ""};
        case Order::UsingAbility: {
            ActionResult r = useCurrentComponent(Slot::Maneuvers);
            if (!r.performed) dealWithIllegalOrder(r);
            else keepPlanning();
            return r;
        }
        case Order::CastingSpell: {
            if (slotComponents(Slot::Spells).empty()) {
                ActionResult r{false, true, name_ + " knows no spells!"};
                dealWithIllegalOrder(r);
                return r;
            }
            if (!spellSlot_.current || !spellSlot_.current->useInCombat) {
                ActionResult r{false, true, "This spell cannot be cast now!"};
                dealWithIllegalOrder(r);
                return r;
            }
            clearHidden();
            ActionResult r = useCurrentComponent(Slot::Spells);
            if (!r.performed) dealWithIllegalOrder(r);
            else keepPlanning();
            return r;
        }
        default:
            setOrder(Order::Attacking);  // combatOrders.attack
            return beginAttack();
    }
}

// ---------------------------------------------------------------------------------------------
// Objetivo, alcance y valores de combate

void Character::setTargetOpponent(Character* target) {
    if (!isNPCHostile(target)) {
        logError("Se intenta poner a un aliado como objetivo (%s)", id_.c_str());
        targetOpponent_ = nullptr;
        return;
    }
    targetOpponent_ = target;
    if (targetOpponent_) turnToTarget();
}

void Character::turnToTarget() {
    if (targetOpponent_) turnToPoint(targetOpponent_->tileX(), targetOpponent_->tileY());
}

int Character::range() const {
    const Item* weapon = currentWeapon();
    return weapon ? weapon->range() : 1;
}

float Character::rangeToTargetOpponent() const {
    if (!targetOpponent_) return 0.0f;
    return linearDistance(tileX_, tileY_, targetOpponent_->tileX(), targetOpponent_->tileY());
}

bool Character::isTargetInRange() const {
    if (!targetOpponent_) return false;
    return rangeToTargetOpponent() <= static_cast<float>(range());
}

bool Character::usingRangedWeaponInMelee() const { return isWeaponRanged() && inMelee_ && !hasFlag("activatePointBlankShot"); }

bool Character::hasValidTarget() const {
    if (!targetOpponent_ || targetOpponent_->isDead() || !isTargetInRange() || usingRangedWeaponInMelee() || targetOpponent_->isHidden()) {
        return false;
    }
    return true;
}

ActionResult Character::noTargetResult() {
    // getNoTargetResult
    if (!hasValidTarget()) {
        auto info = [&](const std::string& text) { services_.bark(*this, text, CharacterServices::BarkKind::Info); };
        if (!targetOpponent_) info("No target!");
        else if (!isTargetInRange()) info("Can't reach target!");
        else if (usingRangedWeaponInMelee()) info("Cannot fire in melee!");
    }
    return {false, false, name_ + " does not have a valid target!"};
}

void Character::toggleOptimalWeapon() {
    if (inMelee_) toggleMeleeWeapon();
    else if (currentRangedWeapon()) {
        if (hasAmmo()) toggleRangedWeapon();
        else toggleMeleeWeapon();
    } else {
        toggleMeleeWeapon();
    }
}

void Character::setNearbyAllyCount(int count) {
    const int before = phalanxDodgeBonus();
    nearbyAllies_ = count;
    if (pc_ && phalanxDodgeBonus() > 0 && phalanxDodgeBonus() != before) {
        services_.bark(*this, "Phalanx: " + std::to_string(phalanxDodgeBonus()) + " Dodge", CharacterServices::BarkKind::Positive);
    }
}

int Character::phalanxDodgeBonus() const {
    if (!currentShieldIfInHand()) return 0;
    const int cap = currentValue("ATT_PhalanxBonus");
    return nearbyAllies_ > cap ? cap : nearbyAllies_;
}

NumericContainer Character::dodgeSkillContainer() const {
    NumericContainer c;
    if (isVulnerable()) {
        c.add("Vulnerable", -2);
        return c;
    }
    const int dodge = currentValue("ATT_Dodge");
    if (dodge > 0) c.add(attributeName(findAttribute("ATT_Dodge")), dodge);
    if (const Item* shield = currentShieldIfInHand()) c.add("Shield", shield->soak() + currentValue("ATT_ArmDodgeShield"));
    c.add(attributeName(findAttribute("ATT_PhalanxBonus")), phalanxDodgeBonus());
    if (!currentArmor()) c.add(attributeName(findAttribute("ATT_ArmDodgeUnarmored")), currentValue("ATT_ArmDodgeUnarmored"));
    if (isDefending()) c.add(attributeName(findAttribute("ATT_DefendBonus")), currentValue("ATT_DefendBonus"));
    return c;
}

NumericContainer Character::attackSkillAndModifiers(const AbilityDef* maneuver) const {
    NumericContainer c;
    adjustedAttackSkill(c);
    if (!targetOpponent_) return c;
    if (maneuver) {
        if (maneuver->addManeuverBonus) c.add(attributeName(findAttribute("ATT_HitCombatManeuvers")), currentValue("ATT_HitCombatManeuvers"));
        c.add("Maneuver", maneuver->toHitBonus);
    }
    if (rangeToTargetOpponent() == 1.0f && targetOpponent_->isFlanked()) {
        c.add(attributeName(findAttribute("ATT_FlankingBonus")), currentValue("ATT_FlankingBonus"));
    }
    c.add("Charging", chargeBonus());
    c.add("Hidden", isHidden() ? 2 : 0);  // getHiddenBonusToHit
    if (isWeaponRanged() && inMelee_) c.add("Ranged in Melee", -2);  // applyRangedInMeleePenalty
    return c;
}

int Character::rollSoak() { return rollVariable(services_.gameRandom(), 0, soak()); }

int Character::criticalChance() const {
    // getCriticalChance (rareza del original: el bonificador sin armas se suma cuando SÍ hay arma, y entonces
    // ya no se mira el tipo de arma).
    int chance = currentValue("ATT_Critical");
    const Item* weapon = currentWeapon();
    if (weapon) return chance + currentValue("ATT_CriticalBonusUnarmed");
    return chance;  // sin arma, ningún tipo coincide
}

float Character::critMultiplier() const {
    const Item* weapon = currentWeapon();
    return weapon ? weapon->critMultiplier() : 2.0f;
}

bool Character::isBackstabber() const { return hasFlag("makeBackstabber"); }

int Character::bonusRerollsFromMisses() const {
    // MissCounter.getBonusRerolls: con más de un fallo seguido, tantos dados extra como fallos (con tope).
    int bonus = misses_ > 1 ? misses_ : 0;
    const DifficultyDef* d = services_.difficultySettings();
    const int cap = d ? d->maxMissSmoothing : 1;
    return bonus > cap ? cap : bonus;
}

int Character::toHitRerolls() const {
    const DifficultyDef* d = services_.difficultySettings();
    if (pc_) return bonusRerollsFromMisses() + (d ? d->playerRerolls : 1);
    return d ? d->enemyRerolls : 1;
}

int Character::damageRerolls() const {
    const DifficultyDef* d = services_.difficultySettings();
    if (pc_) return bonusRerollsFromMisses() + (d ? d->playerDamageRerolls : 1);
    return d ? d->enemyDamageRerolls : 1;
}

Damage Character::rollCombatDamage(const AbilityDef* maneuver) {
    const int bonus = weaponAndUnarmedDamageBonus(maneuver);
    const Item* weapon = currentWeapon();
    int lo = 1, hi = 1 + bonus;
    if (weapon) {
        const bool ammo = needsAmmo() && hasAmmo();
        lo = weapon->minDamage() + bonus + (ammo ? currentAmmo()->minDamage() : 0);
        hi = weapon->maxDamage() + bonus + (ammo ? currentAmmo()->maxDamage() : 0);
    }
    std::vector<std::string> types = damageTypes();
    if (types.empty()) types.push_back("Blunt");
    const int amount = rollVariable(services_.gameRandom(), lo, hi, damageRerolls());
    return Damage(amount, types, targetOpponent_ ? targetOpponent_->nameColored() : "", nameColored());
}

int Character::powerLevel() const {
    // getPowerLevel: atributos, +10 por hechizo o maniobra, daño máximo del arma y armadura.
    auto m = [&](const char* id) { return maxValue(id); };
    int total = m("ATT_Strength") + m("ATT_Agility") + m("ATT_Fortitude") + m("ATT_Intellect") + m("ATT_Presence") + m("ATT_Attunement") +
                m("ATT_Dodge") + m("ATT_Will") + m("ATT_Toughness") + m("ATT_Initiative") + m("ATT_Melee") + m("ATT_Ranged") +
                m("ATT_DamageBonus") * 2 + m("ATT_Soak") + m("ATT_Wounds") * 2;
    total += 10 * static_cast<int>(spells_.size());
    total += 10 * static_cast<int>(abilitiesOfKind(AbilityKind::Maneuver).size());
    if (const Item* weapon = currentWeapon()) total += weapon->maxDamage();
    if (const Item* armor = currentArmor()) total += armor->soak();
    return total;
}

std::string Character::printBasicCombatStats() const {
    return text::nameValuePair("Vitality", std::to_string(vitality())) + "\n" + text::nameValuePair("Wounds", std::to_string(wounds())) + "\n" +
           text::nameValuePair("Soak", soakString()) + "\n" + text::nameValuePair("Dodge", text::plusMinus(dodgeSkill())) + "\n";
}

std::string Character::combatDescription() const {
    if (isDefenceless()) return fullNameUpper() + " is Defenceless.";
    if (isFlatFooted()) return fullNameUpper() + " is Flat-Footed.";
    if (isOccupied()) return fullNameUpper() + " is Occupied.";
    if (!targetOpponent_) return fullNameUpper() + " has no target.";
    if (usingRangedWeaponInMelee()) return "Cannot use a ranged weapon in melee";
    std::string s = std::string(tags::kHeader) + text::upper(targetOpponent_->name()) + tags::kHeaderClose + "\n";
    s += targetOpponent_->printBasicCombatStats();
    if (!isTargetInRange()) s += "\nOut of range";
    if (targetOpponent_->isVulnerable()) s += std::string("\n") + colorTag() + "DEFENCELESS</color>";
    return s;
}

// ---------------------------------------------------------------------------------------------
// Ataques

std::unique_ptr<Item> Character::payAmmoForAttack() {
    if (!needsAmmo()) return nullptr;
    if (!hasAmmo()) {
        if (!pc_) logError("%s no tiene munición", id_.c_str());
        return nullptr;
    }
    // Inventory.setCurrentItemAndRemove: una de la munición preferida.
    Item* found = inventory_->find(preferredAmmo_);
    if (!found) return nullptr;
    inventory_->setCurrent(found);
    std::unique_ptr<Item> ammo = inventory_->removeCurrentItem();
    if (ammo && ammo->isRecoverable() && pc_ && testPercentile(services_.gameRandom(), currentValue("ATT_ArrowRecoveryChance"))) {
        // La flecha se recupera: va al botín del final del combate (el original da el mismo objeto a los dos).
        services_.addItemToLootBuffer(std::make_unique<Item>(*ammo));
    }
    return ammo;
}

void Character::setWeaponAttackAnimation() {
    if (!isPaperDoll()) {
        setDynamicAnimation("ANI_AttackBase");
        return;
    }
    if (const Item* weapon = currentWeapon()) setDynamicAnimation(weapon->attackAnimation());
    else setDynamicAnimation("ANI_AttackPunch");
}

void Character::setWeaponAttackFinishAnimation() {
    if (!isPaperDoll()) {
        setDynamicAnimation("ANI_AttackBaseFinish");
        return;
    }
    if (const Item* weapon = currentWeapon()) setDynamicAnimation(weapon->attackFinishAnimation());
    else setDynamicAnimation("ANI_AttackPunchFinish");
}

ActionResult Character::beginAttack(const AbilityDef* maneuver) {
    if (!hasValidTarget()) return noTargetResult();
    if (needsAmmo() && !hasAmmo()) {
        if (pc_) services_.bark(*this, "Out of ammo!", CharacterServices::BarkKind::Info);
        return {false, false, name_ + " is out of ammo!"};
    }
    // new AttackResolution(this, contenedor de maniobras o null)
    std::unique_ptr<AttackResolution, AttackDeleter> attack(new AttackResolution());
    attack->maneuver = maneuver && maneuver->kind == AbilityKind::Maneuver ? maneuver : nullptr;
    attack->attacker = this;
    attack->target = targetOpponent_;
    attack->missile = payAmmoForAttack();
    attack->baseDamage = rollCombatDamage(attack->maneuver);
    attack->combatSkill = attackSkillAndModifiers(attack->maneuver);
    attack->targetSoak = targetOpponent_->rollSoak();
    attack->targetDodge = targetOpponent_->dodgeSkillContainer();
    attack->charge = charging();
    if (!isWeaponRanged()) {
        physics_.setTargetHalfway(targetOpponent_->pixelX(), targetOpponent_->pixelY(), 6.0f);
    } else {
        effects_.particles().addArrow(emitterX(), emitterY(), targetOpponent_->emitterX(), targetOpponent_->emitterY(), services_.effectColors());
    }
    clearCombatMovesButNotAttacks();
    addToCurrentValue("ATT_Attacks", -1);  // decrementAttacks
    playAttackSound();
    upcomingAttack_ = std::move(attack);
    setWeaponAttackAnimation();
    if (hasRemainingCombatMovesOrAttacks()) planning_ = true;
    return {true, true, ""};
}

ActionResult Character::resolveAttack() {
    if (!hasValidTarget()) {
        clearUpcomingAttack();
        return {false, false, name_ + " does not have a valid target.", "Attack failed: " + name_ + " does not have a valid target."};
    }
    if (upcomingAttack_) {
        std::unique_ptr<AttackResolution, AttackDeleter> attack = std::move(upcomingAttack_);
        return attack->resolve();
    }
    return {false, false, name_ + " does not have a valid target.", "Attack failed: " + name_ + " does not have a valid target."};
}

void Character::applyImpulsePush(Character& other) { physics_.applyImpulsePush(other.physics_, services_.gameRandom()); }

void Character::clearEffectsBarksAndAnimations() {
    animations_.clearDynamic();
    effects_.reset();
    barks_.clear();
    tacticalHoverText_.clear();
}

std::pair<int, int> Character::popNavigationNode() {
    if (course_.empty()) return {tileX_, tileY_};
    const std::pair<int, int> node = course_.front();
    course_.erase(course_.begin());
    return node;
}

}  // namespace skald
