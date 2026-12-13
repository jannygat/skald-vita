// Character: la parte de "objeto del mundo" (posición, física, orientación, animaciones) y de PNJ (alerta,
// hostilidad, facciones, sigilo, scripts propios). En el original está repartido entre SkaldWorldObject,
// SkaldPhysicalObject, Character y CharacterAnimationContainer.
#include "game/Character.h"

#include <algorithm>
#include <cctype>

#include "core/Log.h"

namespace skald {

void Character::clearParty() {
    mainParty_ = nullptr;
    setPreferredAmmo("");
    if (inventory_ != ownInventory_.get()) {
        ownInventory_->deleteAllItems();
        if (inventory_) inventory_->moveOwnedItemsTo(*this, *ownInventory_);
        inventory_ = ownInventory_.get();
    }
    setPC(false);
}

// ---------------------------------------------------------------------------------------------
// CharacterAnimations (CharacterAnimationContainer)

CharacterAnimations::CharacterAnimations(const GameData& data, bool complex) : data_(&data) {
    set(base, "ANI_BaseAlert");  // BaseAnimationContainer()
    set(combat, "ANI_BaseCombat");
    set(cloak, "ANI_BaseCombat");
    set(falling, "ANI_BaseFalling");
    set(death, complex ? "ANI_DeadComplex" : "ANI_BaseDeath");
    set(stunned, "ANI_BaseStunned");
    set(panic, complex ? "ANI_PanicComplex" : "ANI_PanicBase");
    set(aiming, "ANI_BaseAiming");
    set(alert, "ANI_BaseAlert");
    set(bloodied, complex ? "ANI_IdleSad" : "ANI_BaseAlert");
    set(hidden, "ANI_IdleHidden");
    set(explore, "ANI_Explore");
}

void CharacterAnimations::set(Slot& slot, const std::string& id) {
    if (slot.id == id) return;
    const AnimationDef* def = data_->animation(id);
    if (!def) return;
    slot.strip = std::make_unique<AnimationStrip>(*def);  // GameData.getAnimationData: una nueva cada vez
    slot.id = id;
}

int CharacterAnimations::frame(Slot& slot) {
    if (!slot.strip) return 0;
    slot.strip->tick();
    return slot.strip->frame();
}

int CharacterAnimations::baseNotAlertFrame() {
    if (!baseNotAlert.strip) set(baseNotAlert, "ANI_BaseIdle");
    return frame(baseNotAlert);
}

int CharacterAnimations::overlandFrame() {
    if (!overland.strip) set(overland, "ANI_IdleOverland");
    return frame(overland);
}

int CharacterAnimations::idleItemFrame() {
    if (!idleItem.strip) set(idleItem, "ANI_IdleOverland");
    return frame(idleItem);
}

int CharacterAnimations::dynamicFrame() {
    if (!dynamic_) return 0;
    dynamic_->tick();
    const int f = dynamic_->frame();
    if (dynamic_->isDead()) {
        const std::string next = dynamic_->def().exitTarget;
        dynamic_.reset();
        if (!next.empty()) setDynamic(next);
    }
    return f;
}

void CharacterAnimations::setDynamic(const std::string& id) {
    if (const AnimationDef* def = data_->animation(id)) dynamic_ = std::make_unique<AnimationStrip>(*def);
}

// ---------------------------------------------------------------------------------------------
// Física y orientación

void Character::updatePhysics() {
    // SkaldPhysicalObject.updatePhysics: hacia su casilla a MapIllustrator.SCROLL_SPEED (2).
    physics_.setTarget(tileX_ * 16, tileY_ * 16, 2.0f);
    physics_.update();
    // Character.updatePhysics: al terminar el amago (y sin flechas en vuelo) se resuelve el ataque pendiente.
    if (basePhysicMovementComplete() && !effects_.waitForParticles()) {
        if (hasUpcomingAttack()) resolveAttack();
        else if (!animations_.hasDynamic()) physics_.clearHoming();  // clearFlags
    }
}

bool Character::physicMovementComplete() const {
    // Character.physicMovementComplete (el texto táctico se espera aparte: HoverElementControl.hasTacticalText).
    if (!basePhysicMovementComplete()) return false;
    if (hasUpcomingAttack()) return false;
    if (!services_.tileSpotted(tileX_, tileY_)) return true;
    if (animations_.shouldWaitForAnimation()) return false;
    if (barks_.waitForBarks() || (targetOpponent_ && targetOpponent_->barksWaiting())) return false;
    if (effects_.anyActive()) return false;
    return true;
}

void Character::setFacing(int facing) {
    if (isDead()) return;
    facing_ = (facing < 0 || facing > 3) ? 0 : facing;
    if (facing_ == 1) facesRight_ = true;
    if (facing_ == 3) facesRight_ = false;
}

void Character::turnToPoint(int x, int y) {
    if (tileX_ > x) setFacing(3);
    else if (tileX_ < x) setFacing(1);
    else if (tileY_ > y) setFacing(2);
    else if (tileY_ < y) setFacing(0);
}

int Character::currentFrame(bool overlandMap) {
    // Character.getCurrentFrame (caer, pendiente: solo lo usan los hechizos de empujar)
    if (animations_.hasDynamic()) return animations_.dynamicFrame();
    if (isDead()) return animations_.frame(animations_.death);
    if (pc_ && overlandMap) return animations_.overlandFrame();               // drawOverlandItem
    if (!inCombat_ && idleItem()) return animations_.idleItemFrame();         // drawIdleItem
    if (isPanicked()) return animations_.frame(animations_.panic);
    if (isStunned()) return animations_.frame(animations_.stunned);
    if (planning_ && targetOpponent_ && isTargetInRange() && !targetOpponent_->isDead() && def_->paperDoll && !isWeaponRanged()) {
        // updateAimAnimation
        const Item* w = currentWeapon();
        animations_.set(animations_.aiming, w ? w->aimingAnimation() : "ANI_AimingUnarmed");
        return animations_.frame(animations_.aiming);
    }
    if ((inCombat_ || isHostile()) && isAlert()) {
        // updateIdleAnimation: la postura de combate del arma.
        if (def_->paperDoll) {
            if (const Item* w = currentWeapon()) {
                const std::string anim = w->weaponIdleAnimation();
                animations_.set(animations_.combat, anim.empty() ? "ANI_BaseCombat" : anim);
            } else {
                animations_.set(animations_.combat, "ANI_IdleCombatUnarmed");
            }
        }
        return animations_.frame(animations_.combat);
    }
    if (isHidden()) return animations_.frame(animations_.hidden);
    if (wading_) return animations_.frame(animations_.explore);
    if (currentLight()) return animations_.frame(animations_.explore);
    if (isBloodied()) return animations_.frame(animations_.bloodied);
    if (!isAlert()) return animations_.baseNotAlertFrame();
    return animations_.frame(animations_.base);
}

// ---------------------------------------------------------------------------------------------
// Comportamiento de PNJ

bool Character::setMoveMode(const std::string& modeText) {
    if (modeText.empty()) return true;
    std::string mode = modeText;
    for (char& c : mode) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (mode == "HOME") moveMode_ = MoveMode::Home;
    else if (mode == "ROAM") moveMode_ = MoveMode::Roam;
    else if (mode == "FLEE") moveMode_ = MoveMode::Roam;  // (sic: el original pone Roam)
    else if (mode == "ROAMIFALERT") moveMode_ = MoveMode::RoamIfAlert;
    else if (mode == "GRAZE") moveMode_ = MoveMode::Graze;
    else if (mode == "PATROLNS") moveMode_ = MoveMode::PatrolNS;
    else if (mode == "PATROLEW") moveMode_ = MoveMode::PatrolEW;
    else if (mode == "PATROLCW") moveMode_ = MoveMode::PatrolCW;
    else if (mode == "PATROLCCW") moveMode_ = MoveMode::PatrolCCW;
    else {
        logError("Modo de movimiento no válido para %s: %s", id_.c_str(), modeText.c_str());
        return false;
    }
    return true;
}

void Character::updateMoveMode() {
    if (isHostile() && isAlert()) moveMode_ = afraid_ ? MoveMode::Flee : MoveMode::Home;
}

bool Character::shouldTurnToFacePC() const {
    if (isBusy() || !isAlert()) return false;
    return !(moveMode_ == MoveMode::PatrolCCW || moveMode_ == MoveMode::PatrolCW || moveMode_ == MoveMode::PatrolNS ||
             moveMode_ == MoveMode::PatrolEW);
}

bool Character::isHostile() const {
    if (pc_) return false;
    for (const FactionState* f : factions_) {
        if (f->hostile) hostile_ = true;  // FactionRelationships.areAnyFactionsHostile
    }
    return hostile_;
}

bool Character::setHostile(bool hostile) {
    if (hostile) {
        for (FactionState* f : factions_) services_.makeFactionHostile(*f);  // makeAllFactionsHostile
    }
    hostile_ = hostile;
    return hostile;
}

bool Character::isAlert() const {
    if (isAsleep()) return false;
    return pc_ ? true : alert_;
}

void Character::setAlert() {
    if (isAsleep()) setAsleep(false);
    if (isAlert()) return;
    if (isHostile()) services_.bark(*this, "Alerted", CharacterServices::BarkKind::Info);
    alert_ = true;
    processAlertTrigger();
}

void Character::setGradualAlert() {
    if (isAlert()) return;
    if (alertGrace_ <= 0) {
        if (isAsleep()) setAsleep(false);
        else setAlert();
        return;
    }
    --alertGrace_;
    if (isHostile()) services_.bark(*this, "?", CharacterServices::BarkKind::Info);
}

void Character::clearAlert() {
    if (!isAlert()) return;
    alertGrace_ = 2;
    alert_ = false;
    processClearAlertTrigger();
}

void Character::setAsleep(bool asleep) {
    if (asleep) addCondition("CON_Asleep");
    else removeCondition("CON_Asleep");
}

void Character::setSpotted() {
    if (spotted_) return;
    spotted_ = true;
    services_.runScriptAs(*this, def_->spottedTrigger);
}

bool Character::isNPCHostile(const Character* other) const {
    if (!other) return false;
    if (pc_ && other->isPC()) return false;
    if (pc_ && other->isHostile()) return true;
    return isHostile() != other->isHostile();
}

std::string Character::addFactionMembership(const std::string& id) {
    if (id.empty()) return "No faction ID is given";
    FactionState* faction = services_.factionState(id);
    if (!faction) return "No such faction: " + id;
    if (isFactionMember(id)) return "Already a member of " + faction->def->title;
    factions_.push_back(faction);
    // Faction.applyData: su equipo y su aspecto.
    if (!faction->def->loadout.empty()) applyLoadout(faction->def->loadout);
    if (!faction->def->apperancePack.empty()) applyAppearancePack(data_, look_, faction->def->apperancePack);
    return "Joined faction: " + faction->def->title;
}

bool Character::isFactionMember(const std::string& id) const {
    for (const FactionState* f : factions_) {
        if (f->def->id == id) return true;
    }
    return false;
}

void Character::levelScale() {
    if (pc_) return;
    int target = services_.mainCharacterLevel() + def_->levelOffset;
    if (target > def_->maxLevel) target = def_->maxLevel;
    if (level_ < target) addLevel(target - level_);
}

std::string Character::processTalkTrigger() {
    if (!hasTalkedToPlayer_) {
        hasTalkedToPlayer_ = true;
        if (!def_->firstTimeTalkTrigger.empty()) {
            services_.runScriptAs(*this, def_->firstTimeTalkTrigger);
            return "";
        }
    }
    services_.runScriptAs(*this, def_->talkTrigger);
    return "";
}

bool Character::hasTalkTrigger() const {
    if (!hasTalkedToPlayer_ && !def_->firstTimeTalkTrigger.empty()) return true;
    return !def_->talkTrigger.empty();
}

int Character::mercenaryPrice() const { return static_cast<int>(std::nearbyint(500.0f * def_->mercenaryPriceModifier)); }

std::string Character::processContactTrigger() {
    if (!hasTouchedPlayer_ && !def_->firstTimeContactTrigger.empty()) {
        hasTouchedPlayer_ = true;
        services_.runScriptAs(*this, def_->firstTimeContactTrigger);
        return "";
    }
    if (!def_->contactTrigger.empty()) {
        services_.runScriptAs(*this, def_->contactTrigger);
        return "";
    }
    if (def_->mercenary) services_.offerMercenary(*this);  // PopUpControl.addHireMercPopUp
    return "";
}

void Character::processAlertTrigger() { services_.runScriptAs(*this, def_->alertTrigger); }

void Character::processClearAlertTrigger() { services_.runScriptAs(*this, def_->clearAlertTrigger); }

void Character::fireApproachTrigger() {
    if (approached_) return;
    services_.runScriptAs(*this, def_->approachTrigger);
    approached_ = true;
}

bool Character::isHidden() const {
    if (isInvisible()) return true;
    return hidden_ && hiddenDegree_ > 0;
}

void Character::adjustHiddenDegree(int amount) {
    hiddenDegree_ = std::clamp(hiddenDegree_ + amount, 0, 100);
    if (isInvisible()) hiddenDegree_ = 100;  // resetHiddenDegree
    else if (hiddenDegree_ == 0) clearHidden();
}

void Character::clearHidden() {
    hidden_ = false;
    // ConditionContainer.purgeInvisibility
    conditions_.erase(std::remove_if(conditions_.begin(), conditions_.end(), [](const ConditionDef* c) { return c->causes("Invisible"); }),
                      conditions_.end());
}

void Character::recoverHiddenDegree() {
    if (!beingObserved_) adjustHiddenDegree(5 + currentValue("ATT_Stealth") * 2);
}


}  // namespace skald
