#pragma once

#include <cstdint>

#include <string>
#include <unordered_map>

#include <vector>

#include "core/Assets.h"
#include "core/Text.h"
#include "game/AnimationStrip.h"
#include "game/ItemData.h"

namespace skald {

// Versión de datos_convertidos/ que entiende este motor (ver docs/formato_datos.md).
constexpr int kExpectedFormatVersion = 1;

// Entrada de terrainContainers/{terrainTiles,technicalTiles,infoTiles} (SKALDProjectData.TerrainTile).
struct TerrainTile {
    std::string id;
    std::string modelPath;  // hoja en images/tiles/
    std::string animation;  // si no está vacía: images/animations/<animation>
    int sheetWidth = 16;    // columnas de la hoja
    bool technical = false;
    bool infoTile = false;
    bool impassable = false;
    bool overlay = false;
    bool drawBehind = false;
    bool animateAsWater = false;
    bool water = false;
    bool noVisibility = false;  // campo "visibility" del original: bloquea la línea de visión
    bool forceOutside = false;
    bool npcBlocked = false;    // los PNJ no pasan
    bool concealed = false;     // hierba alta o agua poco profunda: esconde (y se vadea si es agua)
    int light = 0;              // radio de luz propio del terreno
    std::string title, description;  // solo en las casillas de información (infoTiles)
    // Casillas de información del mapa del mundo: % de encuentro al dar un paso y los mapas de combate.
    int encounterChance = 0;
    std::vector<std::string> encounterMaps;
};

// Entrada de cualquier lista de propContainer (SKALDProjectData.PropContainers.Prop). Solo lo que usa el motor.
struct PropData {
    std::string id;
    std::string type;       // nombre de la lista: doors, lightSources, containers…
    std::string modelPath;  // images/props/<modelPath> (imagen completa: Prop.drawFullModel() siempre es true)
    std::string animation;  // si no está vacía: images/animations/<animation>, fotograma de su tira
    // animationStrip: la tira de fotogramas (Prop: setBaseAnimation); null = ANI_PropBase (0-3 a 6 fps).
    std::string animationStripId;
    const AnimationDef* animationStrip = nullptr;
    std::string lightModel; // images/light/<lightModel>; vacío = "Round2Yellow"
    // Fuentes de luz (LightSource): partículas mientras están encendidas / al apagarse, y dónde salen.
    std::string particleEffect, deactivateEffect;
    int emitterX = 0, emitterY = 0;
    int light = 0;          // radio de luz
    float lightStrength = 0.0f;
    int pixelXOffset = 0;
    int pixelYOffset = 0;
    int tileWidth = 1, tileHeight = 1;  // casillas que ocupa (Prop.getTileWidth/Height: "width"/"height")
    bool impassable = false;
    bool noVisibility = false;
    bool preferForeground = true;
    bool hidden = false;
    bool active = true;     // las fuentes de luz solo alumbran activas (PropLightSource.getLight)
    std::string title;      // nombre ("You see: …")
    std::string description;

