#include "game/GameData.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "core/Log.h"

namespace skald {

namespace {
std::vector<std::string> stringList(const Json& j, const char* key);  // (más abajo)
EventDef parseEvent(const Json& j);
}

bool GameData::load(Assets& assets) {
    Json manifest = assets.readJson("manifest.json");
    if (manifest.is_null()) {
        logError("No hay datos convertidos en '%s'. Ejecuta tools/convertir.py (ver tools/README.md).",
                 assets.root().c_str());
        return false;
    }
    const int version = manifest.value("format_version", 0);
    if (version != kExpectedFormatVersion) {
        logError("datos_convertidos tiene format_version %d y el motor espera %d: vuelve a ejecutar el conversor.",
                 version, kExpectedFormatVersion);
        return false;
    }
    gameVersion_ = manifest.value("game_version", "");
    deluxe_ = manifest.value("deluxe_edition", false);

    Json meta = assets.readJson("data/meta.json");
    if (meta.is_null()) return false;
    startingMap_ = meta.value("startingMap", "");
    moduleTitle_ = meta.value("title", "");
    startingTrigger_ = meta.value("startingTrigger", "");
    startingDP_ = meta.value("startingDP", 7);
    levelUpDP_ = meta.value("levelUpDP", 3);
    maxLevel_ = meta.value("maxLevel", 25);

    for (const char* list : {"terrainTiles", "technicalTiles", "infoTiles"}) {
        Json tiles = assets.readJson(std::string("data/terrainContainers/") + list + ".json");
        if (!tiles.is_array()) return false;
        for (const Json& j : tiles) {
            TerrainTile t;
            t.id = j.value("id", "");
            t.modelPath = j.value("modelPath", "");
            t.animation = j.value("animation", "");
            t.sheetWidth = j.value("sheetWidth", 16);
            t.technical = j.value("technical", false);
            t.infoTile = j.value("infoTile", false);
            t.impassable = j.value("impassable", false);
            t.overlay = j.value("overlay", false);
            t.drawBehind = j.value("drawBehind", false);
            t.animateAsWater = j.value("animateAsWater", false);
            t.water = j.value("water", false);
            t.noVisibility = j.value("visibility", false);
            t.forceOutside = j.value("forceOutside", false);
            t.npcBlocked = j.value("npcBlocked", false);
            t.concealed = j.value("concealed", false);
            t.light = j.value("light", 0);
            if (t.infoTile) {
                t.title = j.value("title", "");
                t.description = j.value("description", "");
                t.encounterChance = j.value("encounterChance", 0);  // MapTile.setTerrain
                t.encounterMaps = stringList(j, "encounterMaps");
            }
            terrain_[t.id] = std::move(t);
        }
    }

    // Todas las listas de propContainer (puertas, fuentes de luz, contenedores…).
    for (const char* list : {"doors", "beds", "warps", "containers", "triggers", "spawners", "lightSources",
                             "interactives", "testProps", "beacons", "decoratives", "traps", "inspectables",
                             "pickups", "workBenches"}) {
        Json props = assets.readJson(std::string("data/propContainer/") + list + ".json");
        if (!props.is_array()) return false;
        for (const Json& j : props) {
            PropData p;
            p.id = j.value("id", "");
            p.type = list;
            p.modelPath = j.value("modelPath", "");
            p.animation = j.value("animation", "");
            p.animationStripId = j.value("animationStrip", "");
            p.lightModel = j.value("lightModel", "");
            p.particleEffect = j.value("particleEffect", "");
            p.deactivateEffect = j.value("deactivateEffect", "");
            p.emitterX = j.value("emitterX", 0);
            p.emitterY = j.value("emitterY", 0);
            p.light = j.value("light", 0);
            p.lightStrength = j.value("lightStrength", 0.0f);
            p.pixelXOffset = j.value("pixelXOffest", 0);  // sic: errata del original
            p.tileWidth = j.value("width", 1);
            p.tileHeight = j.value("height", 1);
            p.pixelYOffset = j.value("pixelYOffest", 0);
            p.impassable = j.value("impassable", false);
            p.noVisibility = j.value("visibility", false);
            p.preferForeground = j.value("preferForeground", true);
            p.hidden = j.value("hidden", false);
            p.active = j.value("active", true);
            p.title = j.value("title", "");
            p.description = j.value("description", "");
            const std::string type = list;
            p.lockable = type == "doors" || type == "warps" || type == "containers";
            p.activatable = p.lockable || type == "beds" || type == "interactives" || type == "pickups" ||
                            type == "traps" || type == "inspectables" || type == "testProps" ||
                            type == "workBenches" || type == "lightSources";
            p.container = type == "containers";
            p.playerInteractive = j.value("playerInteractive", true);
            p.canActivate = j.value("canActivate", true);
            p.canDeactivate = j.value("canDeactivate", true);
            p.autoToggle = j.value("autoToggle", true);
            p.deactivatedImage = j.value("deactivatedImage", "");
            p.activateSound = j.value("activateSound", "");
            p.deactivateSound = j.value("deactivateSound", "");
            p.verbTrigger = j.value("verbTrigger", "");
            p.activeVerbTrigger = j.value("activeVerbTrigger", "");
            p.deactivatedVerbTrigger = j.value("deactivatedVerbTrigger", "");
            p.activationTrigger = j.value("activationTrigger", "");
            p.deactivationTrigger = j.value("deactivationTrigger", "");
            p.trap = j.value("trap", "");
            p.locked = j.value("locked", false);
            p.forceable = j.value("forceable", false);
            p.pickable = j.value("pickable", false);
            p.pickDifficulty = j.value("pickDifficulty", 0);
            p.forceDifficulty = j.value("forceDifficulty", 0);
            p.illegal = j.value("illegal", false);
            p.verb = j.value("verb", "");
            p.digTrigger = j.value("digTrigger", "");
            p.highlight = j.value("highlight", false);
            p.spotDC = j.value("spotDC", 0);
            p.apperance = j.value("apperance", "");
            p.colorSwap = j.value("colorSwap", false);
            p.craftingType = j.value("craftingType", "");
            p.testRandom = j.value("testRandom", false);
            p.consumeBonusItem = j.value("consumeBonusItem", false);
            p.testDifficulty = j.value("difficulty", 0);
            p.testAttribute = j.value("testAttribute", "");
            p.successTrigger = j.value("successTrigger", "");
            p.failureTrigger = j.value("failureTrigger", "");
            p.successDescription = j.value("successDescription", "");
            p.failureDescription = j.value("failureDescription", "");
            p.bonusItem = j.value("bonusItem", "");
            p.bonusItemVerb = j.value("bonusItemVerb", "");
            p.bonusItemTrigger = j.value("bonusItemTrigger", "");
            p.bonusItemDescription = j.value("bonusItemDescription", "");
            p.faction = j.value("faction", "");
            p.key = j.value("key", "");
            if (type == "containers") p.loadout = j.value("loadout", "");
            if (type == "pickups" && j.contains("pickupLoadout") && j["pickupLoadout"].is_array()) {
                for (const Json& l : j["pickupLoadout"]) {
                    if (l.is_string()) p.pickupLoadout.push_back(l.get<std::string>());
                }
            }
            p.ascend = j.value("ascend", false);
            p.descend = j.value("descend", false);
            p.toOverland = j.value("toOverland", false);
            p.toMap = j.value("toMap", false);
            p.warpMap = j.value("map", "");
            if (type == "triggers") {
                p.tryEnterTrigger = j.value("tryEnterTrigger", "");
                p.firstTimeTrigger = j.value("firstTimeTrigger", "");
                p.enterTrigger = j.value("enterTrigger", "");
                p.leaveTrigger = j.value("leaveTrigger", "");
                p.combatLaunchTrigger = j.value("combatLaunchTrigger", "");
            }
            props_[p.id] = std::move(p);
        }
    }

    // Escenas: el primer nodo con ese id dentro de la primera escena con ese id (GameData.getScene).
    Json scenes = assets.readJson("data/data/sceneData.json");
    if (scenes.is_array()) {
        for (const Json& container : scenes) {
            if (!container.contains("list")) continue;
            for (const Json& scene : container["list"]) {
                const std::string sceneId = scene.value("id", "");
                if (scenes_.count(sceneId) || !scene.contains("list")) continue;
                auto& nodes = scenes_[sceneId];
                for (const Json& n : scene["list"]) {
                    SceneNodeData node;
                    node.id = n.value("id", "");
                    if (nodes.count(node.id)) continue;
                    node.title = n.value("title", "");
                    node.description = n.value("description", "");
                    node.imagePath = n.value("imagePath", "");
                    node.launchTrigger = n.value("launchTrigger", "");
                    node.setMainCharacter = n.value("setMainCharacter", false);
                    node.clearIfDead = n.value("clearIfDead", false);
                    if (n.contains("list")) {
                        for (const Json& e : n["list"]) {
                            SceneExitData exit;
                            exit.option = e.value("option", "");
                            exit.target = e.value("target", "");
                            exit.alternateTarget = e.value("alternateTarget", "");
                            exit.key = e.value("key", "");
                            exit.exitTrigger = e.value("exitTrigger", "");
                            exit.testAttribute = e.value("testAttribute", "");
                            exit.difficulty = e.value("difficulty", 0);
                            exit.randomRoll = e.value("randomRoll", false);
                            node.exits.push_back(std::move(exit));
                        }
                    }
                    nodes[node.id] = std::move(node);
                }
            }
        }
    }
    Json scripts = assets.readJson("data/data/scriptContainer.json");
    if (scripts.is_array()) {
        for (const Json& j : scripts) scripts_.emplace(j.value("id", ""), j.value("description", ""));
    }
    Json tutorials = assets.readJson("data/encylopediaContainer/tutorialContainer.json");
    if (tutorials.is_array()) {
        for (const Json& category : tutorials) {
            if (!category.contains("list")) continue;
            for (const Json& j : category["list"]) {
                TutorialData t;
                t.id = j.value("id", "");
                t.title = j.value("title", "");
                t.description = j.value("description", "");
                t.secondaryDescription = j.value("secondaryDescription", "");
                t.imagePath = j.value("imagePath", "");
                t.nextTutorial = j.value("nextTutorial", "");
                t.descriptionController = j.value("primaryDescriptionController", "");
                t.secondaryDescriptionController = j.value("secondaryDescriptionController", "");
                t.priority = j.value("priority", 0);
                tutorials_.emplace(t.id, std::move(t));
            }
        }
    }
    Json tooltips = assets.readJson("data/encylopediaContainer/tooltipContainer.json");
    if (tooltips.is_array()) {
        for (const Json& category : tooltips) {
            std::vector<TooltipEntryDef> entries;
            if (category.contains("list")) {
                for (const Json& j : category["list"]) {
                    TooltipEntryDef e;
                    e.id = j.value("id", "");
                    e.title = j.value("title", "");
                    e.description = j.value("description", "");
                    e.keywords = j.value("keywords", "");
                    entries.push_back(std::move(e));
                }
            }
            tooltipCategories_.emplace_back(category.value("id", ""), std::move(entries));
        }
    }
    Json attributes = assets.readJson("data/data/attributeData.json");
    if (attributes.is_array()) {
        for (const Json& container : attributes) {
            if (!container.contains("list")) continue;
            for (const Json& j : container["list"]) {
                AttributeDef a;
                a.id = j.value("id", "");
                a.title = j.value("title", "");
                a.abbreviation = j.value("abbreviation", "");
                a.suffix = j.value("suffixCharacter", "");
                a.type = j.value("attributeType", "");
                a.rootAbility = j.value("rootAbility", "");
                a.ranks = j.value("ranks", 0);
                a.minValue = j.value("minValue", 0);
                a.maxValue = j.value("maxValue", 1000);
                a.levelFactor = j.value("levelFactor", 0.0f);
                a.rootFactor = static_cast<float>(j.value("rootFactorPercentage", 100)) / 100.0f;
                a.usesPrimaryAsRoot = j.value("usesPrimaryAttributeAsRoot", false);
                a.description = j.value("description", "");
                a.countArmor = j.value("countArmorEncumberance", false);
                a.countHelmet = j.value("countHelmetEncumberance", false);
                a.countGlove = j.value("countGloveEncumberance", false);
                a.countShoe = j.value("countShoeEncumberance", false);
                a.countOutfit = j.value("countOutfitReaction", false);
                if (std::find(attributeOrder_.begin(), attributeOrder_.end(), a.id) == attributeOrder_.end()) attributeOrder_.push_back(a.id);
                attributes_.emplace(a.id, std::move(a));
            }
        }
    }
    loadCharacterFeatures(assets);

    Json stores = assets.readJson("data/data/storeData.json");
    if (stores.is_array()) {
        for (const Json& j : stores) {
            StoreDef s;
            s.id = j.value("id", "");
            s.title = j.value("title", "");
            s.itemTypes = stringList(j, "itemTypes");
            s.loadouts = stringList(j, "loadouts");
            s.restockTrigger = j.value("restockTrigger", "");
            s.mountTrigger = j.value("mountTrigger", "");
            s.minRarity = j.value("minRarity", 0);
            s.maxRarity = j.value("maxRarity", 3);
            s.minMagic = j.value("minMagic", 0);
            s.maxMagic = j.value("maxMagic", 0);
            s.restockRate = j.value("restockRate", 0);
            s.slotsPerType = j.value("slotsPerType", 5);
            s.startingGold = j.value("startingGold", 1000);
            s.valueMultiplier = j.value("valueMultiplier", 1.0f);
            s.buyMultiplier = j.value("buyMultiplier", 0.0f);
            s.fence = j.value("fence", false);
            s.fullStock = j.value("fullStock", false);
            s.serviceHeal = j.value("serviceHeal", false);
            s.serviceIdentify = j.value("serviceIdentify", false);
            s.serviceRest = j.value("serviceRest", false);
            s.serviceRepair = j.value("serviceRepair", false);
            s.serviceCarouse = j.value("serviceCarouse", false);
            if (!s.id.empty()) stores_[s.id] = std::move(s);
        }
    }

    Json variables = assets.readJson("data/data/variableContainer.json");
    if (variables.is_array()) {
        for (const Json& j : variables) variables_.emplace_back(j.value("id", ""), j.value("description", ""));
    }

    Json maps = assets.readJson("data/data/mapMetaData.json");
    if (!maps.is_array()) return false;
    for (const Json& j : maps) {
        MapMeta m;
        m.id = j.value("id", "");
        m.title = j.value("title", "");
        m.description = j.value("description", "");
        m.imagePath = j.value("imagePath", "");
        m.musicPath = j.value("musicPath", "");
        m.mapAboveId = j.value("mapAboveId", "");
        m.mapBelowId = j.value("mapBelowId", "");
        m.containerMapId = j.value("containerMapId", "");
        m.northEdgeMapId = j.value("northernEdgeMapId", "");
        m.eastEdgeMapId = j.value("easternEdgeMapId", "");
        m.southEdgeMapId = j.value("southernEdgeMapId", "");
        m.westEdgeMapId = j.value("westernEdgeMapId", "");
        m.enterTrigger = j.value("enterTrigger", "");
        m.firstTimeEnterTrigger = j.value("firstTimeEnterTrigger", "");
        m.leaveTrigger = j.value("leaveTrigger", "");
        m.firstTimeLeaveTrigger = j.value("firstTimeLeaveTrigger", "");
        m.startX = j.value("startX", 0);
        m.startY = j.value("startY", 0);
        m.maxLightLevel = j.value("maxLightLevel", 1.0f);
        m.dayNightCycleLight = j.value("dayNightCycleLight", true);
        m.fogRegrows = j.value("fogRegrows", false);
        m.drawAsCube = j.value("drawAsCube", true);
        m.overland = j.value("overland", false);
        m.whiteGround = j.value("whiteGround", false);
        m.deleteAllOnLeave = j.value("deleteAllOnLeave", false);
        m.enterPrompt = j.value("enterPrompt", false);
        m.canRestHere = j.value("canRestHere", true);
        m.canRestInBedHere = j.value("canRestInBedHere", true);
        m.canFightHere = j.value("canFightHere", true);
        m.dynamicEnc = j.value("dynamicEnc", true);
        m.combatMusicPath = j.value("combatMusicPath", "");
        maps_[m.id] = std::move(m);
    }

    Json fonts = assets.readJson("data/uiContainer/fontData.json");
    if (!fonts.is_array()) return false;
    for (const Json& j : fonts) {
        Font f;
        f.modelPath = j.value("modelPath", "");
        f.letterSpacing = j.value("letterSpacing", 1);
        f.wordSpacing = j.value("wordSpacing", 3);
        f.wordHeight = j.value("wordHeight", 7);
        fonts_[j.value("id", "")] = std::move(f);
    }
    fallbackFont_.modelPath = "TinyFontYellow";

    if (!loadCharacterData(assets)) return false;
    loadStoryData(assets);
    if (!loadItemData(assets)) {
        logError("Faltan los objetos (data/itemContainer, data/loadoutContainers)");
        return false;
    }

    logInfo("Datos cargados: juego %s, %u tiles, %u props, %u mapas, %u fuentes", gameVersion_.c_str(),
            static_cast<unsigned>(terrain_.size()), static_cast<unsigned>(props_.size()),
            static_cast<unsigned>(maps_.size()), static_cast<unsigned>(fonts_.size()));
    return true;
}

namespace {

// SKALDProjectData.Objects.BaseEvent: lo común de sucesos y encuentros.
EventDef parseEvent(const Json& j) {
    EventDef e;
    e.id = j.value("id", "");
    e.title = j.value("title", "");
    e.description = j.value("description", "");
    e.imagePath = j.value("imagePath", "");
    e.condition = j.value("condition", "");
    e.trigger = j.value("trigger", "");
    e.active = j.value("active", false);
    e.essential = j.value("essential", false);
    e.repeatable = j.value("repeatable", false);
    e.seaEvent = j.value("seaEvent", false);
    e.overlandEvent = j.value("overlandEvent", false);
    e.trashMob = j.value("trashMob", false);
    e.weight = j.value("weight", 10);
    e.priority = j.value("priority", 100);
    e.minLevel = j.value("minLevel", 1);
    e.maxLevel = j.value("maxLevel", 100);
    e.requiredCharacters = stringList(j, "requiredCharacters");
    e.requiredMaps = stringList(j, "requiredMaps");
    e.requiredTiles = stringList(j, "requiredTiles");
    return e;
}

std::vector<std::string> stringList(const Json& j, const char* key) {
    std::vector<std::string> out;
    if (j.contains(key) && j[key].is_array()) {
        for (const Json& v : j[key]) out.push_back(v.get<std::string>());
    }
    return out;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool parseHex(const std::string& hex, Color32& out) {
    if (hex.size() < 6) return false;
    unsigned value = 0;
    for (size_t i = 0; i < 6; ++i) {
        const char c = hex[i];
        value <<= 4;
        if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
        else return false;
    }
    out = Color32{static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value), 255};
    return true;
}

}  // namespace

bool GameData::loadCharacterData(Assets& assets) {
    // Animaciones.
    Json anims = assets.readJson("data/animationContainer/animations.json");
    if (!anims.is_array()) return false;
    for (const Json& j : anims) {
        AnimationDef a;
        a.frames.clear();
        const std::string frames = j.value("frames", "");
        size_t start = 0;
        while (start <= frames.size()) {  // "50&51&52&53" (TextParser.getArray separa con '&')
            const size_t end = frames.find('&', start);
            const std::string part = frames.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (!part.empty() && (std::isdigit(static_cast<unsigned char>(part[0])) || part[0] == '-')) {
                a.frames.push_back(std::atoi(part.c_str()));
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
        if (a.frames.empty()) a.frames.push_back(0);
        a.fps = j.value("FPS", 6.0f);
        a.nonLinear = j.value("nonLinear", false);
        a.looping = j.value("looping", true);
        a.randomStartingFrame = j.value("randomStartingFrame", false);
        a.randomFrameLength = j.value("randomFrameLength", false);
        a.exitTarget = j.value("exitTarget", "");
        animations_[j.value("id", "")] = std::move(a);
    }
    for (auto& [id, prop] : props_) {  // los props se leen antes que las animaciones
        if (!prop.animationStripId.empty()) prop.animationStrip = animation(prop.animationStripId);
    }

    // Colores (C64Color.loadColors lee estos datos). Las listas de piel/pelo/ropa/letra salen de sus indicadores,
    // en el orden fijo de C64Color.loadColors (no en el de los datos); las de letra empiezan con "" (transparente).
    Json colors = assets.readJson("data/uiContainer/colorData.json");
    if (!colors.is_array()) return false;
    std::unordered_map<std::string, const Json*> colorFlags;
    for (const Json& j : colors) {
        ColorDef c;
        parseHex(j.value("hexCode", "000000"), c.color);
        c.shade = j.value("shade", "");
        const std::string id = j.value("id", "");
        colorFlags[id] = &j;
        colors_[upper(id)] = std::move(c);
    }
    colorLists_["font"].push_back("");
    colorLists_["fontShadow"].push_back("");
    static const char* const kC64Order[] = {"COL_Black", "COL_White",      "COL_GrayDark",  "COL_Gray",   "COL_GrayLight", "COL_Red",
                                            "COL_RedLight", "COL_Brown",   "COL_BrownLight", "COL_Yellow", "COL_Green",
                                            "COL_GreenLight", "COL_Cyan",  "COL_Blue",       "COL_BlueLight", "COL_Violet"};
    for (const char* id : kC64Order) {
        auto it = colorFlags.find(id);
        if (it == colorFlags.end()) continue;
        const Json& j = *it->second;
        if (j.value("skin", false)) colorLists_["skin"].push_back(id);
        if (j.value("skin", false) || j.value("skinNotPC", false)) colorLists_["skinAll"].push_back(id);
        if (j.value("hair", false)) colorLists_["hair"].push_back(id);
        if (j.value("clothing", false)) colorLists_["clothing"].push_back(id);
        if (j.value("font", false)) colorLists_["font"].push_back(id);
        if (j.value("fontShadow", false)) colorLists_["fontShadow"].push_back(id);
    }

    Json apps = assets.readJson("data/data/apperanceData.json");
    if (!apps.is_array()) return false;
    for (const Json& j : apps) {
        AppearanceDef a;
        a.mainColors = stringList(j, "mainColors");
        a.secColors = stringList(j, "secColors");
        a.tertiaryColors = stringList(j, "tertiaryColors");
        a.skinColors = stringList(j, "skinColors");
        a.hairColors = stringList(j, "hairColors");
        a.hairStyles = stringList(j, "hairStyles");
        a.beardStyles = stringList(j, "beardStyles");
        a.femaleHairStyles = stringList(j, "femaleHairStyles");
        a.idleAnim = j.value("idleAnim", "");
        a.femaleIdleAnim = j.value("femaleIdleAnim", "");
        a.portraitPath = j.value("portraitPath", "");
        a.femalePortraitPath = j.value("femalePortraitPath", "");
        appearances_[j.value("id", "")] = std::move(a);
    }

    for (const char* list : {"hairData", "beardData"}) {
        Json styles = assets.readJson(std::string("data/apperanceElementContainers/") + list + ".json");
        if (!styles.is_array()) return false;
        const bool hair = std::string(list) == "hairData";
        auto& target = hair ? hairModels_ : beardModels_;
        for (const Json& j : styles) {
            target[j.value("id", "")] = j.value("modelPath", "");
            if (j.value("playerSelectable", false)) {
                (hair ? playerHair_ : playerBeards_).push_back({j.value("id", ""), j.value("title", ""), j.value("deluxeEdition", false)});
            }
        }
    }

    for (const char* list : {"uniqueHumanoids", "commonHumanoids", "animals", "monsters"}) {
        Json chars = assets.readJson(std::string("data/characterContainer/") + list + ".json");
        if (!chars.is_array()) return false;
        for (const Json& j : chars) {
            CharacterDef c;
            c.id = j.value("id", "");
            c.title = j.value("title", "");
            c.male = j.value("isMale", true);
            c.paperDoll = j.value("paperDoll", false);
            c.drawClothing = j.value("drawClothing", true);
            c.paletteSwap = j.value("paletteSwap", false);
            c.modelXOffset = j.value("modelXOffset", 0);
            c.modelYOffset = j.value("modelYOffset", 0);
            c.appearancePacks = stringList(j, "apperancePackList");
            c.loadouts = stringList(j, "loadoutList");
            c.description = j.value("description", "");
            c.level = j.value("level", 1);
            c.strength = j.value("strength", 0);
            c.agility = j.value("agility", 0);
            c.fortitude = j.value("fortitude", 0);
            c.intellect = j.value("intellect", 0);
            c.presence = j.value("presence", 0);
            c.combatMoves = j.value("combatMoves", 0);
            c.race = j.value("race", "");
            c.classKit = j.value("classKit", "");
            c.background = j.value("background", "");
            c.factions = stringList(j, "factionList");
            c.feats = stringList(j, "featsList");
            c.abilities = stringList(j, "abilityList");
            c.spells = stringList(j, "spellsList");
            c.recruitable = j.value("recruitable", false);
            c.unarmedDamageType = stringList(j, "unarmedDamageType");
            c.unique = j.value("unique", false);
            c.persistent = j.value("persistent", false);
            c.modelPath = j.value("modelPath", "");
            c.imagePath = j.value("imagePath", "");
            c.tileWidth = j.value("tileWidth", 1);
            c.tileHeight = j.value("tileHeight", 1);
            c.levelOffset = j.value("levelOffset", 0);
            c.maxLevel = j.value("maxLevel", 1);
            c.baseReaction = j.value("baseReaction", 50);
            c.relationshipRank = j.value("relationshipRank", 1);
            c.hostile = j.value("hostile", false);
            c.busy = j.value("busy", false);
            c.interactable = j.value("interactable", false);
            c.mercenary = j.value("mercenary", false);
            c.fireable = j.value("fireable", true);
            c.alert = j.value("alert", false);
            c.afraid = j.value("afraid", false);
            c.asleep = j.value("asleep", false);
            c.deserts = j.value("deserts", true);
            c.willTrade = j.value("willTrade", false);
            c.canAttack = j.value("canAttack", true);
            c.deluxeEdition = j.value("deluxeEdition", false);
            c.mercenaryPriceModifier = j.value("mercenaryPriceModifier", 1.0f);
            c.loadoutLootList = stringList(j, "loadoutLootList");
            c.moveMode = j.value("moveMode", "");
            c.store = j.value("store", "");
            c.becomeFriendlyTrigger = j.value("becomeFriendlyTrigger", "");
            c.becomeUnfriendlyTrigger = j.value("becomeUnfriendlyTrigger", "");
            c.deathTrigger = j.value("deathTrigger", "");
            c.deathSound = j.value("deathSound", "");
            c.attackSound = j.value("attackSound", "");
            c.alertTrigger = j.value("alertTrigger", "");
            c.clearAlertTrigger = j.value("clearAlertTrigger", "");
            c.spottedTrigger = j.value("spottedTrigger", "");
            c.victoryTrigger = j.value("victoryTrigger", "");
            c.talkTrigger = j.value("talkTrigger", "");
            c.firstTimeTalkTrigger = j.value("firstTimeTalkTrigger", "");
            c.isHitTrigger = j.value("isHitTrigger", "");
            c.halfLifeTrigger = j.value("halfLifeTrigger", "");
            c.partyTalkTrigger = j.value("partyTalkTrigger", "");
            c.contactTrigger = j.value("contactTrigger", "");
            c.approachTrigger = j.value("approachTrigger", "");
            c.firstTimeContactTrigger = j.value("firstTimeContactTrigger", "");
            characters_[c.id] = std::move(c);
        }
    }

    // Tablas extraídas del código del juego (opcionales: si faltan, el grupo se dibuja con un sprite sencillo).
    std::string text;
    if (assets.readFile("data/codigo/desplazamientos_modelo.json", text)) {
        Json offsets = Json::parse(text, nullptr, false);
        if (!offsets.is_discarded()) {
            auto load = [&](const char* key, OffsetTable& table) {
                if (!offsets.contains(key)) return;
                for (auto it = offsets[key].begin(); it != offsets[key].end(); ++it) {
                    const Json& v = it.value();
                    FrameOffset o;
                    o.x = v[0].get<int>();
                    o.y = v[1].get<int>();
                    o.frame = v[2].get<int>();
                    o.rotateLeft = v[3].get<int>() != 0;
                    o.flipped = v[4].get<int>() != 0;
                    table[std::atoi(it.key().c_str())] = o;
                }
            };
            load("torso", modelOffsets_.torso);
            load("cloak", modelOffsets_.cloak);
            load("arms", modelOffsets_.arms);
            load("legs", modelOffsets_.legs);
            load("head", modelOffsets_.head);
            load("shield", modelOffsets_.shield);
            load("light", modelOffsets_.light);
            load("weapon", modelOffsets_.weapon);
            load("swoosh", modelOffsets_.swoosh);
            load("banner", modelOffsets_.banner);
            load("global", modelOffsets_.global);
            modelOffsets_.loaded = !modelOffsets_.legs.empty();
        }
    }
    if (assets.readFile("data/codigo/colores_marcador.json", text)) {
        Json markers = Json::parse(text, nullptr, false);
        if (markers.is_object()) {
            for (auto it = markers.begin(); it != markers.end(); ++it) {
                Color32 c;
                if (parseHex(it.value().get<std::string>(), c)) markerColors_[it.key()] = c;
            }
        }
    }
    if (!modelOffsets_.loaded || markerColors_.empty()) {
        logInfo("Aviso: faltan data/codigo/* (vuelve a ejecutar el conversor): el grupo se dibujará con un sprite sencillo");
    }
    return true;
}

const AnimationDef* GameData::animation(const std::string& id) const {
    auto it = animations_.find(id);
    return it == animations_.end() ? nullptr : &it->second;
}

const ColorDef* GameData::color(const std::string& id) const {
    auto it = colors_.find(upper(id));
    return it == colors_.end() ? nullptr : &it->second;
}

const AppearanceDef* GameData::appearance(const std::string& id) const {
    auto it = appearances_.find(id);
    return it == appearances_.end() ? nullptr : &it->second;
}

const CharacterDef* GameData::character(const std::string& id) const {
    auto it = characters_.find(id);
    return it == characters_.end() ? nullptr : &it->second;
}

const ItemDef* GameData::item(const std::string& id) const {
    auto it = items_.find(id);
    return it == items_.end() ? nullptr : &it->second;
}

const EnchantmentDef* GameData::enchantment(const std::string& id) const {
    auto it = enchantments_.find(id);
    return it == enchantments_.end() ? nullptr : &it->second;
}

const LoadoutDef* GameData::loadout(const std::string& id) const {
    auto it = loadouts_.find(id);
    return it == loadouts_.end() ? nullptr : &it->second;
}

std::vector<std::string> GameData::searchItems(const std::string& type, int minRarity, int maxRarity, int minMagic,
                                               int maxMagic) const {
    // GameData.searchForItems + selectItemsFromList. Los tomos (vacíos en los datos del juego) no se buscan.
    std::string upper = type;
    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    static const std::pair<const char*, const char*> kLists[] = {
        {"MELEEWEAPON", "meleeWeapons"}, {"RANGEDWEAPON", "rangedWeapons"}, {"AMMO", "ammoContainer"},
        {"ACCESSORY", "accessories"},    {"ARMOR", "armor"},                {"ADVENTURING", "adventuringItems"},
        {"LIGHT", "adventuringItems"},   {"CLOTHING", "clothing"},          {"SHIELD", "shields"},
        {"CONSUMABLE", "consumeables"},  {"MISC", "miscItems"},             {"REAGENT", "reagents"},
        {"TRINKET", "trinkets"},         {"GEMS", "gems"},                  {"FOOD", "foods"},
        {"BOOK", "books"},               {"RECIPE", "recipes"},             {"KEY", "keys"},
        {"JEWELRY", "jewelry"},          {"TOMES", "tomes"}};
    std::vector<std::string> result;
    for (const auto& [name, list] : kLists) {
        if (upper != name) continue;
        auto it = itemLists_.find(list);
        if (it == itemLists_.end()) break;
        for (const std::string& id : it->second) {
            const ItemDef& d = items_.at(id);
            int rarity = d.rarity, magic = d.magicLevel;
            if (const ItemDef* parent = item(d.parent)) {
                rarity += parent->rarity;
                magic += parent->magicLevel;
            }
            if (const EnchantmentDef* e = enchantment(d.enchantment)) magic += e->magicLevel;
            if (rarity < 1) rarity = 1;
            const bool okRarity = rarity >= minRarity && rarity <= maxRarity && !d.questItem && !d.unique;
            const bool okMagic = magic >= minMagic && magic <= maxMagic && !d.questItem && !d.unique;
            if (okRarity && okMagic && std::find(result.begin(), result.end(), id) == result.end()) result.push_back(id);
        }
        break;
    }
    return result;
}

bool GameData::loadItemData(Assets& assets) {
    // data/itemContainer: cada lista da el tipo de objeto (GameData.instantiateItem).
    static const std::pair<const char*, ItemType> kLists[] = {
        {"meleeWeapons", ItemType::MeleeWeapon}, {"rangedWeapons", ItemType::RangedWeapon},
        {"ammoContainer", ItemType::Ammo},       {"armor", ItemType::Armor},
        {"accessories", ItemType::Headwear},     {"shields", ItemType::Shield},
        {"trinkets", ItemType::Trinket},         {"gems", ItemType::Trinket},
        {"reagents", ItemType::Reagent},         {"clothing", ItemType::Clothing},
        {"adventuringItems", ItemType::Adventuring}, {"foods", ItemType::Food},
        {"consumeables", ItemType::Consumable},  {"tomes", ItemType::Tome},
        {"recipes", ItemType::Misc},             {"books", ItemType::Book},
        {"keys", ItemType::Key},                 {"jewelry", ItemType::Jewelry},
        {"miscItems", ItemType::Misc},           {"idleItems", ItemType::Idle}};
    for (const auto& [list, type] : kLists) {
        Json items = assets.readJson(std::string("data/itemContainer/") + list + ".json");
        if (!items.is_array()) return false;
        auto& order = itemLists_[list];
        for (const Json& j : items) {
            ItemDef d;
            d.list = list;
            d.type = type;
            d.id = j.value("id", "");
            d.title = j.value("title", "");
            d.description = j.value("description", "");
            d.imagePath = j.value("imagePath", "");
            d.modelPath = j.value("modelPath", "");
            d.parent = j.value("parent", "");
            d.enchantment = j.value("enchantment", "");
            d.stackable = j.value("stackable", false);
            d.unique = j.value("unique", false);
            d.sellable = j.value("sellable", true);
            d.questItem = j.value("questItem", false);
            d.stolen = j.value("stolen", false);
            d.lootable = j.value("lootable", true);
            d.value = j.value("value", 0);
            d.storeStack = j.value("storeStack", 1);
            d.rarity = j.value("rarity", 1);
            d.powerLevel = j.value("powerLevel", 1);
            d.magicLevel = j.value("magicLevel", 0);
            d.weight = j.value("weight", 0.0f);
            d.use = j.value("use", "");
            d.useVerb = j.value("useVerb", "");
            d.primaryColor = j.value("primaryColor", "");
            d.secondaryColor = j.value("secondaryColor", "");
            d.conferredAbilities = stringList(j, "conferredAbilities");
            d.conferredConditions = stringList(j, "conferredConditions");
            d.conferredSpells = stringList(j, "conferredSpells");
            d.hitTrigger = j.value("hitTrigger", "");
            d.hitEffect = stringList(j, "hitEffect");
            d.useEffect = stringList(j, "useEffect");
            d.spellLearned = j.value("spellLearned", "");
            d.weaponType = j.value("weaponType", "");
            d.weightCategory = j.value("weightCategory", "");
            d.attackAnimation = j.value("attackAnimation", "");
            d.aimAnimation = j.value("aimAnimation", "");
            d.idleAnimation = j.value("idleAnimation", "");
            d.ammo = j.value("ammo", "");
            d.ammoType = j.value("ammoType", "");
            d.twoHanded = j.value("twoHanded", false);
            d.useInMelee = j.value("useInMelee", false);
            d.recoverable = j.value("recoverable", false);
            d.minDamage = j.value("minDamage", 0);
            d.maxDamage = j.value("maxDamage", 0);
            d.hitBonus = j.value("hitBonus", 0);
            d.range = j.value("range", 0);
            d.crit = j.value("crit", 0.0f);
            d.damageType = stringList(j, "damageType");
            d.slot = j.value("slot", "");
            d.torsoModel = j.value("torsoModel", "");
            d.armsModel = j.value("armsModel", "");
            d.legsModel = j.value("legsModel", "");
            d.headModel = j.value("headModel", "");
            d.cloakModel = j.value("cloakModel", "");
            d.equipTrigger = j.value("equipTrigger", "");
            d.firstEquipTrigger = j.value("firstEquipTrigger", "");
            d.soak = j.value("soak", 0);
            d.encumberance = j.value("encumberance", 0);
            d.reactionBonus = j.value("reactionBonus", 0);
            d.backstrapXOffset = j.value("backstrapXOffset", 0);
            d.backstrapYOffset = j.value("backstrapYOffset", 0);
            d.hideHair = j.value("hideHair", false);
            d.hideBeard = j.value("hideBeard", false);
            d.hidesArmor = j.value("hidesArmor", false);
            d.slotJewelry = j.value("slotJewelry", "");
            d.idleItemAnimation = j.value("idleItemAnimation", "");
            d.content = j.value("content", "");
            d.light = j.value("light", 0);
            d.foodValue = j.value("foodValue", 0);
            // Accesorios: cabeza, pies o manos (otro "slot" no crea nada); joyas: anillo o collar; luces.
            if (d.list == "accessories") {
                if (d.slot == "Head") d.type = ItemType::Headwear;
                else if (d.slot == "Feet") d.type = ItemType::Footwear;
                else if (d.slot == "Hands") d.type = ItemType::Glove;
                else d.valid = false;
            } else if (d.list == "jewelry") {
                if (d.slotJewelry == "Finger") d.type = ItemType::Ring;
                else if (d.slotJewelry == "Neck") d.type = ItemType::Necklace;
            } else if (d.list == "adventuringItems" && d.light > 0) {
                d.type = ItemType::Light;
            }
            if (d.id.empty() || items_.count(d.id)) continue;  // getItemRawData se queda con el primero
            order.push_back(d.id);
            items_.emplace(d.id, std::move(d));
        }
    }

    for (const char* list : {"accessoryEnchantmentContainer", "armorEnchantmentContainer", "generalEnchantmentContainer",
                             "jewelryEnchantmentContainer", "shieldEnchantmentContainer", "weaponEnchantmentContainer"}) {
        Json ench = assets.readJson(std::string("data/enchantmentContainers/") + list + ".json");
        if (!ench.is_array()) continue;
        for (const Json& j : ench) {
            EnchantmentDef e;
            e.id = j.value("id", "");
            e.prefix = j.value("prefix", "");
            e.suffix = j.value("suffix", "");
            e.description = j.value("description", "");
            e.primaryColor = j.value("primaryColor", "");
            e.secondaryColor = j.value("secondaryColor", "");
            e.magicLevel = j.value("magicLevel", 0);
            e.basePrice = j.value("basePrice", 0);
            e.valueMultiplier = j.value("valueMultiplier", 1.0f);
            e.minDamage = j.value("minDamage", 0);
            e.maxDamage = j.value("maxDamage", 0);
            e.hitBonus = j.value("hitBonus", 0);
            e.soak = j.value("soak", 0);
            e.encumberance = j.value("encumberance", 0);
            e.crit = j.value("crit", 0.0f);
            e.damageType = stringList(j, "damageType");
            e.conferredAbilities = stringList(j, "conferredAbilities");
            e.conferredConditions = stringList(j, "conferredConditions");
            e.conferredSpells = stringList(j, "conferredSpells");
            e.hitTrigger = j.value("hitTrigger", "");
            e.hitEffect = stringList(j, "hitEffect");
            e.useEffect = stringList(j, "useEffect");
            enchantments_.emplace(e.id, std::move(e));
        }
    }

    for (const char* list : {"characterLoadouts", "containerLoadouts", "storeLoadouts"}) {
        Json loadouts = assets.readJson(std::string("data/loadoutContainers/") + list + ".json");
        if (!loadouts.is_array()) return false;
        for (const Json& j : loadouts) {
            LoadoutDef l;
            l.id = j.value("id", "");
            l.minGold = j.value("minGold", 0);
            l.maxGold = j.value("maxGold", 0);
            if (j.contains("list") && j["list"].is_array()) {
                for (const Json& e : j["list"]) {
                    LoadoutDef::Entry entry;
                    entry.setChance = e.value("setChance", 100);
                    entry.setMin = e.value("setMinNumber", 1);
                    entry.setMax = e.value("setMaxNumber", 1);
                    entry.randomizeSet = e.value("randomizeSetItems", true);
                    entry.setItems = stringList(e, "setItemsList");
                    entry.altSetItems = stringList(e, "altSetItemsList");
                    entry.dynamicChance = e.value("dynamicChance", 100);
                    entry.dynamicMin = e.value("dynamicMinNumber", 1);
                    entry.dynamicMax = e.value("dynamicMaxNumber", 1);
                    entry.randomizeDynamic = e.value("randomizeDynamicItems", true);
                    entry.itemTypes = stringList(e, "itemTypesList");
                    entry.minRarity = e.value("minRarity", 1);
                    entry.maxRarity = e.value("maxRarity", 1);
                    entry.minMagic = e.value("minMagic", 0);
                    entry.maxMagic = e.value("maxMagic", 0);
                    entry.deluxeEdition = e.value("deluxeEdition", false);
                    l.entries.push_back(std::move(entry));
                }
            }
            if (!l.id.empty() && !loadouts_.count(l.id)) loadouts_.emplace(l.id, std::move(l));
        }
    }
    return true;
}

std::string GameData::hairModel(const std::string& id) const {
    auto it = hairModels_.find(id);
    return it == hairModels_.end() ? std::string() : it->second;
}

std::string GameData::beardModel(const std::string& id) const {
    auto it = beardModels_.find(id);
    return it == beardModels_.end() ? std::string() : it->second;
}

const std::vector<std::string>& GameData::colorIds(const char* list) const {
    static const std::vector<std::string> kEmpty;
    auto it = colorLists_.find(list);
    return it == colorLists_.end() ? kEmpty : it->second;
}

bool GameData::markerColor(const std::string& name, Color32& out) const {
    auto it = markerColors_.find(name);
    if (it == markerColors_.end()) return false;
    out = it->second;
    return true;
}

const PropData* GameData::prop(const std::string& id) const {
    auto it = props_.find(id);
    return it == props_.end() ? nullptr : &it->second;
}

const TerrainTile* GameData::terrain(const std::string& id) const {
    auto it = terrain_.find(id);
    return it == terrain_.end() ? nullptr : &it->second;
}

const SceneNodeData* GameData::sceneNode(const std::string& sceneId, const std::string& nodeId) const {
    auto scene = scenes_.find(sceneId);
    if (scene == scenes_.end()) return nullptr;
    auto node = scene->second.find(nodeId);
    return node == scene->second.end() ? nullptr : &node->second;
}

std::string GameData::script(const std::string& id) const {
    auto it = scripts_.find(id);
    return it == scripts_.end() ? "" : it->second;
}

const TutorialData* GameData::tutorial(const std::string& id) const {
    auto it = tutorials_.find(id);
    return it == tutorials_.end() ? nullptr : &it->second;
}

std::string GameData::attributeTitle(const std::string& id) const {
    auto it = attributes_.find(id);
    return it == attributes_.end() ? "" : it->second.title;
}

std::vector<TooltipEntryDef> GameData::tooltipEntries(const std::string& category) const {
    std::vector<TooltipEntryDef> list;
    for (const auto& [id, entries] : tooltipCategories_) {
        if (id.size() != category.size() ||
            !std::equal(id.begin(), id.end(), category.begin(), [](char a, char b) { return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b)); })) {
            continue;
        }
        for (const TooltipEntryDef& e : entries) {
            bool known = false;
            for (const TooltipEntryDef& k : list) known = known || k.id == e.id;
            if (!known) list.push_back(e);
        }
    }
    return list;
}

const std::vector<std::string>& GameData::itemListIds(const std::string& list) const {
    static const std::vector<std::string> empty;
    auto it = itemLists_.find(list);
    return it == itemLists_.end() ? empty : it->second;
}

const AttributeDef* GameData::attribute(const std::string& id) const {
    auto it = attributes_.find(id);
    return it == attributes_.end() ? nullptr : &it->second;
}

const FeatureDef* GameData::classDef(const std::string& id) const {
    auto it = classes_.find(id);
    return it == classes_.end() ? nullptr : &it->second;
}

const FeatureDef* GameData::raceDef(const std::string& id) const {
    auto it = races_.find(id);
    return it == races_.end() ? nullptr : &it->second;
}

const FeatureDef* GameData::backgroundDef(const std::string& id) const {
    auto it = backgrounds_.find(id);
    return it == backgrounds_.end() ? nullptr : &it->second;
}

const FeatDef* GameData::feat(const std::string& id) const {
    auto it = feats_.find(id);
    return it == feats_.end() ? nullptr : &it->second;
}

const AbilityDef* GameData::ability(const std::string& id) const {
    auto it = abilities_.find(id);
    return it == abilities_.end() ? nullptr : &it->second;
}

const EffectDef* GameData::effect(const std::string& id) const {
    auto it = effects_.find(id);
    return it == effects_.end() ? nullptr : &it->second;
}

std::string GameData::factionName(const std::string& id) const {
    auto it = factionNames_.find(id);
    return it == factionNames_.end() ? id : it->second;
}

const StoreDef* GameData::store(const std::string& id) const {
    auto it = stores_.find(id);
    return it == stores_.end() ? nullptr : &it->second;
}

const FactionDef* GameData::faction(const std::string& id) const {
    for (const FactionDef& f : factions_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

const ConditionDef* GameData::condition(const std::string& id) const {
    auto it = conditions_.find(id);
    return it == conditions_.end() ? nullptr : &it->second;
}

std::string GameData::conditionName(const std::string& id) const {
    auto it = conditionNames_.find(id);
    return it == conditionNames_.end() ? id : it->second;
}

std::vector<const AbilityDef*> GameData::allSpells() const {
    std::vector<const AbilityDef*> list;
    for (const std::string& id : spellOrder_) {
        if (const AbilityDef* spell = ability(id)) list.push_back(spell);
    }
    return list;
}

std::vector<const AbilityDef*> GameData::spellsOfSchool(const std::string& schoolId) const {
    std::vector<const AbilityDef*> list;
    for (const std::string& id : spellOrder_) {
        const AbilityDef* spell = ability(id);
        if (spell && std::find(spell->school.begin(), spell->school.end(), schoolId) != spell->school.end()) list.push_back(spell);
    }
    return list;
}

std::string GameData::portraitModel(const std::string& portraitId) const {
    auto it = portraits_.find(portraitId);
    return it == portraits_.end() ? "" : it->second;
}

bool GameData::loadCharacterFeatures(Assets& assets) {
    // Razas, clases (de jugador, de PNJ y arquetipos) y trasfondos: SKALDProjectData.CharacterFeature.
    auto loadFeatures = [&](const char* path, std::unordered_map<std::string, FeatureDef>& target,
                            std::vector<std::string>* order = nullptr) {
        Json list = assets.readJson(path);
        if (!list.is_array()) return;
        for (const Json& j : list) {
            FeatureDef f;
            f.id = j.value("id", "");
            if (order) order->push_back(f.id);
            f.title = j.value("title", "");
            f.description = j.value("description", "");
            f.feats = stringList(j, "featsList");
            f.abilities = stringList(j, "abilityList");
            f.spells = stringList(j, "spellsList");
            f.loadouts = stringList(j, "loadoutList");
            f.appearancePacks = stringList(j, "apperancePackList");
            f.bonusDP = j.value("bonusDP", 0);
            f.hidden = j.value("hidden", false);
            f.selectable = j.value("selectable", true);
            f.deluxe = j.value("deluxeEdition", false);
            f.archetype = j.value("archetype", "");
            f.mainAttribute = j.value("mainAttribute", "");
            f.playerLoadout = stringList(j, "playerLoadout");
            f.levelUpHP = j.value("levelUpHP", 0);
            f.levelUpSP = j.value("levelUpSP", 0);
            f.startingWounds = j.value("startingWounds", 0);
            f.deathSound = j.value("deathSound", "");
            f.allowedArmors = stringList(j, "allowedArmors");
            f.allowedWeaponWeights = stringList(j, "allowedWeaponWeights");
            f.allowedWeaponTypes = stringList(j, "allowedWeaponTypes");
            target.emplace(f.id, std::move(f));
        }
    };
    loadFeatures("data/classContainers/classContainer.json", classes_, &playerClasses_);
    loadFeatures("data/classContainers/npcClassContainer.json", classes_);
    loadFeatures("data/classContainers/archetypeClassContainer.json", classes_, &archetypeIds_);
    loadFeatures("data/raceContainers/raceContainer.json", races_);
    loadFeatures("data/raceContainers/npcRaceContainer.json", races_);
    loadFeatures("data/backgroundContainers/backgrounContainer.json", backgrounds_, &playerBackgrounds_);  // sic: errata del original
    loadFeatures("data/backgroundContainers/npcBackgroundContainer.json", backgrounds_);

    for (const char* list : {"genericFeatsContainer", "warriorFeatsContainer", "rogueFeatsContainer", "clericFeatsContainer",
                             "magosFeatsContainer", "wandererFeatsContainer", "NPCFeats", "backgroundFeatsContainer",
                             "raceFeatsContainer"}) {
        Json feats = assets.readJson(std::string("data/featContainers/") + list + ".json");
        if (!feats.is_array()) continue;
        for (const Json& j : feats) {
            FeatDef f;
            f.id = j.value("id", "");
            f.title = j.value("title", "");
            f.description = j.value("description", "");
            f.imagePath = j.value("imagePath", "");
            f.prereqFeat = j.value("prereqFeat", "");
            f.type = j.value("type", "");
            f.prereqLevel = j.value("prereqLevel", 0);
            f.startingRank = j.value("startingRank", 0);
            f.tier = j.value("tier", 0);
            f.recommended = j.value("recommended", false);
            if (j.contains("list")) {
                for (const Json& t : j["list"]) {
                    FeatTierDef tier;
                    tier.rank = t.value("rank", 0);
                    tier.abilities = stringList(t, "abilities");
                    tier.spells = stringList(t, "spells");
                    tier.spellSchool = t.value("spellSchool", "");
                    tier.spellsAdded = t.value("spellsAdded", 0);
                    f.tiers.push_back(std::move(tier));
                }
            }
            feats_.emplace(f.id, std::move(f));
        }
    }

    const std::pair<const char*, AbilityKind> abilityFiles[] = {
        {"additionAbilityContainer", AbilityKind::Passive},
        {"combatManeuverContainer", AbilityKind::Maneuver},
        {"spellContainer", AbilityKind::Spell},
        {"triggeredAbilityContainer", AbilityKind::Triggered},
    };
    for (const auto& file : abilityFiles) {
        Json list = assets.readJson(std::string("data/abilityContainers/") + file.first + ".json");
        if (!list.is_array()) continue;
        for (const Json& j : list) {
            AbilityDef a;
            a.id = j.value("id", "");
            if (std::find(abilityOrder_.begin(), abilityOrder_.end(), a.id) == abilityOrder_.end()) abilityOrder_.push_back(a.id);
            a.title = j.value("title", "");
            a.description = j.value("description", "");
            a.getTrigger = j.value("getTrigger", "");
            a.kind = file.second;
            a.bonusMagnitude = j.value("bonusMagnitude", 0);
            a.penaltyMagnitude = j.value("penaltyMagnitude", 0);
            a.bonusAttributes = stringList(j, "bonusAttributes");
            a.penaltyAttributes = stringList(j, "penaltyAttributes");
            a.staticConditions = stringList(j, "staticCondition");
            a.imagePath = j.value("imagePath", "");
            a.school = stringList(j, "school");
            a.tier = j.value("tier", 0);
            a.effectPattern = j.value("effectPattern", "");
            a.radius = j.value("radius", 0);
            a.targetMustSee = j.value("targetMustSee", false);
            a.targetMustHear = j.value("targetMustHear", false);
            a.userAttribute = j.value("userAttribute", "");
            a.targetAttribute = j.value("targetAttribute", "");
            a.useTrigger = j.value("useTrigger", "");
            a.successTrigger = j.value("successTrigger", "");
            a.failureTrigger = j.value("failureTrigger", "");
            a.soundEffect = j.value("soundEffect", "");
            a.useAnimation = j.value("useAnimation", "");
            a.userParticleEffect = stringList(j, "userParticleEffect");
            a.tileParticleEffect = stringList(j, "tileParticleEffect");
            a.targetAllies = j.value("targetAllies", false);
            a.targetEnemies = j.value("targetEnemies", false);
            a.isPositiveForTarget = j.value("isPositiveForTarget", false);
            a.useEffect = stringList(j, "useEffect");
            a.successEffect = stringList(j, "successEffect");
            a.failureEffect = stringList(j, "failureEffect");
            a.creatureSummoned = stringList(j, "creatureSummoned");
            a.userMustMove = j.value("userMustMove", false);
            a.userMustSee = j.value("userMustSee", false);
            a.userMustSpeak = j.value("userMustSpeak", false);
            a.armedMelee = j.value("armedMelee", true);
            a.ranged = j.value("ranged", true);
            a.unarmed = j.value("unarmed", true);
            a.requireShield = j.value("requireShield", false);
            a.requireBow = j.value("requireBow", false);
            a.requireSword = j.value("requireSword", false);
            a.requireAxe = j.value("requireAxe", false);
            a.requireClub = j.value("requireClub", false);
            a.requirePolearm = j.value("requirePolearm", false);
            a.requireBlunt = j.value("requireBlunt", false);
            a.requirePiercing = j.value("requirePiercing", false);
            a.requireSlashing = j.value("requireSlashing", false);
            a.requireLight = j.value("requireLight", false);
            a.requireMedium = j.value("requireMedium", false);
            a.requireHeavy = j.value("requireHeavy", false);
            a.requireOutOfMelee = j.value("requireOutOfMelee", false);
            a.useCost = j.value("useCost", 0);
            a.itemUseCost = j.value("itemUseCost", 0);
            a.resourceType = j.value("resourceType", "");
            a.timeCost = j.value("timeCost", "");
            a.requiredItems = stringList(j, "requiredItems");
            a.AIUseable = j.value("AIUseable", false);
            a.AIUseChance = j.value("AIUseChance", 0);
            a.cascadeDCMod = j.value("cascadeDCMod", 0);
            a.useInCombat = j.value("useInCombat", false);
            a.useOutsideCombat = j.value("useOutsideCombat", false);
            a.coolDownCost = j.value("coolDownCost", 0);
            a.toHitBonus = j.value("toHitBonus", 0);
            a.damageBonus = j.value("damageBonus", 0);
            a.attackBased = j.value("attackBased", false);
            a.armorPiercing = j.value("armorPiercing", false);
            a.autoCrit = j.value("autoCrit", false);
            a.addManeuverBonus = j.value("addManeuverBonus", false);
            a.addCombatDamageOnHit = j.value("addCombatDamageOnHit", false);
            a.allowCrit = j.value("allowCrit", false);
            a.allowBackstab = j.value("allowBackstab", false);
            a.triggerChance = j.value("triggerChance", 100);
            static const std::pair<const char*, TriggerEvent> kTriggers[] = {
                {"triggerOnMeleeHit", TriggerEvent::MeleeHit},       {"triggerOnRangedHit", TriggerEvent::RangedHit},
                {"triggerOnUnarmedHit", TriggerEvent::UnarmedHit},   {"triggerOnManeuverHit", TriggerEvent::ManeuverHit},
                {"triggerOnBackstabHit", TriggerEvent::BackstabHit}, {"triggerOnCriticalHit", TriggerEvent::CriticalHit},
                {"triggerOnChargeHit", TriggerEvent::ChargeHit},     {"triggerOnAnyDamage", TriggerEvent::AnyDamage},
                {"triggerOnWoundDamage", TriggerEvent::WoundDamage}, {"triggerOnDead", TriggerEvent::Dead},
                {"triggerOnDefending", TriggerEvent::Defending},     {"triggerOnCombatStart", TriggerEvent::CombatStart},
                {"triggerOnCombatEnd", TriggerEvent::CombatEnd},     {"triggerOnKilledTarget", TriggerEvent::KilledTarget},
                {"triggerOnKilledMarkedTarget", TriggerEvent::KilledMarkedTarget},
                {"triggerOnAllyDead", TriggerEvent::AllyDead},       {"triggerOnMiss", TriggerEvent::Miss},
                {"triggerOnSpellcasting", TriggerEvent::Spellcasting}, {"triggerOnDodge", TriggerEvent::Dodge},
                {"triggerOnDodgeMelee", TriggerEvent::DodgeMelee},   {"triggerOnStartOfTurn", TriggerEvent::StartOfTurn},
            };
            for (const auto& [key, event] : kTriggers) {
                if (j.value(key, false)) a.triggers |= 1u << static_cast<int>(event);
            }
            if (a.kind == AbilityKind::Spell && !abilities_.count(a.id)) spellOrder_.push_back(a.id);
            abilities_.emplace(a.id, std::move(a));
        }
    }

    // Efectos (effectContainers) y nombres de los estados (conditionContainers).
    for (const char* file : {"curseEffectContainer", "damageEffectContainer", "generalEffectContainer", "healingEffectContainer"}) {
        Json list = assets.readJson(std::string("data/effectContainers/") + file + ".json");
        if (!list.is_array()) continue;
        for (const Json& j : list) {
            EffectDef e;
            e.id = j.value("id", "");
            e.title = j.value("title", "");
            e.addedConditions = stringList(j, "addedConditions");
            e.removedConditions = stringList(j, "removedConditions");
            e.removedBaseConditions = stringList(j, "removedBaseConditions");
            e.damageTypes = stringList(j, "damageTypes");
            e.randomizeCondition = j.value("randomizeCondition", false);
            e.addNumericalBonus = j.value("addNumericalBonus", false);
            e.removeAllFirstAidConditions = j.value("removeAllFirstAidConditions", false);
            e.removeAllMagicalConditions = j.value("removeAllMagicalConditions", false);
            e.removeAllRestClearsConditions = j.value("removeAllRestClearsConditions", false);
            e.removeAllPositiveConditions = j.value("removeAllPositiveConditions", false);
            e.removeAllNegativeConditions = j.value("removeAllNegativeConditions", false);
            e.removeAllConditions = j.value("removeAllConditions", false);
            e.userAttribute = j.value("userAttribute", "");
            e.targetAttribute = j.value("targetAttribute", "");
            e.triggerOnTarget = j.value("triggerOnTarget", "");
            e.soundEffects = j.value("soundEffects", "");
            e.targetParticleEffects = stringList(j, "targetParticleEffects");
            e.userParticleEffects = stringList(j, "userParticleEffects");
            e.tileParticleEffects = stringList(j, "tileParticleEffects");
            e.minDamage = j.value("minDamage", 0);
            e.maxDamage = j.value("maxDamage", 0);
            e.minHealing = j.value("minHealing", 0);
            e.maxHealing = j.value("maxHealing", 0);
            e.minAttunement = j.value("minAttunement", 0);
            e.maxAttunement = j.value("maxAttunement", 0);
            e.knockback = j.value("knockback", 0);
            effects_.emplace(e.id, std::move(e));
        }
    }
    std::unordered_map<std::string, std::vector<std::string>> conditionFiles;  // (para el orden del original)
    for (const char* file : {"magicalConditions", "naturalConditions", "tacticalConditions"}) {
        Json list = assets.readJson(std::string("data/conditionContainers/") + file + ".json");
        if (!list.is_array()) continue;
        for (const Json& j : list) conditionFiles[file].push_back(j.value("id", ""));
        for (const Json& j : list) {
            conditionNames_.emplace(j.value("id", ""), j.value("title", ""));
            ConditionDef c;
            c.id = j.value("id", "");
            c.title = j.value("title", "");
            c.description = j.value("description", "");
            c.imagePath = j.value("imagePath", "");
            c.modelPath = j.value("modelPath", "");
            c.baseConditionsCaused = stringList(j, "baseConditionsCaused");
            c.primaryAffectedAttributes = stringList(j, "primaryAffectedAttributes");
            c.secondaryAffectedAttributes = stringList(j, "secondaryAffectedAttributes");
            c.primaryMagnitude = j.value("primaryMagnitude", 0);
            c.secondaryMagnitude = j.value("secondaryMagnitude", 0);
            c.resistanceAttribute = j.value("resistanceAttribute", "");
            c.saveAttribute = j.value("saveAttribute", "");
            c.saveDifficulty = j.value("saveDifficulty", 0);
            c.illuminationDegree = j.value("illuminationDegree", 0.0f);
            c.illuminationRange = j.value("illuminationRange", 0);
            c.illuminationImage = j.value("illuminationImage", "");
            c.isAdvantage = j.value("isAdvantage", false);
            c.isMagical = j.value("isMagical", false);
            c.autoClearAtEndOfCombat = j.value("autoClearAtEndOfCombat", true);
            c.restClears = j.value("restClears", true);
            c.singleTurnEndOfTurn = j.value("singleTurnEndOfTurn", false);
            c.singleTurnStartOfTurn = j.value("singleTurnStartOfTurn", false);
            c.chanceToSaveEachTurn = j.value("chanceToSaveEachTurn", false);
            c.magicClears = j.value("magicClears", false);
            c.abilitiesConferred = stringList(j, "abilitiesConferred");
            c.targetParticleEffects = stringList(j, "targetParticleEffects");
            conditions_.emplace(c.id, std::move(c));
        }
    }
    for (const char* file : {"naturalConditions", "tacticalConditions", "magicalConditions"}) {  // ConditionContainers.getBaseList
        for (const std::string& id : conditionFiles[file]) {
            if (std::find(conditionOrder_.begin(), conditionOrder_.end(), id) == conditionOrder_.end()) conditionOrder_.push_back(id);
        }
    }

    Json difficulties = assets.readJson("data/data/difficultyData.json");
    if (difficulties.is_array()) {
        for (const Json& j : difficulties) {
            DifficultyDef d;
            d.id = j.value("id", "");
            d.title = j.value("title", "");
            d.description = j.value("description", "");
            d.playerAttributeTestRerolls = j.value("playerAttributeTestRerolls", 0);
            d.playerRerolls = j.value("playerRerolls", 0);
            d.enemyRerolls = j.value("enemyRerolls", 0);
            d.playerDamageRerolls = j.value("playerDamageRerolls", 0);
            d.enemyDamageRerolls = j.value("enemyDamageRerolls", 0);
            d.maxMissSmoothing = j.value("maxMissSmoothing", 0);
            d.xpForDowned = j.value("xpForDowned", false);
            d.healFullyAfterCombat = j.value("healFullyAfterCombat", false);
            d.ignoreEncumberance = j.value("ignoreEncumberance", false);
            d.cannotDie = j.value("cannotDie", false);
            d.ignoreFood = j.value("ignoreFood", false);
            d.ignoreTrashMobs = j.value("ignoreTrashMobs", false);
            difficulties_.push_back(std::move(d));
        }
    }

    // Sucesos (eventContainer: listas con sus sucesos).
    Json events = assets.readJson("data/data/eventContainer.json");
    if (events.is_array()) {
        std::vector<const Json*> entries;
        for (const Json& item : events) {
            if (item.is_object() && item.contains("list") && item["list"].is_array()) {
                for (const Json& e : item["list"]) entries.push_back(&e);
            } else if (item.is_object()) {
                entries.push_back(&item);
            }
        }
        for (const Json* p : entries) {
            const Json& j = *p;
            EventDef e = parseEvent(j);
            if (e.id.empty()) continue;
            events_.push_back(std::move(e));
        }
    }
    // Recetas (recipeContainers, en el orden de RecipeContainers.getBaseList; sin repetir ids).
    for (const char* file : {"foodRecipes", "alchemyRecipes", "smithyRecipes", "workbenchRecepies", "miscRecipes"}) {
        Json list = assets.readJson(std::string("data/recipeContainers/") + file + ".json");
        if (!list.is_array()) continue;
        for (const Json& j : list) {
            RecipeDef r;
            r.id = j.value("id", "");
            if (r.id.empty()) continue;
            bool repeated = false;
            for (const RecipeDef& other : recipes_) repeated = repeated || other.id == r.id;
            if (repeated) continue;
            r.title = j.value("title", "");
            r.craftingType = stringList(j, "craftingType");
            r.componentList = stringList(j, "componentList");
            r.multiComponentList = stringList(j, "multiComponentList");
            r.yields = stringList(j, "yields");
            r.multiNumber = j.value("multiNumber", 1);
            r.numberYielded = j.value("numberYielded", 1);
            r.difficulty = j.value("difficulty", 0);
            r.alwaysAvailable = j.value("alwaysAvailable", false);
            recipes_.push_back(std::move(r));
        }
    }
    // Vehículos (vehicleContainer)
    Json vehicles = assets.readJson("data/vehicleContainer/vehicleData.json");
    if (vehicles.is_array()) {
        for (const Json& j : vehicles) {
            VehicleDef v;
            v.id = j.value("id", "");
            if (v.id.empty()) continue;
            v.title = j.value("title", "");
            v.description = j.value("description", "");
            v.modelPath = j.value("modelPath", "");
            v.nestedMap = j.value("nestedMap", "");
            vehicles_[v.id] = std::move(v);
        }
    }
    // Encuentros (encounterContainer): sucesos con lo suyo.
    Json encounters = assets.readJson("data/data/encounterContainer.json");
    if (encounters.is_array()) {
        for (const Json& j : encounters) {
            if (!j.is_object()) continue;
            EncounterDef e;
            e.event = parseEvent(j);
            if (e.event.id.empty()) continue;
            e.stealth = j.value("stealth", false);
            e.flee = j.value("flee", false);
            e.diplomacy = j.value("diplomacy", false);
            e.bribes = j.value("bribes", false);
            e.minFactor = j.value("minFactor", 1.0f);
            e.maxFactor = j.value("maxFactor", 1.0f);
            e.maxCreatureNumber = j.value("maxCreatureNumber", 6);
            e.propChance = j.value("propChance", 100);
            e.enemiesList = stringList(j, "enemiesList");
            e.setEnemiesList = stringList(j, "setEnemiesList");
            e.props = stringList(j, "props");
            e.loadouts = stringList(j, "loadouts");
            e.maps = stringList(j, "maps");
            encounters_.push_back(std::move(e));
        }
    }
    Json factions = assets.readJson("data/data/factionData.json");
    if (factions.is_array()) {
        for (const Json& j : factions) {
            factionNames_.emplace(j.value("id", ""), j.value("title", ""));
            FactionDef f;
            f.id = j.value("id", "");
            f.title = j.value("title", "");
            f.description = j.value("description", "");
            f.willGoHostile = j.value("willGoHostile", true);
            f.willGoFriendly = j.value("willGoFriendly", true);
            f.playerRelation = j.value("playerRelation", 50);
            f.apperancePack = j.value("apperancePack", "");
            f.loadout = j.value("loadout", "");
            f.hostileTrigger = j.value("hostileTrigger", "");
            f.friendlyTrigger = j.value("friendlyTrigger", "");
            factions_.push_back(std::move(f));
        }
    }

    // StringListData: listas de textos para elegir uno al azar (getRandomStringListEntry).
    Json stringLists = assets.readJson("data/data/stringListData.json");
    if (stringLists.is_array()) {
        for (const Json& j : stringLists) {
            std::vector<std::string> entries;
            if (j.contains("list") && j["list"].is_array()) {
                for (const Json& e : j["list"]) entries.push_back(e.value("description", ""));
            }
            stringLists_.emplace(j.value("id", ""), std::move(entries));
        }
    }

    Json portraits = assets.readJson("data/apperanceElementContainers/portraitData.json");
    if (portraits.is_array()) {
        for (const Json& j : portraits) {
            portraits_.emplace(j.value("id", ""), j.value("modelPath", ""));
            if (j.value("playerSelectable", false)) {
                playerPortraits_.push_back({j.value("id", ""), j.value("title", ""), j.value("deluxeEdition", false)});
            }
        }
    }
    return true;
}

const MapMeta* GameData::mapMeta(const std::string& id) const {
    auto it = maps_.find(id);
    return it == maps_.end() ? nullptr : &it->second;
}

std::string GameData::findMapId(const std::string& anyCase) const {
    if (maps_.count(anyCase)) return anyCase;
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string wanted = lower(anyCase);
    for (const auto& entry : maps_) {
        if (lower(entry.first) == wanted) return entry.first;
    }
    return {};
}

const VehicleDef* GameData::vehicle(const std::string& id) const {
    auto it = vehicles_.find(id);
    return it == vehicles_.end() ? nullptr : &it->second;
}

const Font& GameData::font(const std::string& id) const {
    auto it = fonts_.find(id);
    return it == fonts_.end() ? fallbackFont_ : it->second;
}

}  // namespace skald
