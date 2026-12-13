// Punto de entrada de PC.
//   skald [--datos <carpeta>] [--escala N] [--pantalla-completa] [--rendimiento]
//   skald --captura salida.png [--mover RRUU] [--esperar N]   (prueba sin ventana, ver Capture.h)
//   skald --mapa MAP_Firgol 79 30                  (empezar en otro mapa, para depurar)
//   skald --sin-intro                              (sin las escenas de inicio de la partida)
//   skald --sin-creacion                           (sin la creación de personaje: con Andros tal cual)
//   skald --mando                                  (textos y símbolos de mando, como en la Vita)
//   skald --script "{recruitDirect|CHA_Kat}"       (ejecutar un script al empezar, para depurar)
//   skald --volcar-modelo modelo.png               (tira de fotogramas del personaje, para revisarlo)
//   skald --cargar Quick_Save                      (empezar con una partida guardada)
//   skald --partidas <carpeta>                     (dónde van las partidas; por defecto ./partidas)
// Por defecto busca los datos en ./datos_convertidos.

#include <SDL.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "core/Files.h"
#include "core/Log.h"
#include "game/Audio.h"
#include "game/Game.h"
#include "game/Settings.h"
#include "platform/pc/Capture.h"
#include "platform/sdl/MainLoop.h"
#ifdef SKALD_HAS_MIXER
#include "platform/sdl/SdlAudio.h"
#endif
#include "platform/sdl/SdlPlatform.h"

using namespace skald;

int main(int argc, char* argv[]) {
    std::string dataRoot = "datos_convertidos";
    int scale = 0;            // 0: la del ajuste "Windowed Mode Scale"
    bool fullscreen = false;  // --pantalla-completa (si no, el ajuste "Screen Mode")
    MainLoopOptions loopOptions;
    std::string capturePath, moves, startMap, modelDump, startScript;
    int startX = 0, startY = 0;
    int settleTicks = 30;
    bool intro = true;
    bool creation = true;
    bool title = true;  // pantallas de inicio y menú principal (sin ellas: --nueva)
    bool screenKeyboard = false;
    bool controller = false;  // --mando: textos y símbolos de mando (como en la Vita)
    std::string saveDir = "partidas", loadName, settingsPath;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--mapa") && i + 3 < argc) {
            startMap = argv[++i];
            startX = std::atoi(argv[++i]);
            startY = std::atoi(argv[++i]);
            continue;
        }
        if (!std::strcmp(argv[i], "--datos") && i + 1 < argc) dataRoot = argv[++i];
        else if (!std::strcmp(argv[i], "--escala") && i + 1 < argc) scale = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--pantalla-completa")) fullscreen = true;
        else if (!std::strcmp(argv[i], "--rendimiento")) loopOptions.showStats = true;
        else if (!std::strcmp(argv[i], "--captura") && i + 1 < argc) capturePath = argv[++i];
        else if (!std::strcmp(argv[i], "--mover") && i + 1 < argc) moves = argv[++i];
        else if (!std::strcmp(argv[i], "--esperar") && i + 1 < argc) settleTicks = std::max(0, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--volcar-modelo") && i + 1 < argc) modelDump = argv[++i];
        else if (!std::strcmp(argv[i], "--sin-intro")) intro = false;
        else if (!std::strcmp(argv[i], "--sin-creacion")) creation = false;
        else if (!std::strcmp(argv[i], "--nueva")) title = false;  // partida nueva directamente (creación)
        else if (!std::strcmp(argv[i], "--teclado-pantalla")) screenKeyboard = true;  // pruebas: como en la Vita
        else if (!std::strcmp(argv[i], "--script") && i + 1 < argc) startScript = argv[++i];
        else if (!std::strcmp(argv[i], "--mando")) controller = true;
        else if (!std::strcmp(argv[i], "--partidas") && i + 1 < argc) saveDir = argv[++i];
        else if (!std::strcmp(argv[i], "--cargar") && i + 1 < argc) loadName = argv[++i];
        else if (!std::strcmp(argv[i], "--ajustes") && i + 1 < argc) settingsPath = argv[++i];  // otro archivo de ajustes
    }

    // Ajustes (GlobalSettings, en la carpeta de las partidas). Las pruebas sin ventana usan siempre los de
    // fábrica, para que salgan iguales en cualquier equipo.
    if (!settingsPath.empty()) {
        setSettingsFile(settingsPath);
        loadSettings();
    } else if (capturePath.empty() && modelDump.empty()) {
        files::makeDirectory(saveDir);
        setSettingsFile(files::join(saveDir, "Settings.json"));
        loadSettings();
    }
    if (scale == 0) scale = settings().display.windowScale;
    if (!fullscreen) fullscreen = settings().display.fullScreen;

    // Sonido (AudioControl dura toda la ejecución, como el estático del original). En las pruebas sin ventana, no.
    std::unique_ptr<AudioDevice> audioDevice;