    // PropActivatable (puertas, escaleras, contenedores, fuentes de luz, objetos interactivos…).
    bool activatable = false;
    bool lockable = false;  // PropLockable: puertas, escaleras y contenedores
    bool container = false;
    bool playerInteractive = true;
    bool canActivate = true;
    bool canDeactivate = true;
    bool autoToggle = true;
    std::string deactivatedImage;  // imagen al desactivarse (puerta abierta, cofre abierto)
    std::string activateSound, deactivateSound;  // PropActivatable.playActivateSound / playDeactivateSound
    std::string verbTrigger, activeVerbTrigger, deactivatedVerbTrigger, activationTrigger, deactivationTrigger;
    std::string trap;
    std::string digTrigger;  // PropTrigger: lo que se encuentra al cavar en su casilla
    // PropLockable
    bool locked = false, forceable = false, pickable = false;
    int pickDifficulty = 0, forceDifficulty = 0;
    bool illegal = false;   // Prop.isIllegal: abrirlo enfada a su facción si alguno de ella lo ve
    bool highlight = false; // Prop.shouldBeHighlighted: lleva contorno bajo el ratón o con la tecla de resaltar
    int spotDC = 0;         // Prop.getSpotDC: dificultad de Percepción para descubrirlo si está oculto
    std::string apperance;  // paquete de aspecto: sus colores sustituyen a los marcadores SWAP_* de la imagen
    bool colorSwap = false; // Prop.colorSwap
    std::string verb;       // Prop.getVerb (el botón de la prueba de un PropTest)
    std::string craftingType;  // PropWorkBench (Kitchen, Alchemist)
    // PropTest (testProps): prueba de atributo con dados al usarlo, con un objeto que puede ahorrarla.
    bool testRandom = false, consumeBonusItem = false;
    int testDifficulty = 0;
    std::string testAttribute, successTrigger, failureTrigger, successDescription, failureDescription;
    std::string bonusItem, bonusItemVerb, bonusItemTrigger, bonusItemDescription;
    std::string faction;
    std::string key;
    // PropCont: equipo que llena su casilla al cargar el mapa. PropPickup: equipos que se reciben al recogerlo.
    std::string loadout;
    std::vector<std::string> pickupLoadout;
    // PropWarp
    bool ascend = false, descend = false, toOverland = false, toMap = false;
    std::string warpMap;
    // PropTrigger: scripts al intentar entrar, al entrar (la primera vez y siempre) y al salir de la casilla.
    std::string tryEnterTrigger, firstTimeTrigger, enterTrigger, leaveTrigger, combatLaunchTrigger;
};

// Color de uiContainer/colorData: valor y su sombra (otro id), para el cambio de paleta.
// Entrada de la enciclopedia (encylopediaContainer/tooltipContainer): concepto con sus palabras clave.
struct TooltipEntryDef {
    std::string id, title, description, keywords;  // keywords: separadas por comas ("" = su título)
};

struct ColorDef {
    Color32 color;
    std::string shade;
};

// Aspecto (data/apperanceData): listas de colores y estilos entre los que se elige.
struct AppearanceDef {
    std::vector<std::string> mainColors, secColors, tertiaryColors, skinColors, hairColors;
    std::vector<std::string> hairStyles, beardStyles, femaleHairStyles;
    std::string idleAnim, femaleIdleAnim;
    std::string portraitPath, femalePortraitPath;  // ids de apperanceElementContainers/portraitData
};

// Modelos de cada parte del cuerpo de una prenda (ItemClothing: torso, piernas, brazos y capa).
struct ClothingDef {
    std::string torso, legs, arms, cloak;
};

// Personaje (characterContainer/*).
struct CharacterDef {
    std::string id, title, description;
    bool male = true;
    bool paperDoll = false;
    bool drawClothing = true;
    bool paletteSwap = false;
    int modelXOffset = 0, modelYOffset = 0;
    std::vector<std::string> appearancePacks, loadouts;
    // Estadísticas (Character(npcRawData))
    int level = 1;
    int strength = 0, agility = 0, fortitude = 0, intellect = 0, presence = 0, combatMoves = 0;
    std::string race, classKit, background;
    std::vector<std::string> factions, feats, abilities, spells;
    bool recruitable = false, unique = false, persistent = false;
    std::vector<std::string> unarmedDamageType;
    // PNJ: modelo (images/models/<modelPath> si no es "paper doll"), tamaño, nivel por escala y comportamiento.
    std::string modelPath, imagePath;
    int tileWidth = 1, tileHeight = 1;
    int levelOffset = 0, maxLevel = 1;
    int baseReaction = 50, relationshipRank = 1;
    bool hostile = false, busy = false, interactable = false, mercenary = false, fireable = true, alert = false,
         afraid = false, asleep = false, deserts = true, willTrade = false, canAttack = true, deluxeEdition = false;
    float mercenaryPriceModifier = 1.0f;
    std::vector<std::string> loadoutLootList;
    std::string moveMode, store;
    // Scripts (Character.process*Trigger)
    std::string becomeFriendlyTrigger, becomeUnfriendlyTrigger, deathTrigger, deathSound, attackSound, alertTrigger,
        clearAlertTrigger, spottedTrigger, victoryTrigger, talkTrigger, firstTimeTalkTrigger, isHitTrigger, halfLifeTrigger,
        partyTalkTrigger, contactTrigger, approachTrigger, firstTimeContactTrigger;
};

// Tienda (data/storeData: StoreDataContainer.StoreData).
struct StoreDef {
    std::string id, title;
    std::vector<std::string> itemTypes, loadouts;
    std::string restockTrigger, mountTrigger;
    int minRarity = 0, maxRarity = 3, minMagic = 0, maxMagic = 0;
    int restockRate = 0, slotsPerType = 5, startingGold = 1000;
    float valueMultiplier = 1.0f, buyMultiplier = 0.0f;
    bool fence = false, fullStock = false;
    bool serviceHeal = false, serviceIdentify = false, serviceRest = false, serviceRepair = false, serviceCarouse = false;
};

// Facción (data/factionData): sus miembros se vuelven hostiles juntos (FactionControl.Faction).
struct FactionDef {
    std::string id, title, description;
    bool willGoHostile = true, willGoFriendly = true;
    int playerRelation = 50;
    std::string apperancePack, loadout, hostileTrigger, friendlyTrigger;
};

// Misión (questContainers: sideQuests y mainQuests, con sus submisiones anidadas en "list").
struct QuestDef {
    std::string id, title;
    bool open = false, main = false, hidden = false, completesParent = false, optional = false;
    int rewardXP = 0, rewardXPPercentage = 0, rewardGold = 0;
    std::string begunDescription, completedDescription, failedDescription, rewardDescription, aboutDescription;
    std::string begunLogString, completedLogString, failedLogString, rewardLogString;
    std::string openTrigger, begunTrigger, completedTrigger, failedTrigger, rewardTrigger;
    std::vector<std::string> startsSubQuests, prerequisiteQuests, nextQuests;
    std::string parentQuest, successCriteria, rewardLoadout;
    std::vector<std::string> children;     // las submisiones de su "list"
    std::vector<std::string> descendants;  // QuestData.getBaseList: todas (primero las hijas, luego las de cada una)
};

// Entrada del diario (journalContainers).
struct JournalEntryDef {
    std::string id, title, description;
};

// Logro (achievementContainers/steamAchievementData).
struct AchievementDef {
    std::string id, title, description, addedTrigger;
    int requiredAmount = 0;
    std::vector<std::string> conferredAbilities;
};

// Escena animada (cutsceneContainers): capas que se desplazan (ParallaxControl) y textos que van saliendo.
struct CutSceneDef {
    struct Layer {
        std::string imagePath;
        float homingSpeed = 0.0f;
        int xBase = 0, yBase = 0, xTarget = 0, yTarget = 0, xDegree = 0, yDegree = 0;
    };
    std::string id, folderPath, descriptionLine, exitTrigger, nextCutScene, musicPath;
    int duration = 0, delay = 0, parSpeedRatio = 100;
    bool arrivalScroll = false;
    std::vector<Layer> layers;
};

// Estado (conditionContainers): de momento lo que hace falta fuera de combate (dormido, invisible, luz…).
// Los efectos sobre los atributos y el resto llegarán con los estados en combate.
struct ConditionDef {
    std::string id, title, description, imagePath, modelPath;
    std::vector<std::string> baseConditionsCaused;  // "Asleep", "Stunned", "Invisible", "Panicked"…
    std::vector<std::string> primaryAffectedAttributes, secondaryAffectedAttributes;
    int primaryMagnitude = 0, secondaryMagnitude = 0;
    std::string resistanceAttribute, saveAttribute;
    int saveDifficulty = 0;
    float illuminationDegree = 0.0f;
    int illuminationRange = 0;
    std::string illuminationImage;
    bool isAdvantage = false, isMagical = false, autoClearAtEndOfCombat = true, restClears = true, singleTurnEndOfTurn = false,
         singleTurnStartOfTurn = false, chanceToSaveEachTurn = false, magicClears = false;
    std::vector<std::string> abilitiesConferred, targetParticleEffects;
    bool causes(const char* base) const {
        for (const std::string& b : baseConditionsCaused) {
            if (b == base) return true;
        }
        return false;
    }
};

// Atributo (data/attributeData): cómo se calcula su valor.
struct AttributeDef {
    std::string id, title, abbreviation, suffix, type;
    std::string rootAbility;        // atributo primario del que sale parte del valor
    int ranks = 0;                  // rangos iniciales
    int minValue = 0, maxValue = 1000;
    float levelFactor = 0.0f;       // valor extra por nivel
    float rootFactor = 1.0f;        // rootFactorPercentage / 100
    bool usesPrimaryAsRoot = false; // la raíz es el atributo principal de la clase
    std::string description;
    // El equipo que resta (o suma) al atributo: armadura, casco, guantes, calzado y la ropa (reacción).
    bool countArmor = false, countHelmet = false, countGlove = false, countShoe = false, countOutfit = false;
};

// Raza, clase, arquetipo de clase o trasfondo (SKALDProjectData.CharacterFeature y derivados).
struct FeatureDef {
    std::string id, title, description;
    std::vector<std::string> feats, abilities, spells, loadouts, appearancePacks;
    int bonusDP = 0;
    bool hidden = false, selectable = true, deluxe = false;
    // Clases
    std::string archetype, mainAttribute;
    std::vector<std::string> playerLoadout;
    int levelUpHP = 0, levelUpSP = 0;
    // Razas
    int startingWounds = 0;
    std::string deathSound;  // CharacterRace.getDeathSound
    // Armas y armaduras permitidas (CharacterFeature.updateAllowedItems)
    std::vector<std::string> allowedArmors, allowedWeaponWeights, allowedWeaponTypes;
};

// Dote (featContainers): rangos que se compran con puntos de desarrollo y dan habilidades.
struct FeatTierDef {
    int rank = 0;
    std::vector<std::string> abilities, spells;
    std::string spellSchool;
    int spellsAdded = 0;
};
struct FeatDef {
    std::string id, title, description, imagePath, prereqFeat, type;
    int prereqLevel = 0, startingRank = 0, tier = 0;
    bool recommended = false;
    std::vector<FeatTierDef> tiers;
};

// Dificultad (data/difficultyData): las repeticiones de tiradas y las ayudas de cada nivel.
struct DifficultyDef {
    std::string id, title, description;
    int playerAttributeTestRerolls = 0, playerRerolls = 0, enemyRerolls = 0, playerDamageRerolls = 0, enemyDamageRerolls = 0,
        maxMissSmoothing = 0;
    bool xpForDowned = false, healFullyAfterCombat = false, ignoreEncumberance = false, cannotDie = false, ignoreFood = false,
         ignoreTrashMobs = false;
};

// Habilidad (abilityContainers): pasivas (suben o bajan atributos), maniobras, hechizos y activadas.
enum class AbilityKind { Passive, Maneuver, Spell, Triggered };
// Cuándo se dispara una habilidad activada (TriggeredAbility.triggerOn*). Las de daño y de lanzar hechizos
// existen en los datos, pero el original nunca las dispara.
enum class TriggerEvent {
    MeleeHit, RangedHit, UnarmedHit, ManeuverHit, BackstabHit, CriticalHit, ChargeHit, AnyDamage, WoundDamage, Dead,
    Defending, CombatStart, CombatEnd, KilledTarget, KilledMarkedTarget, AllyDead, Miss, Spellcasting, Dodge, DodgeMelee,
    StartOfTurn
};
struct AbilityDef {
    std::string id, title, description, getTrigger;
    AbilityKind kind = AbilityKind::Passive;
    int bonusMagnitude = 0, penaltyMagnitude = 0;
    std::vector<std::string> bonusAttributes, penaltyAttributes, staticConditions;
    std::string imagePath;
    std::vector<std::string> school;  // hechizos: escuelas (ATT_SpellList…)
    int tier = 0;                     // hechizos: nivel (1-4)

