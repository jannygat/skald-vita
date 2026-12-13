#include "platform/sdl/SdlPlatform.h"

#include <algorithm>

#include "game/Settings.h"
#include "core/Log.h"

namespace skald {

namespace {
constexpr Sint16 kStickDeadzone = 16000;

void setAction(InputState& input, Action action, bool value) {
    input.held[static_cast<int>(action)] = input.held[static_cast<int>(action)] || value;
}
}  // namespace

SdlPlatform::~SdlPlatform() {
    if (controller_) SDL_GameControllerClose(controller_);
    if (joystick_) SDL_JoystickClose(joystick_);
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool SdlPlatform::init(const Config& config, int frameWidth, int frameHeight) {
    frameWidth_ = frameWidth;
    frameHeight_ = frameHeight;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        logError("SDL_Init: %s", SDL_GetError());
        return false;
    }
    Uint32 flags = SDL_WINDOW_RESIZABLE;
    if (config.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    window_ = SDL_CreateWindow(config.title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, config.windowWidth,
                               config.windowHeight, flags);
    if (!window_) {
        logError("SDL_CreateWindow: %s", SDL_GetError());
        return false;
    }
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, 0);
    if (!renderer_) {
        logError("SDL_CreateRenderer: %s", SDL_GetError());
        return false;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");  // píxeles nítidos al escalar
    // Los toques se leen aparte (SDL_FINGER*): que no se conviertan además en eventos de ratón.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_ShowCursor(SDL_DISABLE);  // el juego dibuja su propio cursor
    // RGBA32 = bytes r,g,b,a en memoria, el mismo layout que Color32.
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, frameWidth, frameHeight);
    if (!texture_) {
        logError("SDL_CreateTexture: %s", SDL_GetError());
        return false;
    }
    // El fotograma es opaco: los píxeles con alfa 0 (fuera del mapa) deben verse negros, sin mezclar.
    SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_NONE);
    for (int i = 0; i < SDL_NumJoysticks() && !controller_; ++i) openController(i);
    // Lo que se ha abierto cuenta como aplicado (aunque venga de la línea de órdenes): solo se cambia si se
    // cambian los ajustes.
    appliedFullScreen_ = settings().display.fullScreen;
    appliedScale_ = settings().display.windowScale;
    appliedVsync_ = settings().display.vsync;
    return true;
}

void SdlPlatform::openController(int index) {
    if (!SDL_IsGameController(index)) {
#ifdef __vita__
        // Por si SDL no tuviera el mapeo de "mando estándar": leeremos los botones de la Vita directamente.
        if (!joystick_) joystick_ = SDL_JoystickOpen(index);
        if (joystick_) logInfo("Mando sin mapeo, usando botones de la Vita: %s", SDL_JoystickName(joystick_));
#endif
        return;
    }
    controller_ = SDL_GameControllerOpen(index);
    if (controller_) logInfo("Mando: %s", SDL_GameControllerName(controller_));
}

bool SdlPlatform::screenKeyboardShown() const {
    return SDL_IsScreenKeyboardShown(window_) == SDL_TRUE;
}

