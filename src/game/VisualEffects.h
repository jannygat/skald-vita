#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Image.h"
#include "core/Random.h"
#include "game/LightLevel.h"

namespace skald {

// Colores C64 que usan las partículas (C64Color). Los rellena el juego al cargar los datos.
struct EffectColors {
    Color32 white{255, 255, 255, 255}, black{0, 0, 0, 255}, red{136, 0, 0, 255}, redLight{255, 119, 119, 255},
        yellow{238, 238, 119, 255}, cyan{170, 255, 238, 255}, blue{0, 0, 170, 255}, blueLight{0, 136, 255, 255},
        violet{204, 68, 204, 255}, green{0, 204, 85, 255}, greenLight{170, 255, 102, 255}, gray{119, 119, 119, 255},
        grayDark{51, 51, 51, 255}, grayLight{187, 187, 187, 255}, brown{102, 68, 0, 255}, brownLight{221, 136, 85, 255};
};

// ParticleSystem del original: emisores de partículas (sangre, chispas, fuego, humo, auras, rociadas, bolas de
// fuego, relámpagos, rayos, flechas…). Coordenadas en píxeles del mundo (y hacia arriba); se dibujan restando
// la esquina de la vista. El azar es el de los efectos visuales (no cambia nada del juego).
class Particles {
public:
    class Emitter;
    Particles();
    ~Particles();

    void addParticles(int size, Color32 color, float x, float y, float xSpeed, float ySpeed, float xGravity, float yGravity, int life,
                      float ground);
    void addBlood(float x, float y, const EffectColors& c);
    void addSparks(float x, float y, const EffectColors& c);
    void addSweat(float x, float y, const EffectColors& c);
    void addArrow(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c);
    void addLightning(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c);
    void addRay(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c);
    void addHoming(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c);
    void addSmokeMedium(int x, int y, int life, const EffectColors& c);
    void addFireFlashMedium(int x, int y, const EffectColors& c);
    void addFireFlashTiny(int x, int y, const EffectColors& c);  // TinyExplosionControl (el logo del menú)
    void addFireball(int x, int y, const EffectColors& c);
    enum class Spray { FireLine, AcidLine, IceLine, AcidCone, IceCone, FireCone };
    void addSpray(Spray kind, int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c);
    enum class Aura { Green, Red, Ice };
    void addAura(Aura kind, int x, int y, const EffectColors& c);
    void addSplashAcid(int x, int y, const EffectColors& c);
    void addSplashPoison(int x, int y, const EffectColors& c);
    enum class Flame { Large, Medium, MediumGreen, MediumPurple, Small, Tiny };
    void addFlameContinual(Flame kind, int x, int y, const EffectColors& c);
    void addFountainMedium(int x, int y, const EffectColors& c);
    void addFirefly(int x, int y, const EffectColors& c);
    void addCorpsefly(int x, int y, const EffectColors& c);

    void update(int xOffset, int yOffset, Image& target);
    void setLife(int life);              // ParticleSystem.setLife (para apagar los continuos)
    bool waitForFinish() const;          // shouldYouWaitForParticlesToFinish: una flecha en vuelo
    bool anyActive() const;              // areAnyEffectsActive
    bool anyPerpetualActive() const;     // areAnyPerpetualEffectsActive

private:
    std::vector<std::unique_ptr<Emitter>> emitters_;
};

// VisualEffectsControl: los contadores de destellos, temblor y resaltado de un personaje (o de un objeto del
// mapa), sus partículas y la luz que dan sus efectos (que se funde en 8 ticks).
class VisualEffects {
public:
    void reset();
    void tick(int xOffset, int yOffset, Image& target);  // updateVisualEffects (contadores, partículas y luz)
    void setNegativeFlash() {
        setEffectsLighting(1.0f);
        negativeFlash_ = 30;
    }
    void setPositiveFlash() {
        setEffectsLighting(1.0f);
        positiveFlash_ = 30;
    }
    void setDamageFlash() { damageFlash_ = 10; }
    void setShaken() { shaken_ = 16; }
    void setForceHighlight(int ticks) { forceHighlight_ = ticks; }
    bool negativeFlash() const { return negativeFlash_ > 0; }
    bool positiveFlash() const { return positiveFlash_ > 0; }
    bool damageFlash() const { return damageFlash_ > 0; }
    bool shaken() const { return shaken_ > 0; }
    bool forceHighlight() const { return forceHighlight_ > 0; }
    bool anyActive() const;  // areAnyEffectsActive
    bool anyActiveOrLight() const { return anyActive() || illuminatingArea(); }  // areAnyEffectsOrLightActive
    bool waitForParticles() const { return particles_ && particles_->waitForFinish(); }
    bool anyPerpetualActive() const { return particles_ && particles_->anyPerpetualActive(); }
    void setParticleLife(int life) {
        if (particles_) particles_->setLife(life);
    }
    Particles& particles() {
        if (!particles_) particles_ = std::make_unique<Particles>();
        return *particles_;
    }
    // La luz de los efectos (getLightStrength / effectsAreIlluminatingArea; alcance fijo de 3 casillas).
    void setEffectsLighting(float value);
    float lightStrength() const { return light_ ? light_->level() : 0.0f; }
    bool illuminatingArea() const { return lightStrength() > 0.01f; }
    static int lightDistance() { return 3; }

private:
    int negativeFlash_ = 0, positiveFlash_ = 0, damageFlash_ = 0, shaken_ = 0, forceHighlight_ = 0;
    std::unique_ptr<Particles> particles_;
    std::unique_ptr<LightLevel> light_;
};

// TextureTools.drawRay: línea de píxeles de (x0, y0) a (x1, y1).
void drawRay(Image& target, int x0, int y0, int x1, int y1, Color32 color);

}  // namespace skald