    // ActiveAbility (maniobras, hechizos y activadas): objetivos, requisitos y efectos.
    std::string effectPattern;  // Self, Touch, Point, Melee, Sphere, Line, Cone, Aura, All…
    int radius = 0;
    bool targetAllies = false, targetEnemies = false, isPositiveForTarget = false;
    bool targetMustSee = false, targetMustHear = false;
    std::string userAttribute, targetAttribute;  // salvación: 2d6 + atributo del objetivo contra el del usuario
    std::string useTrigger, successTrigger, failureTrigger, soundEffect, useAnimation;
    std::vector<std::string> userParticleEffect, tileParticleEffect;
    std::vector<std::string> useEffect, successEffect, failureEffect, creatureSummoned;
    bool userMustMove = false, userMustSee = false, userMustSpeak = false;
    bool armedMelee = true, ranged = true, unarmed = true;
    bool requireShield = false, requireBow = false, requireSword = false, requireAxe = false, requireClub = false,
         requirePolearm = false, requireBlunt = false, requirePiercing = false, requireSlashing = false,
         requireLight = false, requireMedium = false, requireHeavy = false, requireOutOfMelee = false;
    // UseableAbility (maniobras y hechizos): coste.
    int useCost = 0, itemUseCost = 0;
    std::string resourceType, timeCost;
    std::vector<std::string> requiredItems;
    bool AIUseable = false;
    int AIUseChance = 0;
    // Hechizos
    int cascadeDCMod = 0;
    bool useInCombat = false, useOutsideCombat = false;
    // Maniobras
    int coolDownCost = 0, toHitBonus = 0, damageBonus = 0;
    bool attackBased = false, armorPiercing = false, autoCrit = false;
    bool addManeuverBonus = false, addCombatDamageOnHit = false, allowCrit = false, allowBackstab = false;
    // Activadas
    int triggerChance = 100;
    uint32_t triggers = 0;  // bits de TriggerEvent
    bool triggersOn(TriggerEvent e) const { return (triggers >> static_cast<int>(e)) & 1u; }
};

// Efecto (effectContainers): lo que hace una habilidad activa al acertar (daño, curación, estados…).
struct EffectDef {
    std::string id, title;
    std::vector<std::string> addedConditions, removedConditions, removedBaseConditions, damageTypes;
    bool randomizeCondition = false, addNumericalBonus = false;
    bool removeAllFirstAidConditions = false, removeAllMagicalConditions = false, removeAllRestClearsConditions = false,
         removeAllPositiveConditions = false, removeAllNegativeConditions = false, removeAllConditions = false;
    std::string userAttribute, targetAttribute, triggerOnTarget, soundEffects;
    std::vector<std::string> targetParticleEffects, userParticleEffects, tileParticleEffects;
    int minDamage = 0, maxDamage = 0, minHealing = 0, maxHealing = 0, minAttunement = 0, maxAttunement = 0, knockback = 0;
};

// Desplazamiento de una parte del modelo en un fotograma (FrameOffsetControl.OffsetData).
struct FrameOffset {
    int x = 0, y = 0, frame = 0;
    bool rotateLeft = false, flipped = false;
};
using OffsetTable = std::unordered_map<int, FrameOffset>;

// Tablas de FrameOffsetControl extraídas del código del juego por el conversor (data/codigo/).
struct ModelOffsets {
    OffsetTable torso, cloak, arms, legs, head, shield, light, weapon, swoosh, banner, global;
    bool loaded = false;
    static const FrameOffset* find(const OffsetTable& table, int frame) {
        auto it = table.find(frame);
        return it == table.end() ? nullptr : &it->second;
    }
};

// Nodo de escena (data/sceneData: contenedor -> escena -> nodos -> salidas).
struct SceneExitData {
    std::string option, target, alternateTarget, key, exitTrigger, testAttribute;
    int difficulty = 0;
    bool randomRoll = false;
};
struct SceneNodeData {
    std::string id, title, description, imagePath, launchTrigger;
    bool setMainCharacter = false;
    bool clearIfDead = false;
    std::vector<SceneExitData> exits;
};

// Tutorial (encylopediaContainer/tutorialContainer).
struct TutorialData {
    std::string id, title, description, secondaryDescription, imagePath, nextTutorial;
    std::string descriptionController, secondaryDescriptionController;  // textos para jugar con mando
    int priority = 0;
};

// Subconjunto de data/mapMetaData que usa el motor por ahora.
struct MapMeta {
    std::string id;
    std::string title;
    std::string description;  // para la escena "Enter / Leave"
    std::string imagePath;
    std::string musicPath;
    std::string mapAboveId;
    std::string mapBelowId;
    std::string containerMapId;  // mapa del mundo que contiene a este (salida "al exterior")
    std::string northEdgeMapId, eastEdgeMapId, southEdgeMapId, westEdgeMapId;
    std::string enterTrigger, firstTimeEnterTrigger, leaveTrigger, firstTimeLeaveTrigger;
    int startX = 0;
    int startY = 0;
    float maxLightLevel = 1.0f;  // luz ambiente base (Map.baseAmbientLightLevel)
    bool dayNightCycleLight = true;
    bool fogRegrows = false;
    bool drawAsCube = true;      // dibujar el mapa superior (techos) por encima
    bool overland = false;       // mapa del mundo (el personaje lleva el estandarte)
    bool whiteGround = false;    // Map.isGroundWhite: la rejilla táctica va en su versión no gris
    bool canRestHere = true;     // se puede acampar (Map.canMakeCampOnThisMap)
    bool canRestInBedHere = true;  // se puede dormir en una cama (Map.canSleepInBedOnMap)
    bool canFightHere = true;    // Map.canLaunchCombatHere (y no en el mapa del mundo)
    std::string combatMusicPath;
    bool enterPrompt = false;    // al entrar desde otro mapa, pregunta antes (escena "Enter / Leave")
    bool dynamicEnc = true;      // se pueden disparar sucesos al andar (Map.dynamicEnc)
    bool deleteAllOnLeave = false;  // al salir se borra lo que haya (PNJ, props, objetos): mapas de encuentros
};

// Suceso (data/eventContainer): un script (o una escena) que salta al dar un paso si está activo y se cumplen sus
// condiciones (DynamicEventControl.SkaldEvent).
struct EventDef {
    std::string id, title, description, imagePath, condition, trigger;
    bool active = false, essential = false, repeatable = false, seaEvent = false, overlandEvent = false, trashMob = false;
    int weight = 10, priority = 100, minLevel = 1, maxLevel = 100;
    std::vector<std::string> requiredCharacters, requiredMaps, requiredTiles;
};

// Receta (data/recipeContainers, RecipeContainers.Recipe): ingredientes de una mesa de trabajo y lo que da.
struct RecipeDef {
    std::string id, title;
    std::vector<std::string> craftingType;  // Kitchen, Alchemist…
    std::vector<std::string> componentList, multiComponentList, yields;
    int multiNumber = 1, numberYielded = 1, difficulty = 0;
    bool alwaysAvailable = false;
};

// Vehículo (data/vehicleContainer, Vehicle/Ship): un barco que lleva al grupo por el agua del mapa del mundo.
struct VehicleDef {
    std::string id, title, description;
    std::string modelPath;  // images/models/<modelPath> (vacío: "Caravel"); 4 fotogramas navegando y 4 quieto
    std::string nestedMap;  // su cubierta (Vehicle.getNestedMapId)
};

// Encuentro (data/encounterContainer, EncounterControl.Encounter): un suceso del mapa del mundo que monta un
// mapa de combate con enemigos al azar (según el poder del grupo).
struct EncounterDef {
    EventDef event;
    bool stealth = false, flee = false, diplomacy = false, bribes = false;
    float minFactor = 1.0f, maxFactor = 1.0f;
    int maxCreatureNumber = 6, propChance = 100;
    std::vector<std::string> enemiesList, setEnemiesList, props, loadouts, maps;
};

// Equivalente (parcial) de GameData del original: tablas de datos cargadas al arrancar.
class GameData {
public:
    // Devuelve false (y registra el motivo) si faltan datos o son de otra versión.
    bool load(Assets& assets);

