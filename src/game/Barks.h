#pragma once

#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "core/Random.h"
#include "core/Text.h"

namespace skald {

// Textos cortos que flotan sobre un personaje y se deshacen ("Locked!", "...", "Picked up: …").
// Equivale a BarkControl del original.
class Barks {
public:
    // addVocalBark (entre comillas, dura más) y addInfoBark/addPositiveBark/addNegativeBark.
    void addVocal(Assets& assets, const Font& font, const std::string& message, Color32 color);
    void add(Assets& assets, const Font& font, const std::string& message, Color32 color, int delay = 0);
    // BarkControl.addInventoryBark (BarkInventory): en (x, y) de la pantalla, con su duración.
    void addAt(Assets& assets, const Font& font, const std::string& message, Color32 color, int x, int y, int life);
    // BarkControl.waitForBarks: algún texto todavía no ha empezado a deshacerse (el combate lo espera).
    bool waitForBarks() const {
        for (const Bark& b : barks_) {
            if (b.life >= b.burnThreshold && b.life >= 1) return true;
        }
        return false;
    }
    void clear() { barks_.clear(); }

    // Avanza un tick (BarkControl.getBarkSprites: separa los textos, los sube y los deshace).
    void tick(Random& random);
    // Dibuja los textos con el origen en la posición dibujada del personaje (esquina inferior izquierda).
    void draw(Image& canvas, int characterX, int characterY) const;
    // Los de la interfaz (GUIControl.bakeOutputTexture): Sprite.ensureSpritePositionOnScreen, sin salirse.
    void drawOnScreen(Image& screen) const;
    bool empty() const { return barks_.empty(); }

private:
    static constexpr int kOriginX = 8;   // new BarkControl(8, 20)
    static constexpr int kOriginY = 20;

    struct Bark {
        Image image;
        int life = 80;  // Mathf.RoundToInt(80 * getPopUpLifeModifer()), "Normal" = 1
        int burnThreshold = 20;
        int x = kOriginX;
        int y = kOriginY;
        int maxY = kOriginY + 15;
        int delay = 0;
    };
    void push(Assets& assets, const Font& font, const std::string& message, Color32 color, int life, int delay = 0);

    std::vector<Bark> barks_;  // el más reciente primero (barks.Insert(0, …))
};

}  // namespace skald
