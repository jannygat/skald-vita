#include "platform/sdl/MainLoop.h"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "core/Log.h"
#include "core/Profile.h"

namespace skald {

namespace {

// Tiempos acumulados durante un segundo para las estadísticas.
struct Stats {
    double updateSum = 0, updateMax = 0;  // ms de lógica por tick (incluye el recálculo al dar un paso)
    double renderSum = 0;                 // ms de componer la pantalla
    double presentSum = 0;                // ms de subir la textura y mostrarla (incluye esperar al vsync)
    int ticks = 0, frames = 0;
    int seconds = 0;
};

double msBetween(Uint64 a, Uint64 b, Uint64 frequency) {
    return static_cast<double>(b - a) * 1000.0 / static_cast<double>(frequency);
}

// "12.3" con enteros: la libc de la Vita no garantiza %f en printf.
struct Tenths {
    int whole, tenth;
};
Tenths tenths(double ms) {
    const int t = static_cast<int>(ms * 10.0 + 0.5);
    return {t / 10, t % 10};
}

// Un tick o un dibujado de más de 16 ms (un fotograma a 60 Hz) es un tirón: se apunta en qué se fue el tiempo.
constexpr double kSpikeMs = 16.0;
// Lo que pueden gastar los ticks de un fotograma (de 16,7 ms) dejando sitio para dibujar y enviar la imagen.
constexpr double kTickBudgetMs = 12.0;

void logSpike(const char* what, double ms) {
    double sections[prof::Count];
    prof::take(sections);
    // Como mucho una línea por segundo: escribir en la tarjeta de la Vita en cada tick lento lo haría aún más lento.
    static Uint64 lastLog = 0;
    static int skipped = 0;
    const Uint64 now = SDL_GetPerformanceCounter();
    if (lastLog != 0 && now - lastLog < SDL_GetPerformanceFrequency()) {
        ++skipped;
        return;
    }
    lastLog = now;
    std::string detail;
    for (int i = 0; i < prof::Count; ++i) {
        if (sections[i] < 0.5) continue;
        const Tenths t = tenths(sections[i]);
        char part[48];
        std::snprintf(part, sizeof(part), " %s %d.%d", prof::name(i), t.whole, t.tenth);
        detail += part;
    }
    const Tenths t = tenths(ms);
    logInfo("Tiron en %s: %d.%d ms (%s)%s", what, t.whole, t.tenth, detail.empty() ? "sin secciones medidas" : detail.c_str() + 1,
            skipped > 0 ? (" [y " + std::to_string(skipped) + " mas en el ultimo segundo]").c_str() : "");
    skipped = 0;
}

}  // namespace

bool runMainLoop(Game& game, SdlPlatform& platform, const MainLoopOptions& options) {
    const Uint64 frequency = SDL_GetPerformanceFrequency();
    const Uint64 tickLength = frequency / Game::kTicksPerSecond;
    Uint64 previous = SDL_GetPerformanceCounter();
    Uint64 accumulator = 0;
    Uint64 statsStart = previous;
    Stats stats;
    InputState input;
    bool showStats = options.showStats;

    while (!input.quit) {
        platform.pollInput(input);
        if (input.isPressed(Action::ToggleStats)) {  // SELECT en la Vita, F3 en el PC
            showStats = !showStats;
            if (!showStats) game.setDebugText("");
            input.pressed[static_cast<int>(Action::ToggleStats)] = false;
        }
        const Uint64 now = SDL_GetPerformanceCounter();
        accumulator += now - previous;
        previous = now;
        // Como mucho 3 ticks de recuperación por fotograma: si la máquina no da abasto, el juego va más lento
        // en vez de entrar en una "espiral" de ticks atrasados que hunde los FPS.
        if (accumulator > tickLength * 3) accumulator = tickLength * 3;

        // Cada tick recompone el mapa (como el FixedUpdate del original): en la Vita un tick normal ya se lleva
        // la mitad del fotograma, así que dos seguidos no caben antes del siguiente refresco. Si un tick lento
        // (un paso, una imagen que se carga) deja ticks atrasados, recuperarlos todos haría perder también el
        // fotograma siguiente, y así una y otra vez (al andar sin parar, unos 30 FPS). Por eso solo se hace otro
        // tick en el mismo fotograma si cabe en el presupuesto; si no, el juego va un instante más lento.
        int ticksThisFrame = 0;
        double spentMs = 0, lastTickMs = 0;
        while (accumulator >= tickLength) {
            if (ticksThisFrame > 0 && spentMs + lastTickMs > kTickBudgetMs) {
                accumulator = std::min(accumulator, tickLength);  // como mucho uno pendiente para el siguiente
                break;
            }
            const Uint64 t0 = SDL_GetPerformanceCounter();
            game.update(input);
            const double ms = msBetween(t0, SDL_GetPerformanceCounter(), frequency);
            if (ms > kSpikeMs) logSpike("la logica", ms);
            else prof::take(nullptr);
            stats.updateSum += ms;
            stats.updateMax = std::max(stats.updateMax, ms);
            ++stats.ticks;
            input.consumeEdges();  // las pulsaciones y los clics solo cuentan en el primer tick
            accumulator -= tickLength;
            ++ticksThisFrame;
            spentMs += ms;
            lastTickMs = ms;
            if (game.restartRequested()) return true;
            if (game.quitRequested()) return false;  // "Quit" en un menú
        }

        int warpX = 0, warpY = 0;
        if (game.takePointerWarp(warpX, warpY)) platform.warpPointer(warpX, warpY);
        bool textOn = false;
        if (game.takeTextInputRequest(textOn)) platform.setTextInput(textOn);

        const Uint64 t1 = SDL_GetPerformanceCounter();
        const Image& frame = game.render();
        const Uint64 t2 = SDL_GetPerformanceCounter();
        if (msBetween(t1, t2, frequency) > kSpikeMs) logSpike("el dibujado", msBetween(t1, t2, frequency));
        else prof::take(nullptr);
        platform.present(frame);  // con vsync, espera al refresco de pantalla
        const Uint64 t3 = SDL_GetPerformanceCounter();
        stats.renderSum += msBetween(t1, t2, frequency);
        stats.presentSum += msBetween(t2, t3, frequency);
        ++stats.frames;

        if (t3 - statsStart >= frequency) {
            char text[160];
            const int ticks = std::max(1, stats.ticks), frames = std::max(1, stats.frames);
            const Tenths logic = tenths(stats.updateSum / ticks), peak = tenths(stats.updateMax);
            const Tenths draw = tenths(stats.renderSum / frames), send = tenths(stats.presentSum / frames);
            std::snprintf(text, sizeof(text), "FPS %d\nLOGICA %d.%d MS\nPICO %d.%d MS\nDIBUJO %d.%d MS\nENVIO %d.%d MS",
                          stats.frames, logic.whole, logic.tenth, peak.whole, peak.tenth, draw.whole, draw.tenth,
                          send.whole, send.tenth);
            // Reparto del tick por secciones del dibujado del mapa.
            double sections[MapView::SectionCount];
            game.mapView().takeProfile(sections);
            std::string full = text;
            for (int s = 0; s < MapView::SectionCount; ++s) {
                const Tenths t = tenths(sections[s]);
                char line[48];
                std::snprintf(line, sizeof(line), "\n%s %d.%d", MapView::sectionName(s), t.whole, t.tenth);
                full += line;
            }
            if (showStats) game.setDebugText(full);
            if (options.logStats && ++stats.seconds % 5 == 0) {
                logInfo("Rendimiento: %d fps, logica media %d.%d ms (pico %d.%d), dibujo %d.%d ms, envio %d.%d ms",
                        stats.frames, logic.whole, logic.tenth, peak.whole, peak.tenth, draw.whole, draw.tenth,
                        send.whole, send.tenth);
            }
            const int seconds = stats.seconds;
            stats = Stats();
            stats.seconds = seconds;
            statsStart = t3;
        }
    }
    return false;
}

}  // namespace skald