    const TerrainTile* terrain(const std::string& id) const;
    const MapMeta* mapMeta(const std::string& id) const;
    // Id de mapa escrito sin respetar mayúsculas ("map_shipdeckintro") → id real, o "" si no existe (depuración).
    std::string findMapId(const std::string& anyCase) const;
    const PropData* prop(const std::string& id) const;
    const Font& font(const std::string& id) const;
    const AnimationDef* animation(const std::string& id) const;
    const ColorDef* color(const std::string& id) const;  // sin distinguir mayúsculas (como C64Color)
    const AppearanceDef* appearance(const std::string& id) const;
    const CharacterDef* character(const std::string& id) const;
    // Objetos (GameData.getItemRawData), encantamientos y equipos (loadouts).
    const ItemDef* item(const std::string& id) const;
    const EnchantmentDef* enchantment(const std::string& id) const;
    const LoadoutDef* loadout(const std::string& id) const;
    // GameData.searchForItems: objetos de un tipo ("MeleeWeapon", "Armor"…) con rareza y magia en el rango.
    std::vector<std::string> searchItems(const std::string& type, int minRarity, int maxRarity, int minMagic,
                                         int maxMagic) const;
    std::string hairModel(const std::string& id) const;   // apperanceElementContainers/hairData -> modelPath
    std::string beardModel(const std::string& id) const;
    const std::vector<std::string>& colorIds(const char* list) const;  // "skin", "hair", "clothing"…
    const ModelOffsets& modelOffsets() const { return modelOffsets_; }
    // Colores marcador SWAP_* (de data/codigo/colores_marcador.json).
    bool markerColor(const std::string& name, Color32& out) const;

