#pragma once

#include <cmath>
#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/AnimationStrip.h"
#include "game/Barks.h"
#include "game/CharacterModel.h"
#include "game/Damage.h"
#include "game/Dice.h"
#include "game/DataList.h"
#include "game/GameData.h"
#include "game/Items.h"
#include "game/Physics.h"
#include "game/TextTools.h"
#include "game/VisualEffects.h"

namespace skald {

class SaveData;

class Character;
class Party;

// FactionControl.Faction: el estado de una facción, común a todos sus miembros.
struct FactionState {
    const FactionDef* def = nullptr;
    bool hostile = false;
};

// CharacterAnimationContainer (+ ComplexCharacterAnimationContainer para los que llevan ropa): las animaciones de
// cada situación de un personaje y la "dinámica" (un ataque, un hechizo…), que manda mientras dura.
class CharacterAnimations {
public:
    struct Slot {
        std::string id;
        std::unique_ptr<AnimationStrip> strip;
    };
    CharacterAnimations(const GameData& data, bool complex);
    // setStripControl: solo cambia si es otra animación (y existe).
    void set(Slot& slot, const std::string& id);
    // BaseAnimationStripContainer.getFrame: avanza un tick y devuelve el fotograma.
    int frame(Slot& slot);
    int baseNotAlertFrame();  // ANI_BaseIdle si no se ha puesto otra
    int overlandFrame();      // ANI_IdleOverland si no se ha puesto otra
    int idleItemFrame();
    // Animación dinámica (DynamicAnimationContainer): al acabar pasa a su exitTarget.
    bool hasDynamic() const { return dynamic_ != nullptr; }
    int dynamicFrame();
    void setDynamic(const std::string& id);
    void clearDynamic() { dynamic_.reset(); }
    bool shouldWaitForAnimation() const { return dynamic_ && dynamic_->willTerminate(); }

    Slot base, baseNotAlert, combat, alert, falling, aiming, death, stunned, panic, bloodied, hidden, explore, overland,
        idleItem, cloak;

private:
    const GameData* data_;
    std::unique_ptr<AnimationStrip> dynamic_;
};

// Lo que un personaje necesita del resto del juego: ejecutar scripts con él como "caller" (los de sus
// habilidades) y mostrar sus textos flotantes.
class CharacterServices {
public:
    enum class BarkKind { Vocal, Positive, Negative, Info };
    virtual ~CharacterServices() = default;
    virtual void runScriptAs(Character& character, const std::string& script) = 0;
    virtual void bark(Character& character, const std::string& text, BarkKind kind, int delay = 0) = 0;
    virtual void addPopUpOK(const std::string& text) = 0;
    // PopUpControl.addHireMercPopUp: un mercenario ofrece sus servicios (al tocarlo, sin scripts de contacto).
    virtual void offerMercenary(Character& mercenary) = 0;
    virtual ItemFactory& itemFactory() = 0;
    // FactionControl: el estado de una facción (nulo si no existe) y Faction.makeHostile (con su script).
    virtual FactionState* factionState(const std::string& id) = 0;
    virtual void makeFactionHostile(FactionState& faction) = 0;
    // getMainCharacter().getLevel(): los PNJ se igualan a él (Character.levelScale).
    virtual int mainCharacterLevel() = 0;
    // --- Combate ---
    virtual Random& gameRandom() = 0;                         // UnityEngine.Random / SkaldRandom
    virtual const DifficultyDef* difficultySettings() = 0;    // GlobalSettings.getDifficultySettings (nulo = personalizada)
    virtual void combatLog(const std::string& header, const std::string& text) = 0;  // CombatLog.addEntry
    // CombatLog.addEntry(name, SkaldActionResult): solo lo que se ha hecho; sin texto, "Nombre acts".
    void combatLogResult(const std::string& name, const ActionResult& r) {
        if (!r.performed || !r.postToCombatLog || (r.result.empty() && r.verbose.empty())) return;
        const std::string text = r.result.empty() ? name + " acts" : r.result;
        combatLog(text, r.verbose.empty() ? text : r.verbose);
    }
    virtual void overrunOpponent() = 0;                       // DataControl.overrunOpponent (al matar cuerpo a cuerpo)
    virtual bool tileSpotted(int x, int y) = 0;               // MapTile.isSpotted del mapa actual
    virtual const EffectColors& effectColors() = 0;
    virtual void addItemToLootBuffer(std::unique_ptr<Item> item) = 0;  // flechas que se recuperan
    // --- Habilidades activas ---
    virtual bool tileExists(int x, int y) = 0;                 // Map.getTile(x, y) != null (mapa actual)
    virtual Character* characterOnTile(int x, int y) = 0;      // MapTile.getCharacter (mapa actual)
    virtual bool isCombatActive() const = 0;                   // DataControl.isCombatActive
    virtual void pendingFeature(const std::string& what) = 0;  // algo que aún no está portado (se apunta una vez)
    virtual void openBook(const std::string& content) = 0;     // PopUpControl.addPopUpBook
    // DataControl.summonCreature: una criatura al azar de la lista en cada casilla de la zona que se pueda.
    virtual void summonCreatures(const std::vector<std::pair<int, int>>& tiles, const std::vector<std::string>& ids, bool hostile) = 0;
    // MapTile.setMapObject: objetos temporales en una casilla ("FireMedium": fuego con su luz).
    virtual void setTileObject(int x, int y, const std::string& id) = 0;
};

// Character del original (la parte de personaje y estadísticas; el combate y los estados llegarán con sus
// fases). Los atributos siguen AttributesControl/CharacterAttributes:
//   máximo = rangos + raíz + nivel × factor + habilidades pasivas − carga del equipo + ropa (+ estados, pendientes)
//   actual = máximo + gasto (≤ 0), nunca por debajo de su mínimo.
class Store;

class Character {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    // Una lista de atributos de la ficha (AttributeList): nombre e ids, en el orden del original.
    struct AttributeList {
        const char* name;
        const char* title;        // AttributeList.getName: el nombre que enseña la ficha
        const char* description;  // AttributeList.getDescription
        std::vector<int> attributes;  // índices en attributes()
    };
    struct Attribute {
        std::string id;
        const AttributeDef* def = nullptr;  // nulo si el atributo no está en los datos
        short ranks = 0;
        short drain = 0;
        float levelFactor = 0.0f;
        int root = -1;  // índice del atributo primario raíz
    };
    // Dote con sus rangos (FeatContainer.Feat).
    struct Feat {
        const FeatDef* def = nullptr;
        int rank = 0;
        int possible = 0;  // rangos elegidos pero aún no confirmados (al gastar puntos)
        bool legalLevel = true, legalPrereq = true;  // FeatContainer.updateFeatsLegality
        int maxRank() const;
        int openRanks() const { return maxRank() - rank - possible; }
        int totalRank() const { return rank + possible; }  // Feat.getRank
        bool isLegal() const { return legalLevel && legalPrereq; }
        bool canMoreRanksBePlaced() const { return totalRank() < maxRank(); }
        int currentTierLevel() const;          // escalones alcanzados (contando los rangos sin confirmar)
        std::vector<int> tierLevels() const;   // getFeatTierLevels: rangos de cada escalón
    };
    // NewSpellsToLearnControl: hechizos que hay que elegir al confirmar los rangos (por escuela y nivel).
    struct SpellsToLearn {
        std::string school;
        int tier = 0;
        int number = 0;
    };

