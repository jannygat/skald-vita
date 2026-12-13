#include "game/MenuBackground.h"

#include "core/Random.h"

namespace skald {

namespace {
constexpr int kLogoX = 49, kLogoTop = 246;  // Logo.setPosition(49, 246)
Random& rnd() { return visualRandom(); }
}  // namespace

MenuBackground::MenuBackground(Assets& assets, const GameData& data, const EffectColors& colors)
    : assets_(assets), data_(data), colors_(colors), parallax_(assets, colors), output_(480, 270) {
    // IntroBackgroundParallaxControl
    parallax_.setBasePath("BackgroundParallax");
    parallax_.addLayer("Sky", 0, 0);
    parallax_.addLayer("Mountains", 2, 1);
    parallax_.addFogLayer(8, 2, 40);
    parallax_.addRainLayer("Characters", 8, 2);
    parallax_.addLayer("Foreground", 16, 3);
    parallax_.addFogLayer(0, 0, 0);
    parallax_.toggleArrivalScroll();
    logo_ = assets_.image("images/backgrounds/logo");
    if (logo_) {
        logoShown_ = Image(logo_->width(), logo_->height());
        fade_.assign(static_cast<size_t>(logo_->width() * logo_->height()), false);
    } else {
        cellularFinished_ = flashFinished_ = true;
    }
}

MenuBackground::~MenuBackground() = default;

void MenuBackground::skipLogo() {
    if (!logo_) return;
    std::fill(fade_.begin(), fade_.end(), true);
    logo_->copyOnto(logoShown_, 0, 0);
    cellularFinished_ = flashFinished_ = true;
    flashing_ = false;
}

void MenuBackground::setPixel(int index) {
    fade_[static_cast<size_t>(index)] = true;
    logoShown_.data()[index] = logo_->data()[index];
}

bool MenuBackground::shouldSetPixel(int i) {
    // Logo.shouldWeSetPixel: 25 % por cada vecino (izquierda, derecha, arriba, abajo) ya visible.
    const int n = static_cast<int>(fade_.size()), w = logo_->width();
    int chance = 0;
    if (i != 0 && fade_[static_cast<size_t>(i - 1)]) chance += 25;
    if (i + 1 < n && fade_[static_cast<size_t>(i + 1)]) chance += 25;
    if (i + w < n && fade_[static_cast<size_t>(i + w)]) chance += 25;
    if (i - w >= 0 && fade_[static_cast<size_t>(i - w)]) chance += 25;
    if (chance == 0) return false;
    return rnd().range(0, 100) < chance;
}

void MenuBackground::fadeIn() {
    // Logo.fadeIn: el logo crece como un cultivo desde una semilla (la primera nunca se pone: seedCount ya vale 1
    // al mirarla, como en el original); cada píxel nuevo puede soltar una chispa.
    if (cellularFinished_) return;
    cellularFinished_ = true;
    const int n = static_cast<int>(fade_.size()), w = logo_->width(), h = logo_->height();
    std::vector<bool> next(fade_.size(), false);
    if (fireChance_ < 20) ++fireChance_;
    ++seedCount_;
    if (seedCount_ == 0) setPixel(w * (h / 2) + static_cast<int>(w * 0.85));
    if (seedCount_ == 10) setPixel(w * (h / 2) + static_cast<int>(w * 0.25));
    for (int i = 0; i < n; ++i) {
        if (fade_[static_cast<size_t>(i)]) {
            next[static_cast<size_t>(i)] = true;
            continue;
        }
        cellularFinished_ = false;
        if (shouldSetPixel(i)) {
            next[static_cast<size_t>(i)] = true;
            if (logo_->data()[i].a != 0 && rnd().range(0, 100) < fireChance_) {
                particles_.addFireFlashTiny(kLogoX + i % w, kLogoTop + i / w - h, colors_);
            }
        }
    }
    for (int j = 0; j < n; ++j) {
        if (next[static_cast<size_t>(j)]) setPixel(j);
    }
}

void MenuBackground::flash() {
    // Logo.flash: mientras crece, a veces se pinta entero de blanco, amarillo o rojo claro.
    if (flashFinished_) return;
    if (cellularFinished_) {
        flashFinished_ = true;
        flashing_ = false;
        return;
    }
    if (++flashChance_ > 40) flashChance_ = 40;
    if (rnd().range(0, 100) < flashChance_) {
        const Color32 options[3] = {colors_.white, colors_.yellow, colors_.redLight};
        flashColor_ = options[rnd().range(0, 3)];
        flashing_ = true;
    } else {
        flashing_ = false;
    }
}

void MenuBackground::drawLogo(Image& target) {
    if (!logo_) return;
    ++life_;
    fadeIn();
    fadeIn();
    flash();
    const int y = kLogoTop - logo_->height();
    if (flashing_) logoShown_.drawOntoTinted(target, kLogoX, y, flashColor_);
    else logoShown_.drawOnto(target, kLogoX, y);
    particles_.update(0, 0, target);
}

const Image& MenuBackground::drawAndGetOutput() {
    output_ = parallax_.drawAndGetOutput();
    drawLogo(output_);
    if (logoFinished()) {
        if (!logoFinishedTriggersFired_) {
            logoFinishedTriggersFired_ = true;
            parallax_.setRaining();
        }
        if (!version_) {  // drawVersionNumber
            const ColorDef* gray = data_.color("COL_GrayLight");
            version_ = std::make_unique<ui::UITextBlock>(assets_, 8, 12, 0, 12, gray ? gray->color : Color32{178, 178, 178, 255},
                                                         data_.font("FON_TinyFont"));
            version_->stretchHorizontal = true;
            std::string text = data_.gameVersion();
            if (data_.isDeluxeEdition()) text += " - DELUXE EDITION";
            version_->setContent(text);
        }
        version_->draw(output_);
    } else if (life_ > 75) {
        screenShake_ = 5;  // genericEffectsControl.setScreenShake(5)
    }
    // GenericEffectsControl.updateGlobalEffects: el temblor (TextureTools.shakeScreen).
    if (screenShake_ != 0) {
        --screenShake_;
        constexpr int kMargin = 4;
        const int dx = rnd().range(0, kMargin * 2), dy = rnd().range(0, kMargin);
        shakeBuffer_ = output_.region(kMargin, kMargin, output_.width() - 2 * kMargin, output_.height() - 2 * kMargin);
        shakeBuffer_.copyOnto(output_, dx, dy);
    }
    return output_;
}

}  // namespace skald