void SdlPlatform::pollInput(InputState& input) {
    // En la Vita, el teclado en pantalla no se queda los botones ni el táctil: el juego los seguiría viendo y cada ✕
    // con el que se elige una letra sería también un "Continue". Mientras está abierto (o se cierra en esta
    // lectura), no cuentan.
    const bool keyboardBefore = screenKeyboardShown();
    bool enterKey = false;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) input.quit = true;
        if (event.type == SDL_TEXTINPUT) input.text += event.text.text;  // teclado o teclado en pantalla (Vita)
        if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_BACKSPACE) input.text += "\b";
        // El Intro del teclado de la Vita se pulsa y se suelta en la misma lectura (no se vería en el estado).
        if (event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_RETURN && !event.key.repeat) enterKey = true;
        if (event.type == SDL_MOUSEWHEEL && event.wheel.which != SDL_TOUCH_MOUSEID) wheel_ += event.wheel.y;
        const bool touchBlocked = keyboardBefore || screenKeyboardShown();
        // Pantalla táctil frontal (en la Vita el panel 0; el trasero, 1, aún no se usa).
        if (event.type == SDL_FINGERDOWN && event.tfinger.touchId == 0 && !touchDown_ && !touchBlocked) {
            int gx = 0, gy = 0;
            if (windowToGame(event.tfinger.x, event.tfinger.y, gx, gy)) {
                touchDown_ = true;
                touchRight_ = false;
                touchFinger_ = event.tfinger.fingerId;
                touchStart_ = SDL_GetTicks();
                cursorX_ = static_cast<float>(gx);
                cursorY_ = static_cast<float>(gy);
                cursorVisible_ = true;
                lastPointerUse_ = touchStart_;
            }
        }
        if (event.type == SDL_FINGERMOTION && touchDown_ && event.tfinger.fingerId == touchFinger_) {
            int gx = 0, gy = 0;
            if (windowToGame(event.tfinger.x, event.tfinger.y, gx, gy)) {
                cursorX_ = static_cast<float>(gx);
                cursorY_ = static_cast<float>(gy);
                lastPointerUse_ = SDL_GetTicks();
            }
        }
        // Panel trasero: un toque corto (menos de medio segundo) en la mitad derecha o izquierda.
        if (event.type == SDL_FINGERDOWN && event.tfinger.touchId == 1 && !touchBlocked) {
            rearStart_ = SDL_GetTicks();
            rearFinger_ = event.tfinger.fingerId;
        }
        if (event.type == SDL_FINGERUP && event.tfinger.touchId == 1 && event.tfinger.fingerId == rearFinger_ &&
            SDL_GetTicks() - rearStart_ < 500 && !touchBlocked) {
            rearTap_ = event.tfinger.x >= 0.5f ? 2 : 1;
        }
        if (event.type == SDL_FINGERUP && touchDown_ && event.tfinger.fingerId == touchFinger_) {
            touchDown_ = false;
            if (!touchRight_ && !touchBlocked) pendingTouchLeft_ = true;  // toque corto = clic izquierdo
            touchRight_ = false;
            lastPointerUse_ = SDL_GetTicks();
        }
        if (event.type == SDL_CONTROLLERDEVICEADDED && !controller_) openController(event.cdevice.which);
        if (event.type == SDL_CONTROLLERDEVICEREMOVED && controller_ &&
            event.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_))) {
            SDL_GameControllerClose(controller_);
            controller_ = nullptr;
        }
    }

    std::fill(std::begin(input.held), std::end(input.held), false);
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    setAction(input, Action::Up, keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]);
    setAction(input, Action::Down, keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]);
    setAction(input, Action::Left, keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]);
    setAction(input, Action::Right, keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]);
    setAction(input, Action::Confirm, keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_SPACE]);
    setAction(input, Action::Cancel, keys[SDL_SCANCODE_ESCAPE] || keys[SDL_SCANCODE_BACKSPACE]);
    setAction(input, Action::Menu, keys[SDL_SCANCODE_TAB]);
    setAction(input, Action::ToggleStats, keys[SDL_SCANCODE_F3]);
    setAction(input, Action::Inventory, keys[SDL_SCANCODE_I] || keys[SDL_SCANCODE_E]);
    setAction(input, Action::CharacterSheet, keys[SDL_SCANCODE_C]);
    setAction(input, Action::FilterPrev, keys[SDL_SCANCODE_LCTRL]);
    setAction(input, Action::FilterNext, keys[SDL_SCANCODE_RCTRL]);
    setAction(input, Action::TabNext, keys[SDL_SCANCODE_RALT]);
    setAction(input, Action::TabPrev, keys[SDL_SCANCODE_LALT]);
    setAction(input, Action::NextCharacter, keys[SDL_SCANCODE_N] || keys[SDL_SCANCODE_Q]);
    setAction(input, Action::Spellbook, keys[SDL_SCANCODE_G]);
    setAction(input, Action::Feats, keys[SDL_SCANCODE_F]);
    setAction(input, Action::LevelUp, keys[SDL_SCANCODE_L]);
    setAction(input, Action::Journal, keys[SDL_SCANCODE_J]);
    setAction(input, Action::QuickSave, keys[SDL_SCANCODE_F5]);
    setAction(input, Action::QuickLoad, keys[SDL_SCANCODE_F9]);
    setAction(input, Action::Highlight, keys[SDL_SCANCODE_LSHIFT]);
    setAction(input, Action::ToggleLight, keys[SDL_SCANCODE_T]);
    // Panel trasero de la Vita: un toque (que dura poco) a la derecha o a la izquierda.
    setAction(input, Action::TabNext, rearTap_ == 2);
    setAction(input, Action::NextCharacter, rearTap_ == 1);
    rearTap_ = 0;

    bool selectDown = false;  // Back del mando / SELECT de la Vita
    if (controller_) {
        auto button = [&](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(controller_, b) != 0; };
        const Sint16 lx = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX);
        const Sint16 ly = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY);
        setAction(input, Action::Up, button(SDL_CONTROLLER_BUTTON_DPAD_UP) || ly < -kStickDeadzone);
        setAction(input, Action::Down, button(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ly > kStickDeadzone);
        setAction(input, Action::Left, button(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || lx < -kStickDeadzone);
        setAction(input, Action::Right, button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || lx > kStickDeadzone);
        // A (✕ en la Vita) o el gatillo derecho, como dicen los tutoriales para mando ("RIGHT TRIGGER").
        setAction(input, Action::Confirm, button(SDL_CONTROLLER_BUTTON_A));
        setAction(input, Action::RightTrigger, button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER));
        setAction(input, Action::Cancel, button(SDL_CONTROLLER_BUTTON_B));
        setAction(input, Action::Menu, button(SDL_CONTROLLER_BUTTON_START));
        selectDown = selectDown || button(SDL_CONTROLLER_BUTTON_BACK);  // SELECT en la Vita
        setAction(input, Action::Inventory, button(SDL_CONTROLLER_BUTTON_X));       // □ en la Vita
        setAction(input, Action::CharacterSheet, button(SDL_CONTROLLER_BUTTON_Y));  // △ en la Vita
        setAction(input, Action::FilterPrev, button(SDL_CONTROLLER_BUTTON_DPAD_LEFT));
        setAction(input, Action::FilterNext, button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
    }
#ifdef __vita__
    if (joystick_ && !controller_) {
        // Orden de botones del joystick de SDL en la Vita.
        enum { Triangle = 0, Circle = 1, Cross = 2, Square = 3, L = 4, R = 5, Down = 6, Left = 7, Up = 8, Right = 9,
               Select = 10, Start = 11 };
        auto button = [&](int b) { return SDL_JoystickGetButton(joystick_, b) != 0; };
        const Sint16 lx = SDL_JoystickGetAxis(joystick_, 0);
        const Sint16 ly = SDL_JoystickGetAxis(joystick_, 1);
        setAction(input, Action::Up, button(Up) || ly < -kStickDeadzone);
        setAction(input, Action::Down, button(Down) || ly > kStickDeadzone);
        setAction(input, Action::Left, button(Left) || lx < -kStickDeadzone);
        setAction(input, Action::Right, button(Right) || lx > kStickDeadzone);
        setAction(input, Action::Confirm, button(Cross));
        setAction(input, Action::RightTrigger, button(R));
        setAction(input, Action::Cancel, button(Circle));
        setAction(input, Action::Menu, button(Start));
        selectDown = selectDown || button(Select);
        setAction(input, Action::Inventory, button(Square));
        setAction(input, Action::CharacterSheet, button(Triangle));
        setAction(input, Action::FilterPrev, button(Left));
        setAction(input, Action::FilterNext, button(Right));
    }
#endif
    // SELECT: al soltarlo tras una pulsación corta = guardado rápido (el botón Back del mando del original);
    // mantenido un segundo = las estadísticas de rendimiento (del port; en el PC también F3).
    const Uint32 now = SDL_GetTicks();
    if (selectDown && !selectWasDown_) {
        selectStart_ = now;
        selectLong_ = false;
    }
    if (selectDown && !selectLong_ && now - selectStart_ >= 1000) {
        selectLong_ = true;
        setAction(input, Action::ToggleStats, true);
    }
    if (!selectDown && selectWasDown_ && !selectLong_) setAction(input, Action::QuickSave, true);
    selectWasDown_ = selectDown;

    // Una pulsación se conserva hasta que un tick la consume (el bucle borra 'pressed' tras el primer tick):
    // así no se pierde si en este fotograma no toca ningún tick. Con el teclado en pantalla se sigue el estado
    // de los botones sin dar pulsaciones: el ✕ que lo cierra no cuenta otra vez al volver al juego.
    const bool blocked = keyboardBefore || screenKeyboardShown();
    for (int i = 0; i < InputState::kCount; ++i) {
        if (!blocked) {
            input.pressed[i] = input.pressed[i] || (input.held[i] && !previous_[i]);
            input.released[i] = input.released[i] || (!input.held[i] && previous_[i]);
        }
        previous_[i] = input.held[i];
        if (blocked) input.held[i] = false;
    }
    if (enterKey) input.pressed[static_cast<int>(Action::Confirm)] = true;
    updatePointer(input, blocked);
}