    Character(const GameData& data, CharacterServices& services, const CharacterDef& def);
    ~Character();

    // --- Identidad ---
    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    // Character.getColorTag (amarillo los PJ, rojo claro el resto), getNameColored y getFullNameUpper.
    const char* colorTag() const { return pc_ ? tags::kYellow : tags::kRedLight; }
    std::string nameColored() const { return colorTag() + name_ + tags::kClose; }
    std::string fullNameUpper() const { return colorTag() + text::upper(name_) + tags::kClose; }
    std::string hisHer() const { return male_ ? "his" : "her"; }
    std::string himHer() const { return male_ ? "him" : "her"; }
    const CharacterDef& def() const { return *def_; }
    bool isMale() const { return male_; }
    bool isPC() const { return pc_; }
    void setPC(bool value) { pc_ = value; }
    bool isMainCharacter() const { return mainCharacter_; }
    void setMainCharacter(bool value) { mainCharacter_ = value; }
    bool isRecruitable() const { return def_->recruitable; }
    bool isUnique() const { return def_->unique; }
    bool isPersistent() const { return def_->persistent; }
    bool isPaperDoll() const { return def_->paperDoll; }
    bool isInteractable() const { return def_->interactable; }
    bool isBusy() const { return def_->busy; }
    bool isMercenary() const { return def_->mercenary; }
    bool willTrade() const { return def_->willTrade; }
    const std::string& storeScript() const { return def_->store; }
    // Character.getStore: su tienda (la crea DataControl la primera vez que hace falta).
    Store* store() const { return store_.get(); }
    void setStore(std::unique_ptr<Store> store);
    int thieverySuspicion() const { return thieverySuspicion_; }
    void increaseThieverySuspicion(int amount) { thieverySuspicion_ += amount; }
    bool isStealLocked() const { return stealLocked_; }
    void setStealLock(bool value) { stealLocked_ = value; }
    bool canAttack() const { return def_->canAttack; }
    int tileWidth() const { return def_->tileWidth < 1 ? 1 : def_->tileWidth; }
    int tileHeight() const { return def_->tileHeight < 1 ? 1 : def_->tileHeight; }
    // SkaldInstanceObject.setToBeRemoved: deja de existir en el mundo (al borrar los de un mapa, al reclutarlo…).
    bool isToBeRemoved() const { return toBeRemoved_; }
    void setToBeRemoved() { toBeRemoved_ = true; }

    // --- Posición en el mundo y física (SkaldWorldObject.worldPosition + SkaldPhysicalObject) ---
    int tileX() const { return tileX_; }
    int tileY() const { return tileY_; }
    const std::string& mapId() const { return mapId_; }
    void setTilePosition(int x, int y, const std::string& mapId) {
        tileX_ = x;
        tileY_ = y;
        mapId_ = mapId;
    }
    void clearTilePosition() { mapId_.clear(); }
    bool checkIfOnPosition(const std::string& mapId, int x, int y) const { return mapId_ == mapId && tileX_ == x && tileY_ == y; }
    int pixelX() const { return physics_.currentXInt(); }
    int pixelY() const { return physics_.currentYInt(); }
    void setPixelPosition(int x, int y) { physics_.setPosition(x, y); }
    void snapToGrid() { physics_.setPosition(tileX_ * 16, tileY_ * 16); }
    void setPixelTarget(int x, int y, float maxSpeed) { physics_.setTarget(x, y, maxSpeed); }
    void setPixelTargetInterpolated(int x, int y, float maxSpeed, float interpolation) {
        physics_.setPixelTargetInterpolated(x, y, maxSpeed, interpolation);
    }
    // Character.updatePhysics: hacia su casilla a 2 px por tick; al llegar (y sin animación dinámica), deja de
    // buscar (clearFlags). (Los ataques pendientes llegarán con el combate.)
    void updatePhysics();
    bool basePhysicMovementComplete() const { return physics_.isDead() || !physics_.isMoving(); }
    // Character.physicMovementComplete: además, sin ataque pendiente, animación que esperar ni efectos activos.
    bool physicMovementComplete() const;
    // SkaldPhysicalObject.applyImpulsePush: empuja al otro en la dirección de este (al matarlo cuerpo a cuerpo).
    void applyImpulsePush(Character& other);
    // Character.getEmitterX/Y: de dónde salen las partículas (la casilla + 8, + 16).
    int emitterX() const { return pixelX() + 8; }
    int emitterY() const { return pixelY() + 16; }
    void resetPhysics() {
        const int x = physics_.currentXInt(), y = physics_.currentYInt();
        physics_ = PhysicsControl();
        physics_.setPosition(x, y);
    }
    void clearPhysicsStates() { physics_.clearStates(); }
    // SkaldPhysicalObject.getBounceOffset: rebote de 0 a 2 px durante cada paso (1 en reposo).
    int bounceOffset() const {
        constexpr float kTwoPi = 6.28318530718f;
        return 1 - static_cast<int>(std::nearbyint(std::sin(kTwoPi * (std::fmod(physics_.distanceToTarget(), 16.0f) / 16.0f))));
    }
    void setTargetHeight(int height) { physics_.setTargetHeight(height); }
    void setConcealmentOffset(int offset) { physics_.setConcealmentOffset(offset); }
    int currentHeight() const { return physics_.currentHeight(); }
    int concealmentOffset() const { return physics_.concealmentOffset(); }
    void setWading(bool wading) { wading_ = wading; }
    PhysicsControl& physics() { return physics_; }