    // GameData.getScene: el nodo 'nodeId' de la escena 'sceneId' (nulo si no existe).
    const SceneNodeData* sceneNode(const std::string& sceneId, const std::string& nodeId) const;
    // data/scriptContainer: scripts con nombre ({runScript|SCR_…}).
    std::string script(const std::string& id) const;
    const TutorialData* tutorial(const std::string& id) const;
    // Nombre de un atributo (data/attributeData), para las opciones de escena con prueba.
    std::string attributeTitle(const std::string& id) const;
    const AttributeDef* attribute(const std::string& id) const;
    // GameData.getTooltipsByCategories ("Rules", "Lore").
    std::vector<TooltipEntryDef> tooltipEntries(const std::string& category) const;
    // En el orden en que los recorre el original: getAbilityRawDataIdList (pasivas, maniobras, hechizos,
    // activadas), getConditionDataIdList (naturales, tácticos, mágicos) y getAttributeDataIdList.
    const std::vector<std::string>& abilityOrder() const { return abilityOrder_; }
    const std::vector<std::string>& conditionOrder() const { return conditionOrder_; }
    const std::vector<std::string>& attributeOrder() const { return attributeOrder_; }
    const std::vector<std::string>& archetypeIds() const { return archetypeIds_; }
    // Los ids de una lista de itemContainer ("foods", "consumeables"…), en el orden de los datos.
    const std::vector<std::string>& itemListIds(const std::string& list) const;
    const FeatureDef* classDef(const std::string& id) const;  // clases, clases de PNJ y arquetipos
    const FeatureDef* raceDef(const std::string& id) const;
    const FeatureDef* backgroundDef(const std::string& id) const;
    // Las clases y trasfondos de jugador (classContainer / backgrounContainer), en el orden de los datos.
    const std::vector<std::string>& playerClassIds() const { return playerClasses_; }
    const std::vector<std::string>& playerBackgroundIds() const { return playerBackgrounds_; }
    const FeatDef* feat(const std::string& id) const;
    const AbilityDef* ability(const std::string& id) const;
    const EffectDef* effect(const std::string& id) const;
    std::string factionName(const std::string& id) const;
    const FactionDef* faction(const std::string& id) const;
    const StoreDef* store(const std::string& id) const;  // GameData.getStoreRawData
    const std::vector<FactionDef>& factions() const { return factions_; }
    const ConditionDef* condition(const std::string& id) const;
    // GameData.getConditionName: el título del estado (o su id si no existe).
    std::string conditionName(const std::string& id) const;
    // GameData.getAllSpells: todos los hechizos, en el orden de los datos.
    std::vector<const AbilityDef*> allSpells() const;
    // GameData.getSpellRawDataList: los hechizos de una escuela, en el orden de los datos.
    std::vector<const AbilityDef*> spellsOfSchool(const std::string& schoolId) const;
    std::string portraitModel(const std::string& portraitId) const;  // apperanceElementContainers/portraitData
    // GameData.getPlayerHairStyles / getPlayerBeardStyles / getPlayerPortraits: los que puede elegir el jugador
    // (los Deluxe, solo con la Deluxe), en el orden de los datos.
    struct AppearanceChoice {
        std::string id, title;
        bool deluxe = false;
    };
    std::vector<AppearanceChoice> playerHairStyles() const { return filterDeluxe(playerHair_); }
    std::vector<AppearanceChoice> playerBeardStyles() const { return filterDeluxe(playerBeards_); }
    std::vector<AppearanceChoice> playerPortraits() const { return filterDeluxe(playerPortraits_); }
    int startingDP() const { return startingDP_; }
    int levelUpDP() const { return levelUpDP_; }
    int levelCap() const { return maxLevel_; }
    const std::string& startingTrigger() const { return startingTrigger_; }