bool SdlPlatform::windowToGame(float nx, float ny, int& gx, int& gy) const {
    // nx, ny normalizados (0-1) sobre la superficie de salida, como los de la pantalla táctil.
    int outW = 0, outH = 0;
    SDL_GetRendererOutputSize(renderer_, &outW, &outH);
    const SDL_Rect dst = destinationRect();
    if (dst.w <= 0 || dst.h <= 0) return false;
    const float px = nx * static_cast<float>(outW), py = ny * static_cast<float>(outH);
    const int x = static_cast<int>((px - static_cast<float>(dst.x)) * static_cast<float>(frameWidth_) / static_cast<float>(dst.w));
    const int yDown = static_cast<int>((py - static_cast<float>(dst.y)) * static_cast<float>(frameHeight_) / static_cast<float>(dst.h));
    gx = std::clamp(x, 0, frameWidth_ - 1);
    gy = std::clamp(frameHeight_ - 1 - yDown, 0, frameHeight_ - 1);
    return true;
}

void SdlPlatform::setTextInput(bool on) {
    // En la Vita, SDL_StartTextInput abre el teclado en pantalla del sistema (sceImeDialog).
    if (on) SDL_StartTextInput();
    else SDL_StopTextInput();
}

void SdlPlatform::warpPointer(int x, int y) {
    cursorX_ = static_cast<float>(std::clamp(x, 0, frameWidth_ - 1));
    cursorY_ = static_cast<float>(std::clamp(y, 0, frameHeight_ - 1));
    cursorVisible_ = true;
    lastPointerUse_ = SDL_GetTicks();
}

