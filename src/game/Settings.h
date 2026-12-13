#pragma once

#include <string>
#include <vector>

#include "game/GameData.h"

namespace skald {

// GlobalSettings: los ajustes del juego. Como en el original (estáticos), son globales: sobreviven a "Restart
// Game" y a las cargas, y se guardan aparte de las partidas (el original: MetaData/GlobalSettings.dat; aquí
// "Settings.json" en la carpeta de las partidas) al salir de la pantalla de ajustes o elegir la dificultad.
struct Settings {
    // GamePlaySettings
    struct Gameplay {
        bool autoSaveOnEnterMap = true;
        bool autoSaveOnRest = true;
        bool tacticalIcons = false;  // símbolos tácticos siempre en el turno del jugador (si no, con Mayús.)
        bool tacticalGrid = true;
        bool stealthInfo = false;    // luz y sigilo de la casilla al examinarla (clic derecho / mantener)
        int combatPopUp = 1;         // Fast, Normal, Slow, Very Slow
        int tutorials = 2;           // None, Some, Extensive
        int controllerSensitivity = 2;  // 1-4
        bool nostalgiaMode = false;  // DELUXE (no portado)
        int diceAnimation = 0;       // DELUXE: White/Blue/Red - Pips/Roman

        float popUpLifeModifier() const;  // getPopUpLifeModifer: 0,5 / 1 / 1,5 / 2
        // getControllerSensitivity: píxeles por tick del cursor con el stick a fondo (por defecto 3).
        float controllerSensitivityValue() const { return static_cast<float>(controllerSensitivity + 1); }
        std::string dicePath(bool deluxe) const;  // getDicePath (images/guiicons/…)
    } gameplay;

    // DifficultySettings: el nivel (0 = personalizada, 1-4 = las de los datos) y los valores de la personalizada.
    struct Difficulty {
        int level = 3;
        DifficultyDef custom;
        Difficulty();
    } difficulty;

    // DisplaySettings
    struct Display {
        int crt = 0;              // (el filtro CRT no está portado)
        bool fullScreen = false;  // PC
        int windowScale = 2;      // PC: 1-4
        bool vsync = true;        // PC
        bool classicConsole = true;
        bool fancyLighting = true;
        bool weatherEffects = true;
        bool screenShake = true;
    } display;

    // AudioSettings: VolumeControl.currentVolume (0-1).
    struct Audio {
        float music = 1.0f;
        float sound = 1.0f;
    } audio;

    // FontSettings
    struct Fonts {
        int descriptionFont = 1;   // FON_TinyFont, FON_TinyFontTall, FON_TinyFontCapitalized, FON_TinyFontTallCapitalized
        int descriptionColor = 3;  // C64Color.getFontColors
        int quoteColor = 1;
        int shadowColor = 1;       // C64Color.getFontShadowColors
        bool outlineShadow = false;
        int textBackground = 0;    // Classic, Dark, Black
    } fonts;

    // Los valores de la dificultad en juego: los de los datos o los de la personalizada.
    const DifficultyDef& difficultyValues(const GameData& data) const;
    const DifficultyDef* difficultyData(const GameData& data) const;  // nulo si es la personalizada

    // GlobalSettings.*.initialize: una colección vuelve a sus valores de fábrica ("Reset").
    void resetGameplay() { gameplay = Gameplay(); }
    void resetDifficulty() { difficulty = Difficulty(); }
    void resetDisplay() { display = Display(); }
    void resetAudio() { audio = Audio(); }
    void resetFonts() { fonts = Fonts(); }

    // DataControl.settingsSave / settingsLoad (los de la dificultad se guardan con el valor en juego, como el
    // original: con una dificultad de los datos, al cargar la personalizada se queda con sus valores).
    std::string toJson(const GameData& data) const;
    bool fromJson(const std::string& text);
};

// DifficultySettings: los ajustes que dependen de la dificultad (en su orden), con su valor y descripción.
struct DifficultySettingDef {
    const char* id;
    const char* name;
    const char* description;
    bool boolean;
    int DifficultyDef::*number;
    bool DifficultyDef::*flag;
};
const std::vector<DifficultySettingDef>& difficultySettingDefs();

// El ajuste global (GlobalSettings).
Settings& settings();
// Dónde se guardan ("" = en ninguna parte: las pruebas sin ventana usan siempre los de fábrica).
void setSettingsFile(const std::string& path);
bool loadSettings();                     // settingsLoad
void saveSettings(const GameData& data);  // settingsSave

}  // namespace skald
