#include "game/Settings.h"

#include "core/Files.h"
#include <type_traits>

#include "core/Log.h"

namespace skald {

namespace {

Settings gSettings;
std::string gSettingsFile;

// La dificultad personalizada empieza con los valores de fábrica de sus ajustes.
DifficultyDef customDefaults() {
    DifficultyDef d;
    d.id = "CUSTOM";
    d.title = "CUSTOM";
    d.playerAttributeTestRerolls = 1;
    d.playerRerolls = 1;
    d.enemyRerolls = 1;
    d.playerDamageRerolls = 0;
    d.enemyDamageRerolls = 0;
    d.maxMissSmoothing = 3;
    return d;
}

// NumericCarouselSetting.boundState: fuera del rango, da la vuelta.
int boundWrap(int value, int min, int max) {
    if (value > max) return min;
    if (value < min) return max;
    return value;
}

}  // namespace

Settings::Difficulty::Difficulty() : custom(customDefaults()) {}

float Settings::Gameplay::popUpLifeModifier() const {
    switch (combatPopUp) {
        case 0: return 0.5f;
        case 2: return 1.5f;
        case 3: return 2.0f;
        default: return 1.0f;
    }
}

std::string Settings::Gameplay::dicePath(bool deluxe) const {
    static const char* const kPaths[6] = {"diced6whitepips", "diced6whiteroman", "diced6bluepips",
                                          "diced6blueroman", "diced6redpips",   "diced6redroman"};
    const int i = deluxe && diceAnimation >= 0 && diceAnimation < 6 ? diceAnimation : 0;
    return std::string("images/guiicons/") + kPaths[i];
}

const DifficultyDef* Settings::difficultyData(const GameData& data) const {
    const int count = static_cast<int>(data.difficulties().size());
    if (difficulty.level <= 0 || difficulty.level > count) return nullptr;
    return &data.difficulties()[static_cast<size_t>(difficulty.level - 1)];
}

const DifficultyDef& Settings::difficultyValues(const GameData& data) const {
    const DifficultyDef* d = difficultyData(data);
    return d ? *d : difficulty.custom;
}

std::string Settings::toJson(const GameData& data) const {
    const DifficultyDef& d = difficultyValues(data);
    Json j;
    j["gamePlaySettings"] = {{"autoSaveOnEnterMap", gameplay.autoSaveOnEnterMap},
                             {"autoSaveOnRest", gameplay.autoSaveOnRest},
                             {"tacticalInfo", gameplay.tacticalIcons},
                             {"tacticalGrid", gameplay.tacticalGrid},
                             {"stealthInfo", gameplay.stealthInfo},
                             {"combatPopUp", gameplay.combatPopUp},
                             {"tutorials", gameplay.tutorials},
                             {"controllerSensitivity", gameplay.controllerSensitivity},
                             {"nostalgiaMode", gameplay.nostalgiaMode},
                             {"diceAnimation", gameplay.diceAnimation}};
    j["difficultySettings"] = {{"difficultySelection", difficulty.level},
                               {"PLAYER_ATTRIBUTE_REROLLS", d.playerAttributeTestRerolls},
                               {"PLAYER_REROLLS", d.playerRerolls},
                               {"PLAYER_DAMAGE_REROLLS", d.playerDamageRerolls},
                               {"ENEMY_REROLLS", d.enemyRerolls},
                               {"ENEMY_DAMAGE_REROLLS", d.enemyDamageRerolls},
                               {"MISS_SMOOTHENINGING", d.maxMissSmoothing},
                               {"HEAL_AFTER_COMBAT", d.healFullyAfterCombat},
                               {"IGNORE_ENCUMBERANCE", d.ignoreEncumberance},
                               {"CANNOT_DIE", d.cannotDie},
                               {"XP_FOR_DOWNED", d.xpForDowned},
                               {"IGNORE_FOOD", d.ignoreFood},
                               {"IGNORE_TRASH_MOB", d.ignoreTrashMobs}};
    j["videoSettings"] = {{"CRTSetting", display.crt},
                          {"ScreenModeSettings", display.fullScreen},
                          {"windowScale", display.windowScale},
                          {"VsyncSettings", display.vsync},
                          {"classicConsole", display.classicConsole},
                          {"fancyLighting", display.fancyLighting},
                          {"weatherEffects", display.weatherEffects},
                          {"screenShake", display.screenShake}};
    j["audioSettings"] = {{"MusicVolumeSettings", audio.music}, {"SoundFXVolumeSettings", audio.sound}};
    j["fontSettings"] = {{"smallDescriptionFont", fonts.descriptionFont},
                         {"descriptionColor", fonts.descriptionColor},
                         {"quoteColor", fonts.quoteColor},
                         {"descriptionShadowColor", fonts.shadowColor},
                         {"outlineShadow", fonts.outlineShadow},
                         {"textBackground", fonts.textBackground}};
    return j.dump(1);
}

bool Settings::fromJson(const std::string& text) {
    // SettingsCollection.load: cada colección empieza con sus valores de fábrica y aplica los que encuentre.
    const Json j = Json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    *this = Settings();
    auto get = [](const Json& section, const char* key, auto& value) {
        if (!section.is_object()) return;
        auto it = section.find(key);
        if (it == section.end()) return;
        try {
            value = it->template get<std::remove_reference_t<decltype(value)>>();
        } catch (const std::exception&) {
            logError("Ajuste con un valor incorrecto: %s", key);
        }
    };
    const Json empty = Json::object();
    const Json& g = j.contains("gamePlaySettings") ? j.at("gamePlaySettings") : empty;
    get(g, "autoSaveOnEnterMap", gameplay.autoSaveOnEnterMap);
    get(g, "autoSaveOnRest", gameplay.autoSaveOnRest);
    get(g, "tacticalInfo", gameplay.tacticalIcons);
    get(g, "tacticalGrid", gameplay.tacticalGrid);
    get(g, "stealthInfo", gameplay.stealthInfo);
    get(g, "combatPopUp", gameplay.combatPopUp);
    get(g, "tutorials", gameplay.tutorials);
    get(g, "controllerSensitivity", gameplay.controllerSensitivity);
    get(g, "nostalgiaMode", gameplay.nostalgiaMode);
    get(g, "diceAnimation", gameplay.diceAnimation);
    gameplay.combatPopUp = boundWrap(gameplay.combatPopUp, 0, 3);
    gameplay.tutorials = boundWrap(gameplay.tutorials, 0, 2);
    gameplay.controllerSensitivity = boundWrap(gameplay.controllerSensitivity, 1, 4);
    gameplay.diceAnimation = boundWrap(gameplay.diceAnimation, 0, 5);
    const Json& d = j.contains("difficultySettings") ? j.at("difficultySettings") : empty;
    DifficultyDef& c = difficulty.custom;
    get(d, "difficultySelection", difficulty.level);
    get(d, "PLAYER_ATTRIBUTE_REROLLS", c.playerAttributeTestRerolls);
    get(d, "PLAYER_REROLLS", c.playerRerolls);
    get(d, "PLAYER_DAMAGE_REROLLS", c.playerDamageRerolls);
    get(d, "ENEMY_REROLLS", c.enemyRerolls);
    get(d, "ENEMY_DAMAGE_REROLLS", c.enemyDamageRerolls);
    get(d, "MISS_SMOOTHENINGING", c.maxMissSmoothing);
    get(d, "HEAL_AFTER_COMBAT", c.healFullyAfterCombat);
    get(d, "IGNORE_ENCUMBERANCE", c.ignoreEncumberance);
    get(d, "CANNOT_DIE", c.cannotDie);
    get(d, "XP_FOR_DOWNED", c.xpForDowned);
    get(d, "IGNORE_FOOD", c.ignoreFood);
    get(d, "IGNORE_TRASH_MOB", c.ignoreTrashMobs);
    for (int* v : {&c.playerAttributeTestRerolls, &c.playerRerolls, &c.playerDamageRerolls, &c.enemyRerolls, &c.enemyDamageRerolls,
                   &c.maxMissSmoothing}) {
        *v = boundWrap(*v, -10, 10);
    }
    const Json& v = j.contains("videoSettings") ? j.at("videoSettings") : empty;
    get(v, "CRTSetting", display.crt);
    get(v, "ScreenModeSettings", display.fullScreen);
    get(v, "windowScale", display.windowScale);
    get(v, "VsyncSettings", display.vsync);
    get(v, "classicConsole", display.classicConsole);
    get(v, "fancyLighting", display.fancyLighting);
    get(v, "weatherEffects", display.weatherEffects);
    get(v, "screenShake", display.screenShake);
    display.windowScale = boundWrap(display.windowScale, 1, 4);
    const Json& a = j.contains("audioSettings") ? j.at("audioSettings") : empty;
    get(a, "MusicVolumeSettings", audio.music);
    get(a, "SoundFXVolumeSettings", audio.sound);
    for (float* f : {&audio.music, &audio.sound}) {
        if (*f < 0.0f) *f = 0.0f;
        if (*f > 1.0f) *f = 1.0f;
    }
    const Json& f = j.contains("fontSettings") ? j.at("fontSettings") : empty;
    get(f, "smallDescriptionFont", fonts.descriptionFont);
    get(f, "descriptionColor", fonts.descriptionColor);
    get(f, "quoteColor", fonts.quoteColor);
    get(f, "descriptionShadowColor", fonts.shadowColor);
    get(f, "outlineShadow", fonts.outlineShadow);
    get(f, "textBackground", fonts.textBackground);
    fonts.descriptionFont = boundWrap(fonts.descriptionFont, 0, 3);
    fonts.textBackground = boundWrap(fonts.textBackground, 0, 2);
    return true;
}

const std::vector<DifficultySettingDef>& difficultySettingDefs() {
    static const std::vector<DifficultySettingDef> list = {
        {"PLAYER_ATTRIBUTE_REROLLS", "Attribute Rerolls",
         "If this number is greater than zero, the system will reroll any of the player's Attribute Check (Skill Checks for "
         "instance) dice rolls that many times and pick the most favorable one to the player.",
         false, &DifficultyDef::playerAttributeTestRerolls, nullptr},
        {"PLAYER_REROLLS", "Player Rerolls",
         "If this number is greater than zero, the system will reroll any of the player's Combat dice rolls (such as Attack "
         "Rolls or Defence Rolls) that many times and pick the most favorable one to the player.",
         false, &DifficultyDef::playerRerolls, nullptr},
        {"PLAYER_DAMAGE_REROLLS", "P. Dmg. Rerolls",
         "If this number is greater than zero, the system will reroll any of the player's damage dice rolls that many times "
         "and pick the most favorable one to the player.",
         false, &DifficultyDef::playerDamageRerolls, nullptr},
        {"ENEMY_REROLLS", "Enemy Rerolls",
         "If this number is greater than zero, the system will reroll any of the enemy's Combat dice rolls (such as Attack "
         "Rolls or Defence Rolls) that many times and pick the most favorable one to the enemy.",
         false, &DifficultyDef::enemyRerolls, nullptr},
        {"ENEMY_DAMAGE_REROLLS", "E. Dmg. Rerolls",
         "If this number is greater than zero, the system will reroll any of the enemy's damage dice rolls that many times "
         "and pick the most favorable one to the enemy.",
         false, &DifficultyDef::enemyDamageRerolls, nullptr},
        {"MISS_SMOOTHENINGING", "Miss Smoothening",
         "The degree to which the engine compensates player miss streaks by increasing To-Hit chances.", false,
         &DifficultyDef::maxMissSmoothing, nullptr},
        {"HEAL_AFTER_COMBAT", "Combat Heal", "If Enabled, the party will heal fully after each combat.", true, nullptr,
         &DifficultyDef::healFullyAfterCombat},
        {"IGNORE_ENCUMBERANCE", "No Encumb.", "If Enabled, the party has no limit to carrying capacity.", true, nullptr,
         &DifficultyDef::ignoreEncumberance},
        {"CANNOT_DIE", "Cannot Die", "If Enabled, the main PC can never die in combat.", true, nullptr, &DifficultyDef::cannotDie},
        {"XP_FOR_DOWNED", "XP For KO Char.", "If Enabled, XP will also be given to downed characters after combat.", true, nullptr,
         &DifficultyDef::xpForDowned},
        {"IGNORE_FOOD", "Ignore Food", "If Enabled, the party does not need to consume food.", true, nullptr,
         &DifficultyDef::ignoreFood},
        {"IGNORE_TRASH_MOB", "No Trash Mobs", "If Enabled, the party will not encounter 'trash mob' encounters on the overland map.",
         true, nullptr, &DifficultyDef::ignoreTrashMobs},
    };
    return list;
}

Settings& settings() { return gSettings; }

void setSettingsFile(const std::string& path) { gSettingsFile = path; }

bool loadSettings() {
    if (gSettingsFile.empty()) return false;
    std::string text;
    if (!files::readText(gSettingsFile, text)) {
        logInfo("Sin ajustes guardados (%s): los de fábrica", gSettingsFile.c_str());  // "Could not load settings!"
        return false;
    }
    if (!gSettings.fromJson(text)) {
        logError("Ajustes ilegibles: %s", gSettingsFile.c_str());
        return false;
    }
    return true;
}

void saveSettings(const GameData& data) {
    if (gSettingsFile.empty()) return;
    if (!files::writeText(gSettingsFile, gSettings.toJson(data))) logError("No se pudieron guardar los ajustes: %s", gSettingsFile.c_str());
}

}  // namespace skald
