// Punto de entrada de PS Vita (VitaSDK). Los datos se leen de ux0:data/skald/ (contenido de datos_convertidos/).

#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

#include <SDL.h>

#include <sstream>
#include <memory>
#include <string>

#include "core/Files.h"
#include "core/Log.h"
#include "game/Audio.h"
#include "game/Game.h"
#include "game/Settings.h"
#include "platform/sdl/MainLoop.h"
#include "platform/sdl/SdlPlatform.h"
#ifdef SKALD_HAS_MIXER
#include "platform/sdl/SdlAudio.h"
#endif

// Memoria para malloc/new (montón de newlib). Las imágenes se cargan bajo demanda y los JSON de mapa se
// parsean de uno en uno, así que 192 MB dan margen de sobra; la Vita deja unos 300 MB a una app normal.
extern "C" {
int _newlib_heap_size_user = 192 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1 * 1024 * 1024;
}

using namespace skald;

namespace {
constexpr const char* kDataRoot = "ux0:data/skald/";
constexpr const char* kSaveDir = "ux0:data/skald/SaveFiles";  // partidas guardadas
constexpr const char* kLogPath = "ux0:data/skald/skald.log";
}  // namespace

int main(int, char*[]) {
    // Máxima velocidad: el juego compone cada fotograma por software en la CPU.
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    setLogFile(kLogPath);  // si la carpeta no existe, simplemente no se escribe el registro
    logInfo("Skald Vita arrancando");

    // Ajustes (GlobalSettings): junto a las partidas.
    files::makeDirectory(kSaveDir);
    setSettingsFile(files::join(kSaveDir, "Settings.json"));
    loadSettings();

    SdlPlatform platform;
    SdlPlatform::Config config;
    config.windowWidth = 960;  // pantalla de la Vita: 480x270 x2 = 960x540, con 2 px de borde arriba y abajo
    config.windowHeight = 544;
    config.fullscreen = true;
    if (!platform.init(config, Game::kScreenWidth, Game::kScreenHeight)) {
        sceKernelExitProcess(0);
        return 1;
    }

    // Sonido (AudioControl dura toda la ejecución, como el estático del original).
    std::unique_ptr<AudioDevice> audioDevice;
#ifdef SKALD_HAS_MIXER
    {
        auto mixer = std::make_unique<SdlAudio>();
        if (mixer->init()) audioDevice = std::move(mixer);
    }
#else
    logInfo("Compilado sin SDL2_mixer: sin sonido");
#endif
    AudioControl audioControl(audioDevice.get(), kDataRoot);
    audioControl.setMusicVolume(settings().audio.music);  // AudioSettings
    audioControl.setSoundVolume(settings().audio.sound);
    if (audioDevice) audio::setControl(&audioControl);
    audioControl.preloadCommonSounds();  // (en segundo plano: que el primer paso o clic no dé un tirón)

    const Uint32 loadStart = SDL_GetTicks();
    auto gameHolder = std::make_unique<Game>(kDataRoot);  // (en el montón: se libera al volver a empezar)
    Game& game = *gameHolder;
    game.setSaveDirectory(kSaveDir);
    game.setControllerTexts(true);
    game.setScreenKeyboard(true);  // el nombre se escribe con el teclado del sistema
    // Depuración: si existe ux0:data/skald/inicio.txt con "MAPA X Y" (p. ej. "MAP_ShipHoldIntro 5 5"), se
    // empieza ahí, sin las escenas de inicio (en el PC es la opción --mapa).
    std::string start, startMap;
    int startX = 0, startY = 0;
    // Windows oculta las extensiones: un archivo creado como "inicio.txt" puede llamarse "inicio.txt.txt".
    if (game.assets().readFile("inicio.txt", start) || game.assets().readFile("inicio.txt.txt", start)) {
        if (start.size() >= 2 && static_cast<unsigned char>(start[0]) == 0xFF &&
            static_cast<unsigned char>(start[1]) == 0xFE) {
            // Guardado en UTF-16: basta con quitar los bytes 0 (solo hay letras ASCII).
            std::string ascii;
            for (size_t i = 2; i < start.size(); ++i) {
                if (start[i] != '\0') ascii += start[i];
            }
            start = ascii;
        }
        if (start.compare(0, 3, "\xEF\xBB\xBF") == 0) start.erase(0, 3);  // marca UTF-8 del Bloc de notas
        std::istringstream in(start);
        if (!(in >> startMap >> startX >> startY)) {
            logError("inicio.txt no tiene el formato \"MAPA X Y\" (%d bytes)", static_cast<int>(start.size()));
            startMap.clear();
        }
    } else {
        logInfo("Sin inicio.txt: partida nueva");
    }
    if (!game.init(startMap.empty() ? Game::StartMode::Splash : Game::StartMode::Direct)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Skald Vita",
                                 "No se encuentran los datos del juego en ux0:data/skald/.\n\n"
                                 "Genera datos_convertidos en el PC con tools/convertir.py y copia su contenido "
                                 "a ux0:data/skald/ con VitaShell.",
                                 nullptr);
        sceKernelExitProcess(0);
        return 1;
    }
    logInfo("Datos y primer mapa cargados en %u ms", static_cast<unsigned>(SDL_GetTicks() - loadStart));

    if (!startMap.empty()) {
        const std::string mapId = game.data().findMapId(startMap);
        if (!mapId.empty() && game.gotoMap(mapId, startX, startY)) {
            logInfo("inicio.txt: empezando en %s %d %d", mapId.c_str(), startX, startY);
        } else {
            logError("inicio.txt: no existe el mapa %s", startMap.c_str());
            game.setDescription("inicio.txt: no existe el mapa " + startMap);  // aviso en la caja de texto
        }
    }

    game.seedRandom(static_cast<uint32_t>(SDL_GetPerformanceCounter()));
    MainLoopOptions options;
    options.showStats = false;  // SELECT muestra/oculta las estadísticas de rendimiento
    options.logStats = true;    // y se registran cada 5 s en skald.log
    // "Restart Game" (fin de la partida) o cargar una partida: se libera el juego y se crea otro, con el logo y el
    // menú principal o con la partida guardada (si no se puede cargar, se dice en una ventana sobre el menú).
    bool restart = runMainLoop(game, platform, options);
    std::string pendingLoad = game.loadRequested();
    while (restart) {
        gameHolder.reset();
        auto make = [&]() {
            auto g = std::make_unique<Game>(kDataRoot);
            g->setControllerTexts(true);
            g->setScreenKeyboard(true);
            g->setSaveDirectory(kSaveDir);
            return g;
        };
        gameHolder = make();
        bool ok = false;
        std::string error;
        if (!pendingLoad.empty()) {
            ok = gameHolder->initFromSave(pendingLoad, error);
            if (!ok) {
                logError("No se pudo cargar la partida %s: %s", pendingLoad.c_str(), error.c_str());
                gameHolder = make();
            }
        }
        if (!ok) {
            if (!gameHolder->init(Game::StartMode::Title)) break;
            if (!error.empty()) gameHolder->addPopUpOK("Could not load: " + pendingLoad + "\n\n" + error);
        }
        gameHolder->seedRandom(static_cast<uint32_t>(SDL_GetPerformanceCounter()));
        restart = runMainLoop(*gameHolder, platform, options);
        pendingLoad = gameHolder->loadRequested();
    }

    sceKernelExitProcess(0);
    return 0;
}