    // data/variableContainer: variables del juego con su valor inicial (el campo "description").
    const std::vector<std::pair<std::string, std::string>>& variables() const { return variables_; }

    const std::string& startingMap() const { return startingMap_; }
    // GameData.getDifficultyDataList: las dificultades en el orden de los datos.
    const std::vector<DifficultyDef>& difficulties() const { return difficulties_; }
    // StringListData: los textos de una lista (nulo si no existe).
    const std::vector<std::string>* randomList(const std::string& id) const {
        auto it = stringLists_.find(id);
        return it == stringLists_.end() ? nullptr : &it->second;
    }
    const std::vector<EventDef>& events() const { return events_; }
    const std::vector<EncounterDef>& encounters() const { return encounters_; }  // GameData.getEncounterList
    const VehicleDef* vehicle(const std::string& id) const;                       // GameData.getVehicleRawData
    const std::vector<RecipeDef>& recipes() const { return recipes_; }             // GameData.getAllRecipes
    // GameData.getQuestList: las misiones y sus submisiones (primero las secundarias), sin repetir.
    const std::vector<QuestDef>& quests() const { return quests_; }
    const QuestDef* quest(const std::string& id) const;  // getQuestRawData (el id exacto)
    const JournalEntryDef* journalEntry(const std::string& id) const;
    const std::vector<std::string>& journalEntryIds() const { return journalIds_; }  // getAllJournalRawDataId
    const AchievementDef* achievement(const std::string& id) const;
    const CutSceneDef* cutScene(const std::string& id) const;
    // MainControl.isDeluxeEdition (lo decide el conversor: ver manifest.json).
    bool isDeluxeEdition() const { return deluxe_; }
    const std::string& gameVersion() const { return gameVersion_; }
    const std::string& moduleTitle() const { return moduleTitle_; }  // GameData.getCurrentModuleTitle

private:
    bool loadCharacterData(Assets& assets);
    bool loadCharacterFeatures(Assets& assets);
    bool loadItemData(Assets& assets);
    void loadStoryData(Assets& assets);  // misiones, diario, logros y escenas animadas (GameDataStory.cpp)

