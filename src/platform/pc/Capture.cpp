#include "platform/pc/Capture.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb/stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "core/Log.h"
#include "core/Profile.h"

namespace skald {

namespace {

constexpr int kTicksPerMove = 24;  // de sobra para el reloj de paso (8) y el desplazamiento (8)

bool savePng(const Image& frame, const std::string& path, int scale) {
    const int w = frame.width() * scale, h = frame.height() * scale;
    std::vector<unsigned char> rgba(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        // PNG: primera fila arriba; Image: fila 0 abajo.
        const int srcY = frame.height() - 1 - y / scale;
        for (int x = 0; x < w; ++x) {
            const Color32& c = frame.at(x / scale, srcY);
            unsigned char* p = &rgba[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = c.r;
            p[1] = c.g;
            p[2] = c.b;
            p[3] = 255;
        }
    }
    return stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4) != 0;
}

}  // namespace

int dumpLeaderModel(Game& game, const std::string& pngPath) {
    CharacterModel* model = game.leaderModel();
    if (!model) {
        logError("No hay modelo por piezas del líder (faltan data/codigo/*)");
        return 1;
    }
    // Fotogramas de interés: rebote (0-3), reposo básico (4-7), reposo sencillo (50-53) y mapa del mundo (104-107).
    const int frames[] = {0, 1, 2, 3, 4, 5, 6, 7, 50, 51, 52, 53, 104, 105, 106, 107};
    const int count = static_cast<int>(sizeof(frames) / sizeof(frames[0]));
    constexpr int kSize = CharacterModel::kFrameSize;
    Image strip(kSize * count, kSize * 2);
    strip.clear(Color32{40, 40, 60, 255});
    for (int i = 0; i < count; ++i) {
        const bool overland = frames[i] >= 104;
        if (const Image* right = model->frame(frames[i], true, overland)) right->drawOnto(strip, i * kSize, kSize);
        if (const Image* left = model->frame(frames[i], false, overland)) left->drawOnto(strip, i * kSize, 0);
    }
    if (!savePng(strip, pngPath, 4)) return 1;
    logInfo("Modelo volcado en %s (fila de arriba: mirando a la derecha)", pngPath.c_str());
    return 0;
}

int runCapture(Game& game, const std::string& moves, const std::string& pngPath, int settleTicks) {
    double moveTotal = 0.0, moveMax = 0.0;
    struct SlowTick {
        double ms;
        size_t pos;
        std::string detail;
    };
    std::vector<SlowTick> slow;  // los ticks más lentos (para buscar tirones)
    double sectionSums[prof::Count] = {};
    double mapSums[MapView::SectionCount] = {};
    std::string maxDetail;
    char maxMove = ' ';
    int moveTicks = 0;
    InputState idle;
    // Puntero simulado: "@x,y" lo coloca (píxeles de pantalla, Y hacia abajo); 'K' clic izquierdo, 'J' derecho.
    PointerState pointer;
    for (size_t pos = 0; pos < moves.size(); ++pos) {
        const char m = moves[pos];
        InputState input;
        Action action = Action::Count;
        int click = -1;
        std::string typed;  // "$texto;": se escribe ese texto en un tick; "%texto;": además, ✕ (teclado de la Vita)
        if (m == '%') action = Action::Confirm;
        if (m == '$' || m == '%') {
            const size_t end = moves.find(';', pos);
            typed = moves.substr(pos + 1, end == std::string::npos ? std::string::npos : end - pos - 1);
            pos = end == std::string::npos ? moves.size() : end;
        }
        switch (m) {
            case 'U': action = Action::Up; break;
            case 'D': action = Action::Down; break;
            case 'L': action = Action::Left; break;
            case 'R': action = Action::Right; break;
            case 'X': action = Action::Confirm; break;  // ✕ / Espacio: interactuar
            case 'B': action = Action::Cancel; break;   // ○ / Esc
            case 'I': action = Action::Inventory; break;
            case 'T': action = Action::CharacterSheet; break;
            case '<': action = Action::FilterPrev; break;
            case '>': action = Action::FilterNext; break;
            case 'N': action = Action::NextCharacter; break;
            case ']': action = Action::TabNext; break;
            case '[': action = Action::TabPrev; break;
            case 'F': action = Action::Feats; break;
            case 'G': action = Action::Spellbook; break;
            case '!': action = Action::QuickSave; break;  // F5: guardado rápido
            case 'O': action = Action::ToggleLight; break;  // T: encender / apagar la luz
            case 'K': click = 0; break;
            case 'J': click = 1; break;
            case '@': {
                int x = 0, y = 0, used = 0;
                if (std::sscanf(moves.c_str() + pos + 1, "%d,%d%n", &x, &y, &used) == 2) {
                    pointer.visible = true;
                    pointer.x = x;
                    pointer.y = Game::kScreenHeight - 1 - y;
                    pos += static_cast<size_t>(used);
                }
                break;
            }
            default: break;
        }
        // Tras cambiar de mapa hay que esperar a que se abra la cortina (como el jugador).
        idle.pointer = pointer;
        for (int wait = 0; wait < 120 && !game.mapView().isMapReady(); ++wait) game.update(idle);
        for (int t = 0; t < kTicksPerMove; ++t) {
            input = InputState();
            input.pointer = pointer;
            if (action != Action::Count) {
                input.held[static_cast<int>(action)] = (t == 0);
                input.pressed[static_cast<int>(action)] = (t == 0);
                input.released[static_cast<int>(action)] = (t == 1);
            }
            if (t == 0) input.text = typed;
            if (click >= 0) {  // pulsado 4 ticks y suelto
                input.pointer.held[click] = t < 4;
                input.pointer.pressed[click] = t == 0;
                input.pointer.released[click] = t == 4;
            }
            const auto t0 = std::chrono::steady_clock::now();
            game.update(input);
            int warpX = 0, warpY = 0;  // el juego coloca el cursor (cruceta en las fichas)
            if (game.takePointerWarp(warpX, warpY)) {
                pointer.visible = true;
                pointer.x = warpX;
                pointer.y = warpY;
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            double sections[prof::Count];
            prof::take(sections);
            moveTotal += ms;
            {
                std::string detail;
                for (int i = 0; i < prof::Count; ++i) {
                    if (sections[i] < 0.005) continue;
                    char part[48];
                    std::snprintf(part, sizeof(part), " %s %.3f", prof::name(i), sections[i]);
                    detail += part;
                }
                double mapParts[MapView::SectionCount];
                game.mapView().takeProfile(mapParts);
                for (int i = 0; i < prof::Count; ++i) sectionSums[i] += sections[i];
                for (int i = 0; i < MapView::SectionCount; ++i) mapSums[i] += mapParts[i];
                for (int i = 0; i < MapView::SectionCount; ++i) {
                    if (mapParts[i] < 0.02) continue;
                    char part[48];
                    std::snprintf(part, sizeof(part), " [%s %.3f]", MapView::sectionName(i), mapParts[i]);
                    detail += part;
                }
                slow.push_back({ms, pos, detail});
                std::sort(slow.begin(), slow.end(), [](const SlowTick& a, const SlowTick& b) { return a.ms > b.ms; });
                if (slow.size() > 15) slow.pop_back();
            }
            if (ms > moveMax) {  // reparto del tick más lento, para saber de dónde vienen los tirones
                moveMax = ms;
                maxDetail.clear();
                for (int i = 0; i < prof::Count; ++i) {
                    if (sections[i] < 0.01) continue;
                    char part[48];
                    std::snprintf(part, sizeof(part), " %s %.3f", prof::name(i), sections[i]);
                    maxDetail += part;
                }
                maxMove = m;
            }
            ++moveTicks;
        }
    }
    if (moveTicks > 0) {
        for (const SlowTick& t : slow) logInfo("  LENTO %.3f ms (orden %d '%c'):%s", t.ms, static_cast<int>(t.pos), moves[t.pos], t.detail.c_str());
        // Reparto medio por orden de --mover (por paso, si cada orden es un paso).
        std::string perMove;
        const double orders = moves.empty() ? 1.0 : static_cast<double>(moves.size());
        for (int i = 0; i < prof::Count; ++i) {
            if (sectionSums[i] / orders < 0.001) continue;
            char part[48];
            std::snprintf(part, sizeof(part), " %s %.3f", prof::name(i), sectionSums[i] / orders);
            perMove += part;
        }
        for (int i = 0; i < MapView::SectionCount; ++i) {
            char part[48];
            std::snprintf(part, sizeof(part), " [%s %.3f]", MapView::sectionName(i), mapSums[i] / orders);
            perMove += part;
        }
        logInfo("  POR ORDEN (ms, suma de sus %d ticks):%s", kTicksPerMove, perMove.c_str());
        logInfo("Andando: tick medio %.3f ms, tick maximo %.3f ms (%d ticks)", moveTotal / moveTicks, moveMax, moveTicks);
        logInfo("  tick mas lento (orden '%c'):%s", maxMove, maxDetail.c_str());
    }
    for (int t = 0; t < settleTicks; ++t) game.update(idle);
    // Registro de combate (sin etiquetas de color), para revisar las tiradas.
    for (const CombatLog::Entry& e : game.combatLogEntries().entries()) {
        std::string text;
        bool tag = false;
        for (char ch : e.name + " | " + e.content) {
            if (ch == '<') tag = true;
            else if (ch == '>') tag = false;
            else if (!tag) text += ch == '\n' ? ' ' : ch;
        }
        logInfo("  COMBATE: %s", text.c_str());
    }

    // La captura se guarda antes de las medidas, para poder fotografiar transiciones a medias (--esperar).
    if (!savePng(game.render(), pngPath, 2)) {
        logError("No se pudo escribir %s", pngPath.c_str());
        return 1;
    }
    logInfo("Captura guardada en %s (grupo en %d,%d)", pngPath.c_str(), game.party().tileX(), game.party().tileY());
    if (game.hasMap()) {  // PNJ cercanos (depuración)
        Map& map = game.map();
        for (int y = game.party().tileY() - 12; y <= game.party().tileY() + 12; ++y) {
            for (int x = game.party().tileX() - 14; x <= game.party().tileX() + 14; ++x) {
                for (Party* p : {map.partyRaw(x, y), map.deadParty(x, y)}) {
                    if (!p || p->isPC() || p->isEmpty()) continue;
                    Character& c = *p->current();
                    logInfo("  PNJ %s en %d,%d: %s%s%s%s casilla %s", c.id().c_str(), x, y, c.isDead() ? "muerto " : "",
                            c.isHostile() ? "hostil " : "", c.isAlert() ? "alerta " : "", c.isSpotted() ? "visto" : "no visto",
                            map.state(x, y).spotted ? "vista" : (map.state(x, y).spottedOnce ? "recordada" : "en niebla"));
                }
            }
        }
    }
    if (!game.hasMap()) {  // (creación de personaje: sin mapa que medir)
        for (int i = 0; i < 300; ++i) {
            game.update(idle);
            game.render();
        }
        return 0;
    }

    // Medida aproximada del coste de dibujar un fotograma (referencia para la Vita).
    constexpr int kBenchFrames = 300;
    double sections[MapView::SectionCount];
    game.mapView().takeProfile(sections);  // reinicia los contadores
    prof::take(nullptr);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kBenchFrames; ++i) {
        game.update(idle);
        game.render();
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    logInfo("Tiempo medio por fotograma (update + render): %.3f ms", ms / kBenchFrames);
    double other[prof::Count];
    prof::take(other);
    std::string parts;
    for (int s = 0; s < prof::Count; ++s) {
        if (other[s] / kBenchFrames < 0.001) continue;
        char buf[64];
        std::snprintf(buf, sizeof buf, " %s %.3f", prof::name(s), other[s] / kBenchFrames);
        parts += buf;
    }
    logInfo("  por secciones (ms por fotograma):%s", parts.c_str());
    game.mapView().takeProfile(sections);
    for (int s = 0; s < MapView::SectionCount; ++s) {
        logInfo("  %-10s %.3f ms", MapView::sectionName(s), sections[s]);
    }

    // Coste de recalcular visión, luz, niebla y terreno al dar un paso (MapView::refresh).
    if (!game.hasMap()) return 0;  // en la creación de personaje aún no hay mapa
    constexpr int kBenchRefresh = 100;
    const auto startRefresh = std::chrono::steady_clock::now();
    for (int i = 0; i < kBenchRefresh; ++i) game.mapView().refresh(game.map(), game.party());
    const double msRefresh =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startRefresh).count();
    logInfo("Tiempo medio por paso (refresh): %.3f ms", msRefresh / kBenchRefresh);
    // De eso, la parte de lógica: visión, luz y niebla de las casillas (Map.updateDrawLogic).
    const auto startLogic = std::chrono::steady_clock::now();
    for (int i = 0; i < kBenchRefresh; ++i) {
        game.map().updateDrawOverlay(game.party().tileX(), game.party().tileY());
        game.map().updateDrawLogic(game.party().tileX(), game.party().tileY(), game.mapView().viewportX(),
                                   game.mapView().viewportY());
    }
    const double msLogic = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startLogic).count();
    logInfo("  de ello, vision y luz: %.3f ms", msLogic / kBenchRefresh);
    return 0;
}

}  // namespace skald