void SdlPlatform::updatePointer(InputState& input, bool blocked) {
    const Uint32 now = SDL_GetTicks();
    bool held[2] = {false, false};

    // Ratón del PC: si se mueve, el cursor va donde esté.
    int mx = 0, my = 0;
    const Uint32 mouseButtons = SDL_GetMouseState(&mx, &my);
    if (mx != lastMouseX_ || my != lastMouseY_) {
        if (lastMouseX_ != -100000) {
            int winW = 0, winH = 0;
            SDL_GetWindowSize(window_, &winW, &winH);
            int gx = 0, gy = 0;
            if (winW > 0 && winH > 0 &&
                windowToGame(static_cast<float>(mx) / static_cast<float>(winW), static_cast<float>(my) / static_cast<float>(winH), gx, gy)) {
                cursorX_ = static_cast<float>(gx);
                cursorY_ = static_cast<float>(gy);
                cursorVisible_ = true;
                lastPointerUse_ = now;
            }
        }
        lastMouseX_ = mx;
        lastMouseY_ = my;
    }
    if (mouseButtons & SDL_BUTTON(SDL_BUTTON_LEFT)) held[0] = true;
    if (mouseButtons & SDL_BUTTON(SDL_BUTTON_RIGHT)) held[1] = true;

    // Stick derecho: mueve el cursor virtual (SkaldIO.updateMousePosition; sensibilidad del original: 3 px por tick).
    Sint16 rx = 0, ry = 0;
    bool l = false;
    if (controller_) {
        rx = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTX);
        ry = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY);
        l = SDL_GameControllerGetButton(controller_, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
        // Mandos con gatillos (PC): el izquierdo es el botón izquierdo del ratón y el derecho, el derecho.
        if (SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) l = true;
        if (SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) held[1] = true;
    }
#ifdef __vita__
    else if (joystick_) {
        rx = SDL_JoystickGetAxis(joystick_, 2);
        ry = SDL_JoystickGetAxis(joystick_, 3);
        l = SDL_JoystickGetButton(joystick_, 4) != 0;
    }
