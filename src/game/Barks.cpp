#include "game/Barks.h"

#include <cmath>

#include "core/Profile.h"
#include "game/ItemIcons.h"
#include "game/Settings.h"

namespace skald {

namespace {

// TextureTools.burnAwayPixels: borra píxeles al azar, con saltos de 1 a degree*total.
void burnAwayPixels(Image& image, float degree, Random& random) {
    const int count = image.width() * image.height();
    if (count == 0) return;
    const int maxExclusive = static_cast<int>(std::nearbyint(degree * static_cast<float>(count)));
    Color32* px = image.data();
    for (int i = random.range(1, maxExclusive); i < count; i += random.range(1, maxExclusive)) px[i].a = 0;
}

}  // namespace

void Barks::push(Assets& assets, const Font& font, const std::string& message, Color32 color, int life, int delay) {
    if (message.empty()) return;
    prof::Scope profile(prof::Barks);
    Bark bark;
    bark.image = bakeFancyString(assets, font, message, color);
    bark.life = life;
    bark.delay = delay;
    barks_.insert(barks_.begin(), std::move(bark));
}

void Barks::addAt(Assets& assets, const Font& font, const std::string& message, Color32 color, int x, int y, int life) {
    push(assets, font, message, color, life);
    if (message.empty()) return;
    Bark& bark = barks_.front();
    bark.x = x;
    bark.y = y;
    bark.maxY = y + 15;
}

void Barks::addVocal(Assets& assets, const Font& font, const std::string& message, Color32 color) {
    if (message.empty()) return;
    const std::string quoted = "\"" + message + "\"";
    push(assets, font, quoted, color, 100 + static_cast<int>(quoted.size()));  // BarkLong
}

void Barks::add(Assets& assets, const Font& font, const std::string& message, Color32 color, int delay) {
    // Bark: 80 ticks por el ajuste "Combat Pop-Up Length" (BarkLong no lo usa).
    push(assets, font, message, color, static_cast<int>(std::nearbyint(80.0f * settings().gameplay.popUpLifeModifier())), delay);
}

void Barks::tick(Random& random) {
    // removeBarkOverlap: cada texto empuja hacia arriba al siguiente (más antiguo) si se solapan.
    for (size_t i = 0; i + 1 < barks_.size(); ++i) {
        Bark& a = barks_[i];
        Bark& b = barks_[i + 1];
        const int ah = a.image.height(), bh = b.image.height();
        const bool overlap = a.y == b.y || (a.y >= b.y && a.y <= b.y + bh) || (a.y + ah >= b.y && a.y + ah <= b.y + bh);
        if (overlap || b.y <= a.y) b.y = a.y + ah;
    }
    for (Bark& bark : barks_) {  // Bark.update
        if (bark.delay > 0) {
            --bark.delay;
        } else {
            --bark.life;
            if (bark.y < bark.maxY) ++bark.y;
        }
        if (bark.life < bark.burnThreshold) burnAwayPixels(bark.image, 0.1f, random);
    }
    for (size_t i = 0; i < barks_.size();) {
        if (barks_[i].life < 1) barks_.erase(barks_.begin() + static_cast<long>(i));
        else ++i;
    }
}

void Barks::draw(Image& canvas, int characterX, int characterY) const {
    for (const Bark& bark : barks_) {
        if (bark.delay > 0) continue;
        bark.image.drawOnto(canvas, characterX + bark.x - bark.image.width() / 2, characterY + bark.y);
    }
}

void Barks::drawOnScreen(Image& screen) const {
    for (const Bark& bark : barks_) {
        if (bark.delay > 0) continue;
        const int w = bark.image.width(), h = bark.image.height();
        int x = bark.x - w / 2, y = bark.y;
        if (x < 0) x = 0;
        else if (x + w > screen.width()) x = screen.width() - w;
        if (y < 0) y = 0;
        else if (y + h > screen.height()) y = screen.height() - h;
        bark.image.drawOnto(screen, x, y);
    }
}

}  // namespace skald
