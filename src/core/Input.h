#pragma once

#include <string>

namespace skald {

// Acciones abstractas del juego. Cada plataforma traduce teclado / mando / botones de la Vita a estas acciones.
enum class Action {
    Up,
    Down,
    Left,
    Right,
    Confirm,         // ✕ / Espacio (A del mando del original)
    Cancel,          // ○ / Esc (B)
    Menu,
    ToggleStats,     // mostrar/ocultar las estadísticas de rendimiento (SELECT / F3)
    Inventory,       // □ / I (X del mando del original): inventario
    CharacterSheet,  // △ / C (Y): ficha de personaje
    FilterPrev,      // cruceta izquierda / Ctrl izq.: filtro anterior del inventario
    FilterNext,      // cruceta derecha / Ctrl der.: filtro siguiente
    TabNext,         // panel trasero (derecha) / Alt der.: pestaña siguiente de la ficha (RB del original)
    TabPrev,         // Alt izq.: pestaña anterior
    NextCharacter,   // panel trasero (izquierda) / N o Q: el siguiente personaje lleva el grupo (LB)
    Spellbook,       // G: grimorio (solo teclado, como en el original)
    Feats,           // F: dotes
    LevelUp,         // L: subir de nivel (lleva a las dotes)
    Journal,         // J / START: diario
    RightTrigger,    // R de la Vita (RB): fuera de las fichas hace de ✕; en ellas, de clic derecho (RT del original)
    QuickSave,       // F5: guardado rápido ("Quick_Save")
    QuickLoad,       // F9: carga rápida
    Highlight,       // Mayús. izq.: resaltar props y personajes al explorar (en la Vita, R mantenido: el RT del original)
    ToggleLight,     // T: encender / apagar la luz (equipar o guardar el farol; R3 en el mando del original)
    Count
};

// Puntero (Input.mousePosition + botones del ratón, o el "ratón virtual" del mando del original).
struct PointerState {
    bool visible = false;  // se ha usado (ratón, stick derecho o pantalla táctil): se dibuja el cursor
    int x = -1, y = -1;    // en píxeles del juego (480x270), con la Y hacia ARRIBA como en Unity
    bool held[2] = {};     // 0 = botón izquierdo, 1 = derecho
    bool pressed[2] = {};  // recién pulsado (se conserva hasta que lo consume un tick)
    bool released[2] = {}; // recién soltado
    int wheel = 0;         // > 0 hacia arriba
};

struct InputState {
    static constexpr int kCount = static_cast<int>(Action::Count);
    bool held[kCount] = {};     // pulsada en este tick
    bool pressed[kCount] = {};  // recién pulsada en este tick
    bool released[kCount] = {}; // recién soltada (SkaldIO.anyKeyUp)
    PointerState pointer;
    // Texto escrito (UTF-8; "\b" = borrar), como SkaldIO.getInputString. En la Vita llega del teclado en pantalla.
    std::string text;
    bool quit = false;

    bool isHeld(Action a) const { return held[static_cast<int>(a)]; }
    bool isPressed(Action a) const { return pressed[static_cast<int>(a)]; }
    bool anyHeld() const {
        for (bool h : held) {
            if (h) return true;
        }
        return false;
    }
    // SkaldIO.anyKeyPressed: alguna tecla o botón del ratón recién pulsado.
    bool anyPressed() const {
        for (bool p : pressed) {
            if (p) return true;
        }
        return pointer.pressed[0] || pointer.pressed[1];
    }
    bool anyReleased() const {
        for (bool r : released) {
            if (r) return true;
        }
        return pointer.released[0] || pointer.released[1];
    }
    // Tras el primer tick que las ve, las pulsaciones dejan de ser "nuevas".
    void consumeEdges() {
        for (int i = 0; i < kCount; ++i) pressed[i] = released[i] = false;
        for (int b = 0; b < 2; ++b) pointer.pressed[b] = pointer.released[b] = false;
        pointer.wheel = 0;
        text.clear();
    }
};

}  // namespace skald