#endif
    constexpr int kDeadzone = 8000;
    if (!blocked && (rx > kDeadzone || rx < -kDeadzone || ry > kDeadzone || ry < -kDeadzone)) {
        auto speed = [](Sint16 v) {  // SkaldIO.updateMousePosition
            const float f = static_cast<float>(v) / 32767.0f;
            // GamePlaySettings.getControllerSensitivity: 3 px a fondo por defecto; más preciso con poco recorrido.
            return settings().gameplay.controllerSensitivityValue() * f * (0.4f + 0.6f * (f < 0 ? -f : f));
        };
        cursorX_ = std::clamp(cursorX_ + speed(rx), 0.0f, static_cast<float>(frameWidth_ - 1));
        cursorY_ = std::clamp(cursorY_ - speed(ry), 0.0f, static_cast<float>(frameHeight_ - 1));
        cursorVisible_ = true;
        lastPointerUse_ = now;
    }
    if (l) {
        held[0] = true;
        if (!shoulderLeft_) lastPointerUse_ = now;
    }
    shoulderLeft_ = l;

    // Pantalla táctil: un toque es un clic izquierdo; mantener medio segundo, el derecho ("examinar").
    if (touchDown_ && !touchRight_ && now - touchStart_ >= 500) touchRight_ = true;
    if (touchDown_ && touchRight_) held[1] = true;
    if (pendingTouchLeft_) {
        // El toque corto se entrega como pulsación ahora y suelta en la lectura siguiente: la interfaz del
        // original no cuenta un clic si se pulsa y se suelta en el mismo tick.
        held[0] = true;
        if (prevPointer_[0]) pendingTouchLeft_ = false;
    }

    // En la Vita el cursor se esconde a los 4 segundos sin usarlo (en el PC lo controla el ratón).
#ifdef __vita__
    if (cursorVisible_ && !touchDown_ && !held[0] && !held[1] && now - lastPointerUse_ > 4000) cursorVisible_ = false;
#endif

    PointerState& p = input.pointer;
    p.visible = cursorVisible_;
    p.x = cursorVisible_ ? static_cast<int>(cursorX_) : -1;
    p.y = cursorVisible_ ? static_cast<int>(cursorY_) : -1;
    for (int b = 0; b < 2; ++b) {
        p.held[b] = held[b] && !blocked;
        if (!blocked) {
            p.pressed[b] = p.pressed[b] || (held[b] && !prevPointer_[b]);
            p.released[b] = p.released[b] || (!held[b] && prevPointer_[b]);
        }
        prevPointer_[b] = held[b];
    }
    p.wheel += wheel_;
    wheel_ = 0;
}

SDL_Rect SdlPlatform::destinationRect() const {
    int outW = 0, outH = 0;
    SDL_GetRendererOutputSize(renderer_, &outW, &outH);
    // Escala entera más grande que quepa (en Vita 960x544 -> x2, con 2 px de borde arriba y abajo).
    const int scale = std::max(1, std::min(outW / frameWidth_, outH / frameHeight_));
    SDL_Rect rect{0, 0, frameWidth_ * scale, frameHeight_ * scale};
    rect.x = (outW - rect.w) / 2;
    rect.y = (outH - rect.h) / 2;
    return rect;
}

void SdlPlatform::applyDisplaySettings() {
#ifndef __vita__
    const Settings::Display& d = settings().display;
    if (d.fullScreen != appliedFullScreen_) {  // ScreenControl.swapScreenMode
        appliedFullScreen_ = d.fullScreen;
        SDL_SetWindowFullscreen(window_, d.fullScreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        if (!d.fullScreen) appliedScale_ = 0;  // al volver a la ventana, su escala
    }
    if (!d.fullScreen && d.windowScale != appliedScale_) {  // ScreenControl.enforceResolution
        appliedScale_ = d.windowScale;
        SDL_SetWindowSize(window_, frameWidth_ * d.windowScale, frameHeight_ * d.windowScale);
        SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    if (d.vsync != appliedVsync_) {  // ScreenControl.toggleVsync
        appliedVsync_ = d.vsync;
        SDL_RenderSetVSync(renderer_, d.vsync ? 1 : 0);
    }
#endif
}

void SdlPlatform::present(const Image& frame) {
    applyDisplaySettings();
    SDL_UpdateTexture(texture_, nullptr, frame.data(), frame.width() * static_cast<int>(sizeof(Color32)));
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    const SDL_Rect dst = destinationRect();
    // La imagen tiene la fila 0 abajo: SDL la invierte al copiarla, sin coste extra.
    SDL_RenderCopyEx(renderer_, texture_, nullptr, &dst, 0.0, nullptr, SDL_FLIP_VERTICAL);
    SDL_RenderPresent(renderer_);
}

}  // namespace skald