    // --- Orientación ---
    // Character.setFacing: 0 norte, 1 este, 2 sur, 3 oeste; solo este y oeste cambian el sentido del dibujo.
    void setFacing(int facing);
    int facing() const { return facing_; }
    bool facesRight() const { return facesRight_; }
    void turnToPoint(int x, int y);  // Character.turnToPoint

    // --- Grupos (Character.setTileParty / setMainParty) ---
    Party* tileParty() const { return tileParty_; }
    void setTileParty(Party* party) { tileParty_ = party; }
    Party* mainParty() const { return mainParty_; }
    void setMainParty(Party* party) { mainParty_ = party; }
    // Character.clearParty: deja el grupo del jugador con lo que lleva puesto (vuelve a tener su inventario).
    void clearParty();

    // --- PNJ: comportamiento (CharacterSaveData) ---
    enum class MoveMode { None, Roam, Home, Flee, RoamIfAlert, Graze, PatrolNS, PatrolEW, PatrolCW, PatrolCCW };
    MoveMode moveMode() const { return moveMode_; }
    void setMoveMode(MoveMode mode) { moveMode_ = mode; }
    bool setMoveMode(const std::string& mode);  // false si no es válido
    void updateMoveMode();                      // hostil y alerta: a por el grupo (o huye si tiene miedo)
    bool shouldTurnToFacePC() const;
    // Character.isHostile: un PJ nunca; un PNJ si lo es o si alguna de sus facciones se ha vuelto hostil.
    bool isHostile() const;
    bool setHostile(bool hostile);
    bool isAfraid() const { return afraid_; }
    bool isAlert() const;
    void setAlert();
    void setGradualAlert();  // "?" las primeras veces (alertGrace), luego alerta
    void clearAlert();
    bool isAsleep() const { return hasBaseCondition("Asleep"); }
    void setAsleep(bool asleep);
    bool isSpotted() const { return pc_ || spotted_; }
    void setSpotted();
    // isNPCHostile / isNPCAlly: si dos personajes son enemigos.
    bool isNPCHostile(const Character* other) const;
    bool isNPCAlly(const Character* other) const { return !isNPCHostile(other); }
    // Facciones (FactionControl.FactionRelationships)
    std::string addFactionMembership(const std::string& id);
    bool isFactionMember(const std::string& id) const;
    // Character.levelScale: un PNJ sube hasta el nivel del protagonista + levelOffset (como mucho maxLevel).
    void levelScale();
    // Scripts del personaje (con él como "caller").
    std::string processTalkTrigger();
    bool hasTalkTrigger() const;
    std::string processContactTrigger();
    void processAlertTrigger();
    void processClearAlertTrigger();
    void fireApproachTrigger();
    // Sigilo (Character.isHidden, hiddenDegree…)
    bool isHidden() const;
    int hiddenDegree() const { return hiddenDegree_; }
    void setHiddenDegree(int value) { hiddenDegree_ = value; }
    void adjustHiddenDegree(int amount);
    void recoverHiddenDegree();
    // Character.clearHidden (y se quitan los estados de invisibilidad) / hideCharacter / toggleHidden.
    void clearHidden();
    void hideCharacter();  // (con el sonido "StealthActivate1" si no lo estaba)
    void resetTouchTrigger() { hasTouchedPlayer_ = false; }
    void toggleHidden() {
        if (hidden_) clearHidden();
        else hideCharacter();
    }
    bool isBeingObserved() const { return beingObserved_; }
    void setBeingObserved() { beingObserved_ = true; }
    void clearBeingObserved() { beingObserved_ = false; }
    // Estados (ConditionContainer: Condition.setFunctionalConditions y sus combinaciones).
    void addCondition(const std::string& id);  // con la resistencia, el aviso, el registro y el destello
    void removeCondition(const std::string& id);
    bool hasCondition(const std::string& id) const;
    bool hasBaseCondition(const char* base) const;
    const std::vector<const ConditionDef*>& conditions() const { return conditions_; }
    int conditionModifier(const std::string& attributeId) const;  // getModifierToAttributeFromComponents
    void clearStartOfTurnConditions();
    void clearEndOfTurnConditions();  // los de un turno y los que se superan con una salvación
    void clearEndOfCombatConditions();
    void clearAllConditions() { conditions_.clear(); }
    // ConditionContainer.clearNegativeConditions: quita los que no son una ventaja.
    void clearNegativeConditions() {
        conditions_.erase(std::remove_if(conditions_.begin(), conditions_.end(), [](const ConditionDef* c) { return !c->isAdvantage; }),
                          conditions_.end());
    }
    bool isStunned() const { return hasBaseCondition("Stun"); }
    bool isPanicked() const { return hasBaseCondition("Panic"); }
    bool isInvisible() const { return hasBaseCondition("Invisible"); }
    bool isDefending() const { return hasBaseCondition("Defending"); }
    bool isMarked() const { return hasBaseCondition("Marked"); }
    bool isBlind() const { return hasBaseCondition("Blindness"); }
    bool isDeaf() const { return hasBaseCondition("Deafness"); }
    bool isSilenced() const { return hasBaseCondition("Silenced"); }
    bool isImmobilized() const;
    bool isDefenceless() const;
    bool isFlatFooted() const;
    bool isOccupied() const;
    bool isBloodied() const { return wounds() < maxWounds(); }
    void clearRestConditions();  // ConditionContainer.clearRestConditions
    void kill();             // vitalidad y heridas a 0 y su script de muerte
    std::string deathTrigger();
    void resurrect();        // con 1 herida si estaba fuera de combate
    // Character.restShort (no hace nada en el original) y la curación completa de después del combate.
    void restShort() {}
    std::string addVitality(int amount);  // con el aviso "+N Vitality."
    void addAttunement(int amount);
    // Effect.fireEffect con este personaje como objetivo ('user' puede ser nulo) y fireEffectOnSelf.
    void receiveEffect(const EffectDef& effect, Character* user);
    void fireEffectOnSelf(const std::string& effectId);
    // VisualEffectsControl.setCombatEffectFromString (los que existen ya; el resto, con la magia).
    void setCombatEffect(const std::string& effect, Character* target);
    int cooldown() const { return cooldown_; }
    void setCooldown(int amount) { cooldown_ = amount < 0 ? 0 : amount; }
    void decrementCooldown() {
        if (cooldown_ >= 0) --cooldown_;
    }
    // Indicadores de combate que ponen los scripts de las habilidades (CombatAbilityFlags).
    bool hasFlag(const char* flag) const {
        for (const std::string& f : flags_) {
            if (f == flag) return true;
        }
        return false;
    }

