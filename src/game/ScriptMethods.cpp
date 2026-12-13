// Métodos que pueden llamar los scripts del juego ({metodo|a;b}). En el original son métodos públicos de
// DataControl llamados por reflexión (y, si no existen ahí, del objeto que lanza el script). Se van
// añadiendo según se portan los sistemas; los que faltan se registran una vez en el log.

#include <cstdlib>
#include <unordered_map>

#include "core/Log.h"
#include "game/Game.h"
#include "game/Audio.h"
#include "game/Props.h"

namespace skald {

namespace {

using Args = std::vector<std::string>;

std::string boolText(bool value) { return value ? "True" : "False"; }  // bool.ToString() de C#

// int.Parse: si el texto no es un número, el original lanza una excepción (se registra y sigue con 0).
int toInt(const std::string& s) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) logError("Script: '%s' no es un número", s.c_str());
    return static_cast<int>(v);
}

// int.Parse dentro de un try: false si no es un número (itemCountGT/LT devuelven entonces false).
bool parseInt(const std::string& s, int& out) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) return false;
    out = static_cast<int>(v);
    return true;
}

}  // namespace

bool Game::callScriptMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs,
                            ScriptCaller* caller, std::string& result) {
    // TextParser.callFunctionFromString: primero DataControl; si no tiene el método, el objeto que llama.
    if (callGameMethod(name, args, hasArgs, result)) return true;
    if (caller && caller->prop && callPropMethod(*caller->prop, name, result)) return true;
    if (caller && caller->character && callCharacterMethod(*caller->character, name, args, result)) return true;
    pending("método de script '" + name + "'");
    result.clear();
    return false;
}

