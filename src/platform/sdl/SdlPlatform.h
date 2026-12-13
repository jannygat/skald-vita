#pragma once

#include <SDL.h>

#include "core/Image.h"
#include "core/Input.h"

namespace skald {

// Ventana, entrada y presentación con SDL2. Es común a PC y Vita (SDL2 tiene port para Vita);
// lo específico de cada una (rutas de datos, tamaño de ventana) lo decide su main().
class SdlPlatform {
public:
    struct Config {
        const char* title = "Skald";
        int windowWidth = 960;
        int windowHeight = 540;
        bool fullscreen = false;
    };

    ~SdlPlatform();

    bool init(const Config& config, int frameWidth, int frameHeight);
    // Lee eventos y rellena las acciones. 'pressed' solo es cierto en el primer tick tras la pulsación.
    void pollInput(InputState& input);
    // Muestra un fotograma con la fila 0 abajo (convención de Unity), escalado en múltiplos enteros.
    void present(const Image& frame);
    // SkaldIO.setVirtualMousePosition: el juego coloca el cursor (al moverse por las opciones con la cruceta).
    void warpPointer(int x, int y);
    // Pide (o deja de pedir) texto: en la Vita abre el teclado en pantalla.
    void setTextInput(bool on);

private:
    // PC: los ajustes "Screen Mode", "Windowed Mode Scale" y "VSync" (DisplaySettings) si han cambiado.
    void applyDisplaySettings();
    void openController(int index);
    SDL_Rect destinationRect() const;
    // Ventana (o pantalla táctil normalizada) -> píxeles del juego con la Y hacia arriba.
    bool windowToGame(float wx, float wy, int& gx, int& gy) const;
    // blocked: el teclado en pantalla está abierto (se sigue el estado de los botones, sin pulsaciones).
    void updatePointer(InputState& input, bool blocked);
    // El teclado del sistema (Vita: sceImeDialog) está en pantalla: los botones y el táctil son suyos.
    bool screenKeyboardShown() const;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    SDL_GameController* controller_ = nullptr;
    SDL_Joystick* joystick_ = nullptr;  // solo en la Vita, si SDL no reconoce el mando como estándar
    int frameWidth_ = 0;
    int frameHeight_ = 0;
    bool appliedFullScreen_ = false, appliedVsync_ = true;  // lo que tiene la ventana ahora
    int appliedScale_ = 2;
    bool previous_[InputState::kCount] = {};

    // Puntero: el ratón del PC o el cursor virtual (stick derecho, L y pantalla táctil).
    float cursorX_ = 240.0f, cursorY_ = 135.0f;  // píxeles del juego, Y hacia arriba
    bool cursorVisible_ = false;
    Uint32 lastPointerUse_ = 0;
    int lastMouseX_ = -100000, lastMouseY_ = -100000;
    bool shoulderLeft_ = false;   // L (gatillo izquierdo del original = botón izquierdo del ratón)
    bool touchDown_ = false;      // dedo en la pantalla frontal
    bool touchRight_ = false;     // la pulsación ya es larga: botón derecho
    Uint32 touchStart_ = 0;
    SDL_FingerID touchFinger_ = 0;
    bool pendingTouchLeft_ = false;  // toque corto: se pulsa y, en la siguiente lectura, se suelta
    bool prevPointer_[2] = {};
    int wheel_ = 0;
    // Panel trasero: 1 = toque a la izquierda, 2 = a la derecha (se entrega como pulsación una vez).
    int rearTap_ = 0;
    // SELECT: corto = guardado rápido, largo = estadísticas.
    bool selectWasDown_ = false, selectLong_ = false;
    Uint32 selectStart_ = 0;
    Uint32 rearStart_ = 0;
    SDL_FingerID rearFinger_ = -1;
};

}  // namespace skald