    // --- Habilidades activas (CharacterComponentContainer, AbilityActive y sus derivadas; CharacterAbilities.cpp) ---
    // Zona de efecto elegida (EffectSelection): las casillas del recorte (MapCutout*) o, fuera de combate, los
    // personajes elegidos.
    struct AreaSelection {
        std::vector<std::pair<int, int>> tiles;
        int baseX = -1, baseY = -1;  // getBaseTile (-1 si no hay)
        bool outOfCombat = false;
        std::vector<Character*> targets;
    };
    // Un contenedor de habilidades activas (SpellContainer, AbilityContainerManeuver o AbilityContainerTriggered):
    // la elegida y su zona.
    enum class Slot { Spells, Maneuvers, Triggered };
    struct AbilitySlot {
        const AbilityDef* current = nullptr;
        bool hasArea = false;
        AreaSelection area;
    };
    AbilitySlot& abilitySlot(Slot slot) {
        return slot == Slot::Spells ? spellSlot_ : (slot == Slot::Maneuvers ? maneuverSlot_ : triggeredSlot_);
    }
    const AbilitySlot& abilitySlot(Slot slot) const {
        return slot == Slot::Spells ? spellSlot_ : (slot == Slot::Maneuvers ? maneuverSlot_ : triggeredSlot_);
    }
    // TriggeredAbilityContainer.trigger*: dispara las habilidades activadas por ese suceso.
    void fireTriggers(TriggerEvent event);
    // getComponentIdList: las propias y las que dan los objetos puestos (sin repetir).
    std::vector<const AbilityDef*> slotComponents(Slot slot) const;
    std::vector<const AbilityDef*> combatActivatedComponents(Slot slot) const;  // getCombatActivatedComponentList
    bool hasLegalCombatActivatedComponent(Slot slot);
    const AbilityDef* setCombatActivatedComponentByIndex(Slot slot, int index);
    // Fuera de combate (getNonCombatActivatedComponentList: los hechizos con useOutsideCombat).
    std::vector<const AbilityDef*> nonCombatActivatedComponents(Slot slot) const;
    const AbilityDef* setNonCombatActivatedComponentByIndex(Slot slot, int index);
    void setOutOfCombatTargetSelection(Slot slot, std::vector<Character*> targets);  // OutOfCombatEffectSelection
    ActionResult castSpellOutOfCombat();  // Character.castSpell fuera de combate
    // AbilityActive.canUserUseAbility (con lo de cada tipo). A los PNJ les tira el porcentaje de la IA.
    ActionResult canUseAbility(const AbilityDef& ability);
    void setCombatTargetSelection(Slot slot, int x, int y);  // setAbilityTarget / setCombatSpellTarget
    void clearAreaEffectSelection();                         // la de los dos contenedores
    bool areaEffectSelectionContains(int x, int y) const;
    bool hasAreaEffectSelectionSet() const;
    std::string targetingString(Slot slot) const;            // getTargetingString de la elegida
    ActionResult useCurrentComponent(Slot slot);
    void useAbilityOrder() { setOrder(Order::UsingAbility); }   // combatOrders.useAbility
    void castSpellOrder() { setOrder(Order::CastingSpell); }    // combatOrders.castSpell
    bool hasCascadesRemaining() const;
    void restoreOneAttack();
    // Lo que dan los objetos puestos (ItemSlots.getConferredSpells / getConferredAbilities).
    std::vector<Item*> equippedItems() const;
    std::vector<std::string> conferredSpellsFromItems() const;
    std::vector<std::string> conferredAbilitiesFromItems() const;
    void setAbilityUseAnimation(const std::string& animationId);
    void setSummoned();  // VisualEffectsControl.setSummoned: destello y humo
    // La luz que lleva (Character.getLightStrength / getLightDistance / getLightImage): un farol o una antorcha
    // equipados (fuerza 1, al menos 3 casillas; no si va escondido) o un estado que alumbra.
    float lightStrength() const;
    int lightDistance() const;
    std::string lightImage() const;
    // Usar objetos (ItemUseable.useItem y derivados; los llama Inventory::useCurrentItem).
    ActionResult learnSpellFromTome(const Item& tome, Inventory& inventory);  // ItemSpellTome.useItem
    void openBook(const std::string& content) { services_.openBook(content); }
    void runUseTrigger(const std::string& script) { services_.runScriptAs(*this, script); }
    void receiveEffects(const std::vector<std::string>& effectIds);  // Effect.fireEffect(user, user)
    void useItemInCombat();  // Character.useItemInCombat: gasta los movimientos (o el turno entero y pasa)

