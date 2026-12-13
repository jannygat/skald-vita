#pragma once

#include <chrono>

namespace skald::prof {

// Medidor por secciones para encontrar "tirones" (ticks lentos): cada sección acumula su tiempo durante el
// tick y el bucle principal lo lee al acabar. Las secciones pueden anidarse (los tiempos son inclusivos).
enum Section { Refresh, Gui, TextLayout, ImageLoad, DataLoad, Script, Barks, LogWrite, MapDraw, Model, Path, Combat, Count };

const char* name(int section);
void add(Section section, double ms);
// Copia los tiempos acumulados desde la última llamada (en ms) y los pone a cero ('out' puede ser nulo).
void take(double out[Count]);

class Scope {
public:
    explicit Scope(Section section) : section_(section), start_(std::chrono::steady_clock::now()) {}
    ~Scope() { add(section_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count()); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    Section section_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace skald::prof