bool Game::callGameMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs,
                          std::string& result) {
    struct Method {
        size_t argc;
        std::string (*fn)(Game&, const Args&);
    };
    // Las lambdas están dentro de un método de Game: pueden usar sus miembros privados.
    static const std::unordered_map<std::string, Method> kMethods = {
        // --- Mensajes ---
        {"addVocalBark", {1, [](Game& g, const Args& a) { g.addVocalBark(a[0]); return a[0]; }}},
        {"addPositiveBark", {1, [](Game& g, const Args& a) { g.addPositiveBark(a[0]); return a[0]; }}},
        {"setDescription", {1, [](Game& g, const Args& a) { g.setDescription(a[0]); return std::string(); }}},
        {"appendDesc", {1, [](Game& g, const Args& a) { g.appendDescription(a[0]); return std::string(); }}},
        // --- Personajes y grupo ---
        {"getName", {0, [](Game& g, const Args&) {
             Character* main = g.party_.mainCharacter();
             return main ? main->name() : std::string();
         }}},
        {"isCharacterMale", {0, [](Game& g, const Args&) { return boolText(g.party_.current()->isMale()); }}},
        {"lordLady", {0, [](Game& g, const Args&) { return std::string(g.party_.current()->isMale() ? "Lord" : "Lady"); }}},
        {"isCharacterAvailable", {1, [](Game& g, const Args& a) {
             if (g.party_.contains(a[0])) return boolText(true);
             if (a[0].find("CHA_") == std::string::npos) logError("Id de personaje sospechoso: %s", a[0].c_str());
             return boolText(false);
         }}},
        {"isCharacterAvailableOrOnSideBench",
         {1, [](Game& g, const Args& a) { return boolText(g.party_.contains(a[0]) || g.isOnSideBench(a[0])); }}},
        {"isCharacterNotAvailableOrOnSideBench",
         {1, [](Game& g, const Args& a) { return boolText(!(g.party_.contains(a[0]) || g.isOnSideBench(a[0]))); }}},
        {"isCharacterOnSideBench", {1, [](Game& g, const Args& a) { return boolText(g.isOnSideBench(a[0])); }}},
        {"isNotAlone", {0, [](Game& g, const Args&) { return boolText(g.party_.members.size() > 1); }}},
        {"recruitDirect", {1, [](Game& g, const Args& a) {
             g.recruit(g.instantiateCharacter(a[0]));
             return std::string();
         }}},
        {"addXp", {1, [](Game& g, const Args& a) {
             for (auto& member : g.party_.members) member->addXp(toInt(a[0]));  // Party.addXp
             return a[0];
         }}},
        {"getLevel", {0, [](Game& g, const Args&) {
             Character* main = g.party_.mainCharacter();
             return std::to_string(main ? main->level() : 1);
         }}},
        {"healFull", {0, [](Game& g, const Args&) {
             g.party_.current()->restoreAllFull();
             g.party_.current()->clearAllConditions();
             return std::string();
         }}},
        {"purgeNPCs", {0, [](Game& g, const Args&) {
             g.purgeNPCs();
             return std::string();
         }}},
        {"resetPlayer", {0, [](Game& g, const Args&) {
             // purgeNPCs + healFull + purgeInventory
             g.purgeNPCs();
             if (Character* pc = g.party_.current()) {
                 pc->restoreAllFull();
                 pc->clearAllConditions();
             }
             if (g.party_.inventory) g.party_.inventory->deleteAllItems();
             return std::string();
         }}},
        {"makeBloody", {0, [](Game& g, const Args&) {
             if (Character* pc = g.party_.current()) pc->makeBloody();
             return std::string();
         }}},
        {"makeBloodyAll", {0, [](Game& g, const Args&) {
             for (Character* m : g.party_.members) m->makeBloody();
             return std::string();
         }}},
        {"mountStore", {1, [](Game& g, const Args& a) { return g.mountStore(a[0]); }}},
        {"mountStoreFromCharacter", {0, [](Game& g, const Args&) {
             g.mountStoreFromCharacter();
             return std::string("Trying to mount store");
         }}},
        {"restockStore", {0, [](Game& g, const Args&) {
             g.restockStore();
             return std::string();
         }}},
        {"clearNegativeConditionsAll", {0, [](Game& g, const Args&) {
             for (Character* m : g.party_.members) m->clearNegativeConditions();
             return std::string("Cleared all negative Conditions.");
         }}},
        {"healFullAll", {0, [](Game& g, const Args&) {
             for (auto& member : g.party_.members) member->restoreAllFull();
             return std::string("Healed full all.");
         }}},
        // --- Efectos de pantalla ---
        // --- Objetos e inventario ---
        {"addItem", {2, [](Game& g, const Args& a) {
             if (a[0].empty() || a[1] == "0" || a[1].empty()) return std::string();
             Character* pc = g.party_.current();
             if (pc && pc->inventory()) pc->inventory()->addItem(a[0], toInt(a[1]));
             g.setDescription("Added some items to inventory!");
             audio::playDefaultInventorySound();
             return a[0];
         }}},
        {"deleteItem", {1, [](Game& g, const Args& a) {
             Character* pc = g.party_.current();
             return pc && pc->inventory() ? pc->inventory()->deleteItem(a[0]) : std::string();
         }}},
        {"deleteCurrentItem", {0, [](Game& g, const Args&) {
             Character* pc = g.party_.current();
             return pc && pc->inventory() ? pc->inventory()->deleteCurrentItem() : std::string();
         }}},
        {"removeItem", {0, [](Game& g, const Args&) {
             Character* pc = g.party_.current();
             if (pc && pc->inventory()) pc->inventory()->removeCurrentItem();
             return std::string();
         }}},
        {"purgeInventory", {0, [](Game& g, const Args&) {
             if (g.party_.inventory) g.party_.inventory->deleteAllItems();
             return std::string();
         }}},
        {"equip", {0, [](Game& g, const Args&) {
             Character* pc = g.party_.current();
             return pc ? pc->equip() : std::string();
         }}},
        {"addSpell", {1, [](Game& g, const Args& a) {
             if (Character* pc = g.party_.current()) pc->addSpell(a[0]);
             return std::string();
         }}},
        {"addAbility", {1, [](Game& g, const Args& a) {
             if (!g.data_.ability(a[0])) return "No Ability found with ID" + a[0];
             if (Character* pc = g.party_.current()) pc->addAbility(a[0]);
             return "Added Ability: " + a[0];
         }}},
        {"addMoney", {1, [](Game& g, const Args& a) {
             if (toInt(a[0]) > 0) audio::playCoinSound();
             if (g.party_.inventory) g.party_.inventory->addMoney(toInt(a[0]));
             return a[0];
         }}},
        {"getMoney", {0, [](Game& g, const Args&) {
             return std::to_string(g.party_.inventory ? g.party_.inventory->money() : 0);
         }}},
        {"isMoneyGT", {1, [](Game& g, const Args& a) {
             int amount = 0;
             parseInt(a[0], amount);  // int.TryParse: 0 si no es un número
             return boolText((g.party_.inventory ? g.party_.inventory->money() : 0) > amount);
         }}},
        {"getItemCount", {1, [](Game& g, const Args& a) {
             return std::to_string(g.party_.inventory ? g.party_.inventory->itemCount(a[0]) : 0);
         }}},
        {"itemCountGT", {2, [](Game& g, const Args& a) {
             int n = 0;
             if (!parseInt(a[1], n)) return boolText(false);
             return boolText((g.party_.inventory ? g.party_.inventory->itemCount(a[0]) : 0) > n);
         }}},
        {"itemCountLT", {2, [](Game& g, const Args& a) {
             int n = 0;
             if (!parseInt(a[1], n)) return boolText(false);
             return boolText((g.party_.inventory ? g.party_.inventory->itemCount(a[0]) : 0) < n);
         }}},
        {"hasItemOfType", {1, [](Game& g, const Args& a) {
             return boolText(g.party_.inventory && g.party_.inventory->hasItemOfType(a[0]));
         }}},
        {"getCurrentWeaponId", {0, [](Game& g, const Args&) {
             const Character* pc = g.party_.current();
             const Item* weapon = pc ? pc->currentWeapon() : nullptr;
             return weapon ? weapon->id() : std::string();
         }}},
        {"isArmed", {0, [](Game& g, const Args&) {
             const Character* pc = g.party_.current();
             return boolText(pc && pc->isArmed());
         }}},
        {"isUnarmed", {0, [](Game& g, const Args&) {
             const Character* pc = g.party_.current();
             return boolText(!(pc && pc->isArmed()));
         }}},
        {"hasWeapon", {0, [](Game& g, const Args&) {
             const Inventory* inv = g.party_.inventory.get();
             return boolText(inv && (inv->hasItemOfType("MeleeWeapon") || inv->hasItemOfType("RangedWeapon")));
         }}},
        {"shakeScreen", {1, [](Game& g, const Args& a) { g.mapView_.setScreenShake(toInt(a[0])); return a[0]; }}},
        {"curtain", {0, [](Game& g, const Args&) { g.mapView_.setCurtain(); return std::string(); }}},
        // --- Tiempo ---
        {"setHour", {1, [](Game& g, const Args& a) { g.calendar_.setHour(toInt(a[0])); return std::string(); }}},
        {"getHour", {0, [](Game& g, const Args&) { return std::to_string(g.calendar_.hour()); }}},
        {"getDay", {0, [](Game& g, const Args&) { return std::to_string(g.calendar_.day()); }}},
        {"getYear", {0, [](Game& g, const Args&) { return std::to_string(g.calendar_.year()); }}},
        {"addMin", {1, [](Game& g, const Args& a) { g.calendar_.addMinutes(toInt(a[0])); return a[0]; }}},
        {"addHours", {1, [](Game& g, const Args& a) { g.calendar_.addHours(toInt(a[0])); return a[0]; }}},
        {"addDays", {1, [](Game& g, const Args& a) {
             const int days = toInt(a[0]);
             g.calendar_.addDays(days);
             return std::to_string(days);
         }}},
        {"addYears", {1, [](Game& g, const Args& a) {
             const int years = toInt(a[0]);
             g.calendar_.addYears(years);
             return std::to_string(years);
         }}},
        {"isItNight", {0, [](Game& g, const Args&) { return boolText(g.calendar_.isNight()); }}},
        {"isItDay", {0, [](Game& g, const Args&) { return boolText(g.calendar_.isDay()); }}},
        {"wait", {0, [](Game& g, const Args&) { g.wait(); return std::string(); }}},
        {"passRound", {0, [](Game& g, const Args&) {
             g.passRound();
             return std::string();
         }}},
        // --- Tiempo atmosférico (solo el estado; los efectos visuales, pendientes) ---
        {"rain", {1, [](Game& g, const Args& a) { g.map_->setRain(toInt(a[0])); return std::string("It begins to rain."); }}},
        {"fog", {1, [](Game& g, const Args& a) { g.map_->setFog(toInt(a[0])); return std::string("Fog rolls in."); }}},
        {"clearFogEffect", {0, [](Game& g, const Args&) { g.map_->clearFog(); return std::string(); }}},
        // (Interno del port: las opciones de la escena de un encuentro, RandomEncounterState.)
        {"encounterOption", {1, [](Game& g, const Args& a) {
             g.encounterOption(toInt(a[0]));
             return std::string();
         }}},
        {"clearRainEffect", {0, [](Game& g, const Args&) { g.map_->clearRain(); return std::string(); }}},
        // --- Variables (GameVariableContainer) ---
        {"addVariable", {2, [](Game& g, const Args& a) { g.variables_[a[0]] = a[1]; return a[1]; }}},
        {"addVariableOnce", {2, [](Game& g, const Args& a) {
             auto it = g.variables_.find(a[0]);
             if (it != g.variables_.end()) return it->second;
             g.variables_[a[0]] = a[1];
             return a[1];
         }}},
        {"getVariable", {1, [](Game& g, const Args& a) { return g.scriptVariable(a[0]); }}},
        {"variableAddition", {2, [](Game& g, const Args& a) {
             g.variables_[a[0]] = std::to_string(toInt(g.scriptVariable(a[0])) + toInt(a[1]));
             return a[1];
         }}},
        // --- Props de la casilla objetivo ---
        {"unlock", {0, [](Game& g, const Args&) {
             MapProp* prop = g.currentProp();
             if (prop && prop->data->lockable) {
                 props::unlock(g, *prop);
                 return std::string("Click");
             }
             return std::string("No Prop");
         }}},
        {"activateCurrentProp", {0, [](Game& g, const Args&) {
             if (MapProp* prop = g.currentProp()) props::activate(g, *prop);
             return std::string();
         }}},
        {"deactivateCurrentProp", {0, [](Game& g, const Args&) {
             if (MapProp* prop = g.currentProp()) props::deactivate(g, *prop);
             return std::string();
         }}},
        // --- Mapas ---
        {"mountMap", {1, [](Game& g, const Args& a) { return g.mountMap(a[0]) ? a[0] : std::string(); }}},
        {"gotoMap", {3, [](Game& g, const Args& a) {
             g.gotoMap(a[0], toInt(a[1]), toInt(a[2]));
             return a[0];
         }}},
        {"isMapId", {1, [](Game& g, const Args& a) { return boolText(g.map_->id() == a[0]); }}},
        {"clearMovePath", {0, [](Game&, const Args&) { return std::string(); }}},  // sin rutas con el ratón
        // --- Escenas y ventanas ---
        {"gotoScene", {2, [](Game& g, const Args& a) { g.gotoScene(a[0], a[1]); return a[1]; }}},
        {"mountScene", {1, [](Game& g, const Args& a) { g.mountScene(a[0]); return a[0]; }}},
        {"clearScene", {0, [](Game& g, const Args&) { g.clearScene(); return std::string(); }}},
        {"clearSceneImage", {0, [](Game& g, const Args&) { g.clearSceneImage(); return std::string(); }}},
        {"mountSimpleScene", {2, [](Game& g, const Args& a) { g.mountSimpleScene(a[0], a[1]); return std::string(); }}},
        {"addPopUpOK", {1, [](Game& g, const Args& a) { g.addPopUpOK(a[0]); return std::string(); }}},
        {"addTutorialPopUp", {1, [](Game& g, const Args& a) { g.addTutorialPopUp(a[0]); return std::string(); }}},
        {"runScript", {1, [](Game& g, const Args& a) { return g.runNamedScript(a[0]); }}},
        // --- Misiones (QuestControl) ---
        {"isQuestStateOpen", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isStateOpen(a[0])); }}},
        {"isQuestStateBegun", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isStateBegun(a[0])); }}},
        {"isQuestStateCompleted", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isStateCompleted(a[0])); }}},
        {"isQuestStateFailed", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isStateFailed(a[0])); }}},
        {"isQuestStateRewarded", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isStateRewarded(a[0])); }}},
        {"isQuestActive", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isActive(a[0])); }}},
        {"isQuestOpen", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isOpen(a[0])); }}},
        {"isQuestNotBegun", {1, [](Game& g, const Args& a) { return boolText(!g.quests_->isBegun(a[0])); }}},
        {"isQuestBegun", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isBegun(a[0])); }}},
        {"isQuestCompleted", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isCompleted(a[0])); }}},
        {"isQuestNotCompleted", {1, [](Game& g, const Args& a) { return boolText(!g.quests_->isCompleted(a[0])); }}},
        {"isQuestFailed", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isFailed(a[0])); }}},
        {"isQuestRewarded", {1, [](Game& g, const Args& a) { return boolText(g.quests_->isRewarded(a[0])); }}},
        {"isQuestReadyToStart", {1, [](Game& g, const Args& a) {
             return boolText(g.quests_->isOpen(a[0]) && !g.quests_->isBegun(a[0]));
         }}},
        {"evaluateQuestSuccess", {1, [](Game& g, const Args& a) { return boolText(g.quests_->evaluateSuccess(a[0])); }}},
        {"getQuestAboutDescription", {1, [](Game& g, const Args& a) { return g.quests_->aboutDescription(a[0]); }}},
        {"openQuest", {1, [](Game& g, const Args& a) { return g.quests_->open(a[0]); }}},
        {"beginQuest", {1, [](Game& g, const Args& a) { return g.quests_->begin(a[0]); }}},
        {"failQuest", {1, [](Game& g, const Args& a) { return g.quests_->fail(a[0]); }}},
        {"completeQuest", {1, [](Game& g, const Args& a) { return g.quests_->complete(a[0]); }}},
        {"sealQuest", {1, [](Game& g, const Args& a) { return g.quests_->seal(a[0]); }}},
        {"rewardQuest", {1, [](Game& g, const Args& a) { return g.quests_->reward(a[0]); }}},
        {"completeAndRewardQuest", {1, [](Game& g, const Args& a) { return g.quests_->completeAndReward(a[0]); }}},
        {"completeAndRewardQuestIfSuccessful", {1, [](Game& g, const Args& a) {
             return g.quests_->evaluateSuccess(a[0]) ? g.quests_->completeAndReward(a[0]) : std::string();
         }}},
        {"completeAndRewardOrFailQuest", {1, [](Game& g, const Args& a) {
             return g.quests_->evaluateSuccess(a[0]) ? g.quests_->completeAndReward(a[0]) : g.quests_->fail(a[0]);
         }}},
        {"beginAllQuests", {0, [](Game& g, const Args&) { g.quests_->beginAll(); return std::string(); }}},
        // --- Diario y logros ---
        {"addJournalEntry", {1, [](Game& g, const Args& a) { g.journal_->addEntry(a[0]); return std::string(); }}},
        {"hasJournalEntry", {1, [](Game& g, const Args& a) { return boolText(g.journal_->contains(a[0])); }}},
        {"notHasJournalEntry", {1, [](Game& g, const Args& a) { return boolText(!g.journal_->contains(a[0])); }}},
        {"addAllJournalEntries", {0, [](Game& g, const Args&) { g.journal_->addAllEntries(); return std::string(); }}},
        // --- Escenas animadas (CutSceneControl) ---
        {"addCutSceneAdvanceChapter", {0, [](Game& g, const Args&) {
             g.journal_->advanceChapter();
             g.cutScenes_.addTextCard(g.journal_->currentChapterString());
             return std::string();
         }}},
        {"addCutSceneTextCard", {1, [](Game& g, const Args& a) { g.cutScenes_.addTextCard(a[0]); return std::string(); }}},
        {"addCutSceneAnimated", {1, [](Game& g, const Args& a) {
             g.cutScenes_.addAnimated(a[0], [&g](const std::string& s) { return g.processScript(s); });
             return std::string();
         }}},
        {"setAchievement", {1, [](Game& g, const Args& a) { g.achievements_->set(a[0]); return std::string(); }}},
        {"lockAchievement", {1, [](Game& g, const Args& a) { g.achievements_->lock(a[0]); return std::string(); }}},
        {"addHoverText", {2, [](Game& g, const Args& a) { g.gui_.addHoverText(a[0], a[1]); return std::string(); }}},
        {"addPercentageXPToNextLevelAll", {1, [](Game& g, const Args& a) {
             for (Character* m : g.party_.members) m->addPercentageXPToNextLevel(toInt(a[0]));
             return std::string();
         }}},
        // --- Pendientes de otros sistemas, pero conocidos (no son errores) ---
        {"showControlOverlayToolTip", {0, [](Game& g, const Args&) { g.showControlOverlayToolTip(); return std::string(); }}},
        {"playSound", {1, [](Game&, const Args& a) {
             audio::playSound(a[0]);
             return a[0];
         }}},
        {"playMusic", {1, [](Game&, const Args& a) {
             audio::playMusic(a[0]);
             return a[0];
         }}},
        {"stopMusic", {0, [](Game&, const Args&) {
             audio::stopMusic();
             return std::string();
         }}},
        {"autoSave", {0, [](Game& g, const Args&) { g.saveGame("Auto_Save"); return std::string(); }}},
        {"gameSave", {0, [](Game& g, const Args&) { g.saveGame("Quick_Save"); return std::string(); }}},
    };
    auto it = kMethods.find(name);
    if (it == kMethods.end()) return callNpcMethod(name, args, hasArgs, result);
    if (args.size() < it->second.argc || (it->second.argc > 0 && !hasArgs)) {
        // Reflexión con un número de parámetros distinto: el original registra el error y no hace nada.
        logError("Script: %s necesita %u parámetros", name.c_str(), static_cast<unsigned>(it->second.argc));
        result.clear();
        return true;
    }
    result = it->second.fn(*this, args);
    return true;
}