    // --- Combate (Character: turnos, órdenes, ataques; el original lo reparte entre Character y AttackResolution) ---
    enum class Order { None, Moving, CastingSpell, UsingAbility, Defending, Attacking, Repeating, Swap };
    bool isInCombat() const { return inCombat_; }
    void startOfCombatUpkeep();
    void endOfCombatUpkeep();
    void startOfRoundUpkeep();
    void startOfTurnUpkeep();
    void endOfTurnUpkeep();
    void setOpponentParty(Party* p) { opponentParty_ = p; }
    void setCombatAllyParty(Party* p) { combatParty_ = p; }
    Party* combatParty() const { return combatParty_; }
    int rollInitiative();
    int currentInitiative() const { return currentInitiative_; }
    void setCurrentInitiative(int value) { currentInitiative_ = value; }
    // Movimientos y ataques que le quedan en el turno (los atributos ATT_Movement y ATT_Attacks).
    int remainingCombatMoves() const { return currentValue("ATT_Movement"); }
    int remainingAttacks() const { return currentValue("ATT_Attacks"); }
    int maxAttacks() const { return maxValue("ATT_Attacks"); }
    int maxMoves() const { return maxValue("ATT_Movement"); }
    int exactRemainingCombatMovesIncludingAttacks() const { return remainingCombatMoves() + (remainingAttacks() > 0 ? 1 : 0); }
    bool hasRemainingCombatMovesOrAttacks() const { return exactRemainingCombatMovesIncludingAttacks() > 0; }
    bool hasMoved() const { return remainingCombatMoves() < maxMoves(); }
    bool canCharacterCombatMove() const;
    void clearAllCombatMoves();
    void clearCombatMovesButNotAttacks() { setCurrentValue("ATT_Movement", 0); }
    void resetCombatMoves();
    // Órdenes (CombatOrders)
    void combatMove();
    void combatSwap() { currentOrder_ = Order::Swap; }
    void defend() { setOrder(Order::Defending); }
    void attackOrder() { setOrder(Order::Attacking); }
    void repeatAction() { currentOrder_ = Order::Repeating; }
    bool hasRepeatableActions() const { return lastAction_ != Order::None; }
    void pass() { passing_ = true; }
    bool isPassing() const { return passing_; }
    void setWaitInCombat() { waitInCombat_ = true; }
    void holdAction() {
        holdingAction_ = true;
        hasHeldActionThisTurn_ = true;
    }
    bool isHoldingAction() const { return holdingAction_; }
    bool canHoldAction() const { return !hasHeldActionThisTurn_ && !hasMoved(); }
    bool hasActed() const { return hasActed_; }
    bool isPlanning() const { return planning_; }
    // Character.resolveAction: lleva a cabo la orden del turno (moverse, defender, atacar…).
    ActionResult resolveAction();
    ActionResult resolveActionAutomated();  // la IA (con sus hechizos y maniobras automáticos)
    bool shouldIMove();  // (prueba si tiene un hechizo o una maniobra que usar: tira dados)
    bool shouldYouAutoResolveMyActions() const;
    std::string printInitiativeStatus() const;  // "KO", "Acted" o "Ready"
    std::string combatDescription() const;      // lo que dice la caja marrón en su turno
    std::string printBasicCombatStats() const;
    int powerLevel() const;                     // Character.getPowerLevel (para la experiencia)
    // Objetivo
    Character* targetOpponent() const { return targetOpponent_; }
    void setTargetOpponent(Character* target);
    void clearTargetOpponent() { targetOpponent_ = nullptr; }
    void turnToTarget();
    bool hasValidTarget() const;
    bool isTargetInRange() const;
    int range() const;
    float rangeToTargetOpponent() const;
    bool usingRangedWeaponInMelee() const;
    void toggleOptimalWeapon();
    void setInMelee(bool value) { inMelee_ = value; }
    bool isInMelee() const { return inMelee_; }
    void setFlanked(bool value) { flanked_ = value; }
    bool isFlanked() const { return flanked_; }
    void setNearbyAllyCount(int count);
    int phalanxDodgeBonus() const;
    bool isVulnerable() const { return !isAlert() || isFlatFooted(); }
    // Ataques
    ActionResult beginAttack(const AbilityDef* maneuver = nullptr);  // con maniobra: AttackResolution(this, contenedor)
    bool hasUpcomingAttack() const { return upcomingAttack_ != nullptr; }
    void clearUpcomingAttack();
    ActionResult resolveAttack();
    void takeDamage(Damage damage, bool addBark = true);
    void takeDamage(int amount, const std::vector<std::string>& types) { takeDamage(Damage(amount, types)); }
    void rollMoral();
    NumericContainer dodgeSkillContainer() const;  // getDodgeSkill (con vulnerable, falange y defender)
    int dodgeSkill() const { return dodgeSkillContainer().total(); }
    NumericContainer attackSkillAndModifiers(const AbilityDef* maneuver = nullptr) const;  // getAttackSkillAndModifiers
    int rollSoak();
    int criticalChance() const;
    float critMultiplier() const;  // la del arma (2 sin arma)
    bool isBackstabber() const;
    // Navegación (NavigationCourse): las casillas que faltan del camino, sin la de partida.
    std::vector<std::pair<int, int>>& navigationCourse() { return course_; }
    bool navigationCourseHasNodes() const { return !course_.empty(); }
    std::pair<int, int> popNavigationNode();
    void clearNavigationCourse() { course_.clear(); }
    bool moveAlongCombatPath = false;
    // Texto táctico ("Critical Hit!") que se muestra parpadeando sobre él.
    void setTacticalHoverText(const std::string& text) { tacticalHoverText_ = text; }
    std::string takeTacticalHoverText() {
        std::string t;
        t.swap(tacticalHoverText_);
        return t;
    }
    VisualEffects& effects() { return effects_; }
    const VisualEffects& effects() const { return effects_; }
    int chargeCounter() const { return chargeCount_; }
    // El arma de cuerpo a cuerpo o de distancia que prefiere (sonidos: con el audio).
    void clearEffectsBarksAndAnimations();

    // --- Animación (Character.getCurrentFrame) ---
    CharacterAnimations& animations() { return animations_; }
    // El fotograma que toca ahora (avanza la animación). 'overlandMap' = el mapa actual es el del mundo.
    int currentFrame(bool overlandMap);
    void setDynamicAnimation(const std::string& id) { animations_.setDynamic(id); }
    bool hasDynamicAnimation() const { return animations_.hasDynamic(); }
    void setBaseAnimation(const std::string& id) { animations_.set(animations_.base, id); }