    std::unordered_map<std::string, TerrainTile> terrain_;
    std::unordered_map<std::string, MapMeta> maps_;
    std::unordered_map<std::string, PropData> props_;
    std::unordered_map<std::string, AnimationDef> animations_;
    std::unordered_map<std::string, ColorDef> colors_;  // clave en mayúsculas
    std::unordered_map<std::string, std::vector<std::string>> colorLists_;
    std::unordered_map<std::string, AppearanceDef> appearances_;
    std::unordered_map<std::string, CharacterDef> characters_;
    std::unordered_map<std::string, ItemDef> items_;
    std::unordered_map<std::string, std::vector<std::string>> itemLists_;  // ids por lista, en el orden de los datos
    std::vector<std::string> abilityOrder_, conditionOrder_, attributeOrder_, archetypeIds_;
    std::vector<std::pair<std::string, std::vector<TooltipEntryDef>>> tooltipCategories_;
    std::unordered_map<std::string, EnchantmentDef> enchantments_;
    std::unordered_map<std::string, LoadoutDef> loadouts_;
    std::unordered_map<std::string, std::string> hairModels_, beardModels_;
    std::unordered_map<std::string, Color32> markerColors_;
    ModelOffsets modelOffsets_;
    std::unordered_map<std::string, Font> fonts_;
    Font fallbackFont_;
    std::vector<std::pair<std::string, std::string>> variables_;
    std::unordered_map<std::string, std::unordered_map<std::string, SceneNodeData>> scenes_;
    std::unordered_map<std::string, std::string> scripts_;
    std::unordered_map<std::string, TutorialData> tutorials_;
    std::unordered_map<std::string, AttributeDef> attributes_;
    std::unordered_map<std::string, FeatureDef> classes_, races_, backgrounds_;
    std::unordered_map<std::string, FeatDef> feats_;
    std::unordered_map<std::string, AbilityDef> abilities_;
    std::vector<std::string> spellOrder_;  // ids de los hechizos en el orden de spellContainer
    std::unordered_map<std::string, EffectDef> effects_;
    std::unordered_map<std::string, std::string> conditionNames_;
    std::unordered_map<std::string, std::string> factionNames_;
    std::vector<FactionDef> factions_;
    std::unordered_map<std::string, StoreDef> stores_;
    std::vector<RecipeDef> recipes_;
    std::unordered_map<std::string, VehicleDef> vehicles_;
    std::vector<EncounterDef> encounters_;
    std::vector<EventDef> events_;
    std::vector<QuestDef> quests_;
    std::unordered_map<std::string, size_t> questIndex_;
    std::unordered_map<std::string, JournalEntryDef> journal_;
    std::vector<std::string> journalIds_;
    std::unordered_map<std::string, AchievementDef> achievements_;
    std::unordered_map<std::string, CutSceneDef> cutScenes_;
    std::unordered_map<std::string, ConditionDef> conditions_;
    std::unordered_map<std::string, std::string> portraits_;
    std::vector<AppearanceChoice> playerHair_, playerBeards_, playerPortraits_;
    std::vector<AppearanceChoice> filterDeluxe(const std::vector<AppearanceChoice>& list) const {
        std::vector<AppearanceChoice> out;
        for (const AppearanceChoice& c : list) {
            if (deluxe_ || !c.deluxe) out.push_back(c);
        }
        return out;
    }
    int startingDP_ = 7, levelUpDP_ = 3, maxLevel_ = 25;
    std::string startingTrigger_;
    std::string startingMap_;
    std::vector<DifficultyDef> difficulties_;
    std::unordered_map<std::string, std::vector<std::string>> stringLists_;
    std::vector<std::string> playerClasses_, playerBackgrounds_;
    bool deluxe_ = false;
    std::string gameVersion_;
    std::string moduleTitle_;
};

}  // namespace skald