bool Game::callCharacterMethod(Character& character, const std::string& name, const std::vector<std::string>& args,
                               std::string& result) {
    // Métodos de Character que usan los scripts de los PNJ (con él como "caller").
    if (name == "addVocalBarkLocal") {
        if (!args.empty()) bark(character, args[0], BarkKind::Vocal);
        result.clear();
        return true;
    }
    if (name == "clearAlert") {
        character.clearAlert();
        result.clear();
        return true;
    }
    // Más métodos de Character para los scripts de los PNJ y de las habilidades.
    if (name == "barkListEntryLocal") {  // un texto al azar de la lista, como bark hablado
        if (!args.empty()) {
            const std::string entry = randomListEntry(args[0]);
            if (!entry.empty()) bark(character, processScript(entry), BarkKind::Vocal);
        }
        result.clear();
        return true;
    }
    if (name == "addConditionToCharacter") {
        if (!args.empty()) character.addCondition(args[0]);
        result.clear();
        return true;
    }
    if (name == "restoreOneAttack" || name == "decrementCooldown" || name == "resetHiddenDegree" || name == "hideInCombat" ||
        name == "resetTouchTrigger" || name == "clearHidden") {
        if (name == "restoreOneAttack") character.restoreOneAttack();
        else if (name == "clearHidden") character.clearHidden();
        else if (name == "decrementCooldown") character.decrementCooldown();
        else if (name == "resetTouchTrigger") character.resetTouchTrigger();
        else if (name == "resetHiddenDegree") character.setHiddenDegree(100);
        else if (!character.isHidden()) {  // hideInCombat
            character.setHiddenDegree(100);
            character.hideCharacter();
        }
        result.clear();
        return true;
    }
    if (name == "setAlert") {
        character.setAlert();
        result.clear();
        return true;
    }
    if (name == "setHostile") {
        character.setHostile(true);
        result.clear();
        return true;
    }
    // Métodos de Character que usan los scripts de las habilidades: indicadores para el combate.
    static const char* const kFlags[] = {"makeBackstabber", "makeDualWielder", "makeTwoWeaponFighter", "activateEvasion",
                                        "activateFreeSwap", "activatePointBlankShot", "makeArcaneCaster", "makeDivineCaster"};
    for (const char* flag : kFlags) {
        if (name == flag) {
            character.setFlag(name);
            result.clear();
            return true;
        }
    }
    if (name == "getName") result = character.name();
    else return false;
    return true;
}

bool Game::callPropMethod(MapProp& prop, const std::string& name, std::string& result) {
    // Métodos públicos de Prop/PropActivatable/PropLockable que usan los scripts de los props.
    if (name == "isLocked") result = boolText(prop.locked);
    else if (name == "isActive") result = boolText(prop.active);
    else if (name == "isHidden") result = boolText(prop.hidden);
    else if (name == "activate") { props::activate(*this, prop); result.clear(); }
    else if (name == "deactivate") { props::deactivate(*this, prop); result.clear(); }
    else if (name == "toggle") { props::toggle(*this, prop); result.clear(); }
    else if (name == "makePassable") { prop.impassable = false; result.clear(); }
    else if (name == "makeImpassable") { prop.impassable = true; result.clear(); }
    else if (name == "getModelPath") result = prop.modelPath;
    else return false;
    return true;
}

}  // namespace skald