    // --- Atributos ---
    const std::vector<Attribute>& attributes() const { return attributes_; }
    const std::vector<AttributeList>& attributeLists() const { return lists_; }
    int findAttribute(const std::string& id) const;  // -1 si no existe
    int currentValue(const std::string& id) const;
    int maxValue(const std::string& id) const;
    int rank(const std::string& id) const;
    int currentValue(int index) const;
    int maxValue(int index) const;
    // Attribute.getStaticMaxValue: el máximo sin los estados (la diferencia se marca con "(+)" o "(-)").
    int staticMaxValue(int index) const;
    // Attribute.printValue: "5", "3/5", "6 (+)"…
    std::string printAttributeValue(int index) const;
    // Attribute.getDescription: el texto de los datos y el desglose (rangos, raíz, nivel, total…).
    std::string attributeDescription(int index) const;
    std::string attributeName(int index) const;  // título de los datos (o el id)
    void setRank(const std::string& id, int value);
    void addToRank(const std::string& id, int value);
    void setCurrentValue(const std::string& id, int value);
    void addToCurrentValue(const std::string& id, int value);
    void setLevelFactor(const std::string& id, float value);
    void restoreAllFull();  // restoreAllFull: todo al máximo
    // restoreAllPartially: vitalidad, heridas y sintonía hasta 'degree' de su máximo (si estaban por debajo).
    void restoreAllPartially(float degree);
    // dynamicData.preferredCampActivity: 0 Train, 1 Forage, 2 Fletch, 3 Entertain (CampActivityContainer).
    int preferredCampActivity() const { return preferredCampActivity_; }
    void setPreferredCampActivity(int index) { preferredCampActivity_ = index; }
    void makeBloody();      // Character.makeBloody: sin vitalidad y con una herida menos
    int vitality() const { return currentValue("ATT_Vitality"); }
    int maxVitality() const { return maxValue("ATT_Vitality"); }
    int wounds() const { return currentValue("ATT_Wounds"); }
    int maxWounds() const { return maxValue("ATT_Wounds"); }
    int attunement() const { return currentValue("ATT_Attunement"); }
    int maxAttunement() const { return maxValue("ATT_Attunement"); }
    bool isDead() const { return wounds() <= 0; }
    // Atributo principal de la clase (getCoreAttributeValue / getCoreAttributeId).
    int coreAttributeValue() const;
    std::string coreAttributeId() const { return mainAttributeId(); }

    // --- Listas de la ficha (SkaldDataList) ---
    DataList infoListOfDescriptors() const;    // raza, clase, trasfondo, nivel y experiencia
    DataList listOfConditions() const;         // estados (llegarán con el combate: "--Empty--")
    DataList listOfPrimaryAttributes() const;  // CharacterAttributes.getInfoListOf…
    DataList listOfSecondaryAttributes() const;
    DataList listOfSkills() const;
    DataList listOfCombatStats() const;
    DataList listOfDefences() const;
    DataList listOfMagicAttributes() const;   // solo los que no son 0
    DataList listOfSpellSchools() const;      // solo los que no son 0
    std::string printNameLevelClass() const;  // "Andros, Level 1 Bard"
    // Character.getInspectDescription: lo que se ve al examinarlo (clic derecho en su retrato).
    std::string inspectDescription() const;
    std::string className() const;
    // Character.getMercenaryPrice: 500 x el modificador de sus datos (redondeado).
    int mercenaryPrice() const;
    int xpToGo() const { return nextLevel_ - currentXp_; }

    // --- Nivel y experiencia (XpContainer) ---
    int level() const { return level_; }
    int xp() const { return currentXp_; }
    int nextLevelXp() const { return nextLevel_; }
    int pendingLevelUps() const { return levelUps_; }
    bool hasReachedLevelCap() const;
    std::string addXp(int xp);  // devuelve la experiencia ganada; bark "+N XP!"
    // Character.addPercentageXPToNextLevel: ese % de lo que pide el siguiente nivel (redondeado).
    int addPercentageXPToNextLevel(int percentage);
    bool canLevelUp() const { return levelUps_ > 0; }
    std::string levelUp();
    void addLevel(int levels);             // con subida de nivel (PNJ que empiezan a nivel > 1)
    void addLevelDontLevelUp(int levels);  // reclutados: se igualan al protagonista
    int developmentPoints() const { return developmentPoints_; }
    void addDevelopmentPoints(int value) { developmentPoints_ += value; }

    // --- Creación de personaje (CharacterBuilderBaseState) ---
    // Character.clearAllCharacterData: atributos, hechizos, habilidades y dotes nuevos, los puntos de desarrollo
    // iniciales, sin clase ni trasfondo y humano (el inventario y el aspecto se quedan).
    void clearAllCharacterData();
    // Character.clearAttributes: rangos de atributos principales y habilidades a 0, los principales a estos
    // valores, y todo al máximo.
    void clearAttributes(int strength, int agility, int fortitude, int intellect, int presence);
    // Character.resetMovementStat: los movimientos de combate de los datos del personaje.
    void resetMovementStat();
    void setName(const std::string& name) { name_ = name; }
    void setMale(bool male) { male_ = male; }

    // --- Raza, clase y trasfondo ---
    void addRace(const std::string& id);
    void addClass(const std::string& id);
    void addBackground(const std::string& id);
    const FeatureDef* race() const { return race_; }
    const FeatureDef* characterClass() const { return class_; }
    const FeatureDef* background() const { return background_; }

    // --- Dotes, habilidades y hechizos ---
    void addFeat(const std::string& id);
    void addFeats(const std::vector<std::string>& ids);
    const std::vector<Feat>& feats() const { return feats_; }
    std::vector<Feat>& feats() { return feats_; }
    // --- Compra de rangos (FeatBuyState / FeatContainer) ---
    void updateFeatLegality();                  // y devuelve los puntos de los rangos que dejan de valer
    int addPossibleRank(Feat& feat);            // 1 si se ha podido poner (y hay que restar el punto)
    int subtractPossibleRank(Feat& feat);       // 1 si se ha quitado
    void finalizeFeatPurchases();               // los rangos elegidos pasan a ser de verdad
    int resetFeatRanks();                       // quita los rangos sin confirmar y devuelve cuántos eran
    bool hasPossibleFeatRanks() const;
    bool isPrerequisiteFeatUnlocked(const std::string& id) const;
    std::string featLegalityMessage(const Feat& feat) const;  // Feat.getLegalityMessage
    std::string printDevelopmentPoints() const;               // "Ranks to Distribute: N"
    const std::vector<SpellsToLearn>& spellsToLearn() const { return spellsToLearn_; }
    std::vector<SpellsToLearn> takeSpellsToLearn();
    void addAbility(const std::string& id);
    void addAbilities(const std::vector<std::string>& ids);
    void addSpell(const std::string& id);
    bool hasAbility(const std::string& id) const;
    const std::vector<const AbilityDef*>& passiveAbilities() const { return passive_; }
    const std::vector<const AbilityDef*>& otherAbilities() const { return other_; }
    const std::vector<std::string>& spells() const { return spells_; }
    bool hasSpell(const std::string& id) const;
    // SpellContainer.getSortedSpellList: agrupados por su primera escuela y, dentro, por la inicial del nombre.
    std::vector<const AbilityDef*> sortedSpells() const;
    // Las habilidades (no hechizos) de un tipo, en el orden en que se ganaron (AbilityContainer*.getComponentList).
    std::vector<const AbilityDef*> abilitiesOfKind(AbilityKind kind) const;
    // Suma de las habilidades pasivas para un atributo (getModifierToAttributeFromComponents).
    int passiveModifier(const std::string& attributeId) const;

