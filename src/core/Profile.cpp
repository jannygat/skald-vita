#include "core/Profile.h"

namespace skald::prof {

namespace {
double gTotals[Count] = {};
}  // namespace

const char* name(int section) {
    static const char* const kNames[Count] = {"refresh", "interfaz", "texto", "imagenes", "datos", "scripts", "barks", "log",
                                              "mapa", "muneco", "camino", "combate"};
    return section >= 0 && section < Count ? kNames[section] : "?";
}

void add(Section section, double ms) { gTotals[section] += ms; }

void take(double out[Count]) {
    for (int i = 0; i < Count; ++i) {
        if (out) out[i] = gTotals[i];
        gTotals[i] = 0.0;
    }
}

}  // namespace skald::prof