#ifdef SKALD_HAS_MIXER
    if (capturePath.empty() && modelDump.empty()) {
        auto mixer = std::make_unique<SdlAudio>();
        if (mixer->init()) audioDevice = std::move(mixer);
    }
#endif
    AudioControl audioControl(audioDevice.get(), dataRoot);
    audioControl.setMusicVolume(settings().audio.music);  // AudioSettings
    audioControl.setSoundVolume(settings().audio.sound);
    if (audioDevice) audio::setControl(&audioControl);
    audioControl.preloadCommonSounds();  // (en segundo plano: que el primer paso o clic no dé un tirón)

    Game game(dataRoot);
    game.setControllerTexts(controller);
    game.setScreenKeyboard(screenKeyboard);
    game.setSaveDirectory(saveDir);
    // Con --mapa o --sin-intro se empieza a explorar sin las escenas de inicio de la partida (depuración).
    Game::StartMode mode = title ? Game::StartMode::Splash : Game::StartMode::CharacterCreation;
    if (!creation) mode = Game::StartMode::Intro;
    if (!intro || !startMap.empty()) mode = Game::StartMode::Direct;
    bool ready = false;
    if (!loadName.empty()) {
        std::string error;
        ready = game.initFromSave(loadName, error);
        if (!ready) logError("No se pudo cargar la partida %s: %s", loadName.c_str(), error.c_str());
    } else {
        ready = game.init(mode);
    }
    if (ready && !startMap.empty()) ready = game.gotoMap(game.data().findMapId(startMap), startX, startY);  // depuración
    if (ready && !startScript.empty()) game.processScript(startScript);            // depuración
    if (!modelDump.empty()) return ready ? dumpLeaderModel(game, modelDump) : 1;
    if (!capturePath.empty()) return ready ? runCapture(game, moves, capturePath, settleTicks) : 1;
    game.seedRandom(static_cast<uint32_t>(SDL_GetPerformanceCounter()));
    if (!ready) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Skald",
                                 "No se pudieron cargar los datos del juego.\n"
                                 "Genera datos_convertidos con tools/convertir.py (ver tools/README.md).",
                                 nullptr);
        return 1;
    }

    SdlPlatform platform;
    SdlPlatform::Config config;
    config.windowWidth = Game::kScreenWidth * scale;
    config.windowHeight = Game::kScreenHeight * scale;
    config.fullscreen = fullscreen;
    if (!platform.init(config, Game::kScreenWidth, Game::kScreenHeight)) return 1;

    // "Restart Game" (fin de la partida) o cargar una partida: se libera el juego y se crea otro, con el logo y el
    // menú principal o con la partida guardada (si no se puede cargar, se dice en una ventana sobre el menú).
    if (!runMainLoop(game, platform, loopOptions)) return 0;
    std::string pendingLoad = game.loadRequested();
    std::unique_ptr<Game> current;
    for (;;) {
        current.reset();
        current = std::make_unique<Game>(dataRoot);
        current->setControllerTexts(controller);
        current->setScreenKeyboard(screenKeyboard);
        current->setSaveDirectory(saveDir);
        bool ok = false;
        std::string error;
        if (!pendingLoad.empty()) {
            ok = current->initFromSave(pendingLoad, error);
            if (!ok) {
                logError("No se pudo cargar la partida %s: %s", pendingLoad.c_str(), error.c_str());
                current = std::make_unique<Game>(dataRoot);
                current->setControllerTexts(controller);
                current->setScreenKeyboard(screenKeyboard);
                current->setSaveDirectory(saveDir);
            }
        }
        if (!ok) {
            if (!current->init(Game::StartMode::Title)) return 1;
            if (!error.empty()) current->addPopUpOK("Could not load: " + pendingLoad + "\n\n" + error);
        }
        current->seedRandom(static_cast<uint32_t>(SDL_GetPerformanceCounter()));
        if (!runMainLoop(*current, platform, loopOptions)) return 0;
        pendingLoad = current->loadRequested();
    }
}