    // --- Aspecto, retrato y textos flotantes ---
    void setLook(CharacterLook look) { look_ = std::move(look); }
    const CharacterLook& look() const { return look_; }
    void setPortraitId(const std::string& id) { portraitId_ = id; }
    const std::string& portraitId() const { return portraitId_; }
    Barks& barks() { return barks_; }
    // Character.waitForBarks: sus textos aún se están leyendo (solo si su casilla se ve).
    bool barksWaiting() const { return services_.tileSpotted(tileX_, tileY_) && barks_.waitForBarks(); }

    // --- Inventario y equipo ---
    // Cada personaje nace con su inventario; los del grupo comparten el del grupo (Party.mergeInventory).
    Inventory* inventory() const { return inventory_; }
    void setInventory(Inventory* inventory);
    // ItemSlots: lo que lleva puesto (el objeto del inventario cuyo usuario es este personaje).
    Item* currentWeapon() const;  // la de distancia si la prefiere y la tiene; si no, la cuerpo a cuerpo
    Item* currentMeleeWeapon() const { return slotItem(ItemType::MeleeWeapon); }
    Item* currentRangedWeapon() const { return slotItem(ItemType::RangedWeapon); }
    Item* currentArmor() const { return slotItem(ItemType::Armor); }
    Item* currentClothing() const { return slotItem(ItemType::Clothing); }
    Item* currentHeadwear() const { return slotItem(ItemType::Headwear); }
    Item* currentLight() const { return slotItem(ItemType::Light); }
    Item* currentShieldRegardlessIfWorn() const { return slotItem(ItemType::Shield); }
    Item* currentShieldIfInHand() const;
    Item* currentAmmo() const;
    Item* idleItem() const { return slotItem(ItemType::Idle); }
    Item* currentFootwear() const { return slotItem(ItemType::Footwear); }
    Item* currentGloves() const { return slotItem(ItemType::Glove); }
    Item* currentRing() const { return slotItem(ItemType::Ring); }
    Item* currentNecklace() const { return slotItem(ItemType::Necklace); }
    bool isArmed() const { return currentWeapon() != nullptr; }
    bool isWeaponRanged() const;
    // Character.getDamageTypes: los del arma o, sin ella, los de los puños (unarmedDamageType).
    std::vector<std::string> damageTypes() const;
    // Prefiere el arma cuerpo a cuerpo / a distancia (con el sonido de usarla, si cambia).
    void toggleMeleeWeapon();
    void toggleRangedWeapon();
    void playAttackSound();  // Character.playAttackSound
    void playDeathSound();
    const std::string& preferredAmmoId() const { return preferredAmmo_; }
    void setPreferredAmmo(const std::string& id) { preferredAmmo_ = id; }
    // Algo se ha puesto o quitado: rehace el modelo (Character.updateItemSlot).
    void updateItemSlot();
    CharacterModel::Equipment modelEquipment() const;  // lo que el muñeco dibuja de lo que lleva puesto
    // Character.isItemLegalToEquip: las clases limitan armas y armaduras (solo a los PJ).
    ActionResult isItemLegalToEquip(const Item& item, bool addPopup) const;
    std::string equip();  // {equip}: equipa el objeto actual del inventario
    ActionResult useCurrentItem() { return inventory_ ? inventory_->useCurrentItem(*this) : ActionResult{}; }
    void runItemUseTrigger(const Item& item);

    // --- Valores de combate que muestra la ficha (fuera de combate; el combate llegará en su fase) ---
    int attackSkill() const;          // getAdjustedAttackSkill().getTotalValue()
    void adjustedAttackSkill(NumericContainer& c) const;  // getAdjustedAttackSkill
    std::string damageRange() const;  // printDamageRange: "1-2"
    int soak() const;                 // getSoak: armadura, casco, calzado, guantes y aguante natural
    std::string soakString() const;   // "0" o "0-N"
    int dodge() const;                // getDodgeSkill().getTotalValue()
    int armorEncumbrance() const;     // getArmorEncumberance
    int helmetEncumbrance() const;    // getHelmetEncumberance (y las de calzado y guantes)
    int shoeEncumbrance() const;
    int gloveEncumbrance() const;
    int clothingReactionModifier() const;  // getClothingReactionModifier: la reacción de la ropa
    int carryingCapacity() const;     // getCarryingCapacity: 20 + bonificador + Fuerza x 30
    std::string printInventorySummary() const;  // el bloque de la ficha de inventario

    // Indicadores que activan algunas habilidades ({makeBackstabber}…). Llegarán con el combate.
    void setFlag(const std::string& flag) { flags_.push_back(flag); }

    // Modelo (muñeco por piezas u hoja de imágenes). Lo crea el juego.
    struct Visual {
        std::unique_ptr<CharacterModel> model;
    };
    Visual& visual() { return visual_; }

private:
    void createAttributes();
    int rootAbilitySum(int index) const;
    int levelBonus(int index) const;
    int abilityBonus(int index) const;
    int equipmentModifier(int index, int which) const;  // 0-3 cargas (armadura, casco, guantes, calzado), 4 ropa
    DataList listOfInfoObjects(int list, bool onlyNonZero) const;
    void appendAttributeToList(DataList& list, int index) const;
    int addAttribute(const std::string& id);
    void applyFeature(const FeatureDef& feature);  // CharacterFeature.applyData
    void adjustLevelFactorForHPAndATT();
    void autoDistributeFeatsIfApplicable();
    void applyFeatTiers(Feat& feat, int newRank, bool addDefaultSpell = true);
    void addSpellsToLearn(const std::string& school, int tier, int number);
    int levelUpVitality() const;
    int levelUpAttunement() const;
    std::string mainAttributeId() const;
    Item* slotItem(ItemType type) const;
    bool needsAmmo() const;
    bool hasAmmo() const;
    int weaponAndUnarmedDamageBonus(const AbilityDef* maneuver = nullptr) const;
    void applyLoadout(const std::string& loadoutId);

    const GameData& data_;
    CharacterServices& services_;
    const CharacterDef* def_;
    std::string id_, name_;
    bool male_ = true;
    bool pc_ = false;
    bool mainCharacter_ = false;
    std::vector<Attribute> attributes_;
    std::unordered_map<std::string, int> attributeIndex_;
    std::vector<AttributeList> lists_;
    int level_ = 1, currentXp_ = 0, totalXp_ = 0, nextLevel_ = 1000, levelUps_ = 0;
    int developmentPoints_ = 0;
    const FeatureDef* race_ = nullptr;
    const FeatureDef* class_ = nullptr;
    const FeatureDef* archetype_ = nullptr;
    const FeatureDef* background_ = nullptr;
    std::vector<Feat> feats_;
    std::vector<SpellsToLearn> spellsToLearn_;
    std::vector<const AbilityDef*> passive_;
    std::vector<const AbilityDef*> other_;
    std::vector<std::string> spells_;
    std::vector<std::string> flags_;
    CharacterLook look_;
    std::string portraitId_;
    Barks barks_;
    Visual visual_;
    std::unique_ptr<Inventory> ownInventory_;
    Inventory* inventory_ = nullptr;
    std::unique_ptr<Store> store_;   // dynamicData.store
    int thieverySuspicion_ = 0;      // dynamicData.thieverySuspicion
    int preferredCampActivity_ = 0;
    bool stealLocked_ = false;
    bool preferMeleeWeapon_ = true;
    std::string preferredAmmo_;

    // Mundo y física
    int tileX_ = 0, tileY_ = 0;
    std::string mapId_;
    PhysicsControl physics_;
    int facing_ = 0;
    bool facesRight_ = true;
    bool wading_ = false;
    bool toBeRemoved_ = false;
    Party* tileParty_ = nullptr;
    Party* mainParty_ = nullptr;
    // PNJ (CharacterSaveData)
    mutable bool hostile_ = true;  // (isHostile lo fija si una facción se vuelve hostil)
    bool afraid_ = false, alert_ = false, spotted_ = false;
    bool hasTalkedToPlayer_ = false, hasTouchedPlayer_ = false, approached_ = false;
    bool hidden_ = false, beingObserved_ = false;
    int hiddenDegree_ = 100;
    short alertGrace_ = 2;
    MoveMode moveMode_ = MoveMode::None;
    std::vector<FactionState*> factions_;
    std::vector<const ConditionDef*> conditions_;
    CharacterAnimations animations_;
    // Combate
    struct AttackResolution;
    struct AttackDeleter {  // (AttackResolution solo está completa en CharacterCombat.cpp)
        void operator()(AttackResolution* attack) const;
    };
    void setOrder(Order order) {
        currentOrder_ = order;
        lastAction_ = order;
    }
    void decrementCombatMoves();
    ActionResult dealWithIllegalOrder(ActionResult action);
    ActionResult noTargetResult();
    std::string setDefendCondition();
    Damage rollCombatDamage(const AbilityDef* maneuver = nullptr);
    // Habilidades activas (CharacterAbilities.cpp)
    ActionResult fireAbility(Slot slot);  // CharacterComponentContainer.fireAbility con la elegida
    ActionResult fireAbility(Slot slot, const AbilityDef& ability);
    ActionResult fireTrigger(const AbilityDef& ability, const AreaSelection& area);  // AbilityActive.fireTrigger
    void payForUse(const AbilityDef& ability);
    bool isTargetLegal(const AbilityDef& ability, Character& target);  // (las activadas tiran su probabilidad)
    void fireItemHitTriggers(const Item& item, Character& target);  // ItemDamaging.fireHitTriggers
    bool targetSucceededSave(const AbilityDef& ability, Character& target);
    void fireEffects(const std::vector<std::string>& effects, Character& target);
    std::vector<Character*> charactersInSelection(const AreaSelection& area) const;
    AreaSelection targetZoneCutout(const AbilityDef& ability, int x, int y) const;  // getTargetZoneCutout
    void setTargetSelection(Slot slot);  // setTargetSelection: en el objetivo (o en sí mismo)
    bool tryToSetCombatAutoUseComponent(Slot slot);  // la IA: la primera que le convenga
    void setAreaEffectSelectionIfAdvantageous(Slot slot, const AbilityDef& ability);
    bool hasComponent(Slot slot, const std::string& id) const;
    int toHitRerolls() const;
    int damageRerolls() const;
    int chargeBonus() const;
    bool charging() const { return chargeCount_ > 0 && !isWeaponRanged(); }
    void setWeaponAttackAnimation();
    void setWeaponAttackFinishAnimation();
    std::unique_ptr<Item> payAmmoForAttack();
    int bonusRerollsFromMisses() const;
    bool testResistance(const ConditionDef& c);
    void applyCondition(const ConditionDef& c);
    void deleteCondition(const ConditionDef* c);
    bool clearAtEndOfTurn(const ConditionDef& c);
    bool clearAtEndOfCombat(const ConditionDef& c);
    void applyBleedingOrPoison(const char* name);
    bool inCombat_ = false, planning_ = false, hasActed_ = false, passing_ = false, autoResolveRemainingTurn_ = false,
         waitInCombat_ = false, holdingAction_ = false, inMelee_ = false, hasHeldActionThisTurn_ = false, flanked_ = false,
         deathTriggerFired_ = false;
    int nearbyAllies_ = 0, currentInitiative_ = 0, misses_ = 0, chargeDirection_ = -1, chargeCount_ = 0, cooldown_ = 0;
    int cascadeCount_ = 0;
    AbilitySlot spellSlot_, maneuverSlot_, triggeredSlot_;
    Order currentOrder_ = Order::None, lastAction_ = Order::None;
    Character* targetOpponent_ = nullptr;
    Party* opponentParty_ = nullptr;
    Party* combatParty_ = nullptr;
    std::unique_ptr<AttackResolution, AttackDeleter> upcomingAttack_;
    std::vector<std::pair<int, int>> course_;
    std::string tacticalHoverText_;
    VisualEffects effects_;
};

}  // namespace skald
