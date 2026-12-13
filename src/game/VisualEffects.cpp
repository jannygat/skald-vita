#include "game/VisualEffects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace skald {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kPi = 3.14159265359f;

float sign(float v) { return v >= 0.0f ? 1.0f : -1.0f; }  // Mathf.Sign(0) = 1
int roundInt(float v) { return static_cast<int>(std::nearbyint(v)); }

void setPixel(Image& target, int x, int y, Color32 color) {  // TextureData.SetPixel (fuera del lienzo no hace nada)
    if (x >= 0 && x < target.width() && y >= 0 && y < target.height()) target.at(x, y) = color;
}

Random& rnd() { return visualRandom(); }
float rangeF(float a, float b) { return rnd().rangeFloat(a, b); }
// UnityEngine.Random.Range(int, int): [min, max); con min > max, (max, min] (el original lo usa así).
int rangeI(int min, int max) {
    if (min < max) return rnd().range(min, max);
    if (min > max) return rnd().range(max + 1, min + 1);
    return min;
}

}  // namespace

void drawRay(Image& target, int x0, int y0, int x1, int y1, Color32 color) {
    // TextureTools.drawRay (sin el primer ni el último píxel, como el original)
    const float dx = static_cast<float>(x1 - x0), dy = static_cast<float>(y1 - y0);
    const float ax = std::fabs(dx), ay = std::fabs(dy);
    float steps = ax;
    float stepY = sign(dy), stepX = sign(dx);
    float x = static_cast<float>(x0), y = static_cast<float>(y0);
    if (ax > ay) {
        steps = ax;
        stepY = sign(dy) * (ay / ax);
    } else if (ax < ay) {
        steps = ay;
        stepX = sign(dx) * (ax / ay);
    }
    for (int i = 1; static_cast<float>(i) < steps; ++i) {
        x += stepX;
        y += stepY;
        setPixel(target, roundInt(x), roundInt(y), color);
    }
}

// ---------------------------------------------------------------------------------------------
// Emisores (ParticleSystem.Emitter y sus derivados)

class Particles::Emitter {
public:
    virtual ~Emitter() = default;
    virtual void update(int xOffset, int yOffset, Image& target) = 0;
    virtual bool isDead() const { return dead_; }
    bool shouldWait() const { return waitToFinish_ && !isDead(); }
    bool isPerpetual() const { return life_ < 0.0f; }
    void setLife(int life) {
        if (isDead()) return;
        life_ = static_cast<float>(life);
        maxLife_ = static_cast<float>(life);
    }

protected:
    void setColor() {  // un color al azar de la lista (blanco si no hay)
        if (!colors_ || colors_->empty()) {
            color_ = white_;
            return;
        }
        color_ = (*colors_)[static_cast<size_t>(rnd().range(0, static_cast<int>(colors_->size())))];
    }
    virtual void cycleColor() {  // el color según lo que le queda de vida (del primero al último)
        if (!colors_ || colors_->empty()) return;
        const int n = static_cast<int>(colors_->size());
        int index = n - 1 - roundInt(life_ / maxLife_ * static_cast<float>(n - 1));
        index = std::clamp(index, 0, n - 1);
        color_ = (*colors_)[static_cast<size_t>(index)];
    }
    void setColors(const std::vector<Color32>& list) { colors_ = &list; }  // una lista fija (compartida)
    void setOwnColors(std::vector<Color32> list) {
        own_ = std::move(list);
        colors_ = &own_;
    }
    virtual void testLife() {  // (sin setLife, la vida es 0 y pasa a -1: el emisor ya no muere)
        if (life_ < 0.0f) return;
        life_ -= 1.0f;
        if (life_ == 0.0f) dead_ = true;
    }

    bool dead_ = false;
    float life_ = 0.0f, maxLife_ = -1.0f;
    Color32 color_{};
    Color32 white_{255, 255, 255, 255};
    const std::vector<Color32>* colors_ = nullptr;
    std::vector<Color32> own_;
    bool waitToFinish_ = false;
    int x_ = 0, y_ = 0;
};

namespace {

using Emitter = Particles::Emitter;

// ParticleEmitter: partículas sueltas con gravedad que caen hasta un "suelo".
class ParticleEmitter : public Emitter {
public:
    ParticleEmitter(int size, Color32 color, float x, float y, float xSpeed, float ySpeed, float xGravity, float yGravity, int life,
                    float ground)
        : xGravity_(xGravity), yGravity_(yGravity), ground_(ground) {
        particles_.assign(static_cast<size_t>(size) * 4, 0.0f);
        color_ = color;
        setLife(life);
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {  // (la última partícula no se usa, como el original)
            particles_[i] = rangeF(-xSpeed, xSpeed);
            particles_[i + 1] = rangeF(0.0f, ySpeed);
            particles_[i + 2] = x;
            particles_[i + 3] = y;
        }
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {
            float vx = particles_[i], vy = particles_[i + 1], px = particles_[i + 2], py = particles_[i + 3];
            vx += xGravity_;
            px += vx;
            if (py > ground_) {
                vy += yGravity_;
                py += vy;
            }
            setPixel(target, roundInt(px) - xOffset, roundInt(py) - yOffset, color_);
            particles_[i] = vx;
            particles_[i + 1] = vy;
            particles_[i + 2] = px;
            particles_[i + 3] = py;
        }
    }

private:
    std::vector<float> particles_;
    float xGravity_, yGravity_, ground_;
};

// EmitterControl: un emisor que crea 'density' emisores hijos por tick mientras vive.
class EmitterControl : public Emitter {
public:
    bool isDead() const override {
        if (!dead_) return false;
        for (const auto& e : children_) {
            if (!e->isDead()) return false;
        }
        return true;
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        if (!dead_) {  // updateEmitterNumber
            for (int i = 0; i < density_; ++i) addEmitter();
        }
        for (auto& e : children_) {
            if (!e->isDead()) e->update(xOffset, yOffset, target);
        }
        children_.erase(std::remove_if(children_.begin(), children_.end(), [](const std::unique_ptr<Emitter>& e) { return e->isDead(); }),
                        children_.end());
    }

protected:
    EmitterControl(int life, int density, int x, int y) : density_(density) {
        setLife(life);
        x_ = x;
        y_ = y;
    }
    virtual void addEmitter() = 0;
    std::vector<std::unique_ptr<Emitter>> children_;
    int density_;
};

// RisingParticleEmitter: partículas que suben ondulando (fuego, humo, agua); se mueven cada 'updateFrequency'.
class RisingParticleEmitter : public Emitter {
public:
    void update(int xOffset, int yOffset, Image& target) override {
        if (!clockMade_) {  // getCountDownClock: CountDownClock(updateFrequency), en bucle
            clockMax_ = clock_ = updateFrequency_;
            clockMade_ = true;
        }
        if (clock_ <= 0) clock_ = clockMax_;
        else --clock_;
        const bool step = clock_ <= 0;
        float wobble = 0.0f;
        if (step) {
            testLife();
            cycleColor();
            rotation_ = std::fmod(rotation_ + rotationSpeed_, kTwoPi);
            wobble = rotationAmplitude_ * std::sin(rotation_);  // (igual para todas las partículas)
        }
        for (size_t i = 0; i + 4 < count_; i += 4) {
            float vx = particles_[i], vy = particles_[i + 1], px = particles_[i + 2], py = particles_[i + 3];
            if (step) {
                vy += yGravity_;
                px += vx + wobble;
                py += vy;
                if (px > static_cast<float>(x_)) vx -= drag_;
                if (px < static_cast<float>(x_)) vx += drag_;
            }
            setPixel(target, roundInt(px) - xOffset, roundInt(py) - yOffset, color_);
            particles_[i] = vx;
            particles_[i + 1] = vy;
            particles_[i + 2] = px;
            particles_[i + 3] = py;
        }
    }

protected:
    void populateArray() {
        count_ = std::min(static_cast<size_t>(arraySize_) * 4, particles_.size());
        particles_.fill(0.0f);
        for (size_t i = 0; i + 4 < count_; i += 4) {
            particles_[i] = rangeF(-xSpeedVariance_, xSpeedVariance_);
            particles_[i + 1] = rangeF(0.1f, riseSpeed_);
            particles_[i + 2] = static_cast<float>(x_) + rangeF(-baseWidth_, baseWidth_);
            particles_[i + 3] = static_cast<float>(y_);
        }
    }
    std::array<float, 20> particles_{};  // (como mucho 5 partículas: sin reservar memoria en cada emisor nuevo)
    size_t count_ = 0;
    int updateFrequency_ = 1;
    float xGravity_ = 0.0f, yGravity_ = 0.0f;
    float rotation_ = 0.0f, rotationAmplitude_ = 0.0f, rotationSpeed_ = 0.0f, drag_ = 0.0f, xSpeedVariance_ = 0.0f, riseSpeed_ = 0.0f,
          baseWidth_ = 0.0f;
    int arraySize_ = 0;

private:
    bool clockMade_ = false;
    int clock_ = 0, clockMax_ = 0;
};

// Listas de colores de ParticleSystem.
struct Palettes {
    std::vector<Color32> acid, poison, fire, fireGreen, firePurple, lightning, smoke, negative, positive, water, flameTiny;
    explicit Palettes(const EffectColors& c)
        : acid{c.green, c.greenLight, c.yellow, c.cyan},
          poison{c.green, c.yellow, c.brown, c.brownLight},
          fire{c.white, c.yellow, c.yellow, c.yellow, c.redLight, c.red},
          fireGreen{c.white, c.yellow, c.greenLight, c.greenLight, c.green, c.blueLight},
          firePurple{c.white, c.redLight, c.redLight, c.violet, c.violet, c.red},
          lightning{c.white, c.blue, c.cyan, c.yellow},
          smoke{c.black, c.grayDark, c.gray, c.grayLight, c.white},
          negative{c.white, c.violet, c.blue, c.red, c.redLight},
          positive{c.white, c.blueLight, c.cyan, c.greenLight},
          water{c.cyan, c.blueLight, c.grayLight, c.white},
          flameTiny{c.white, c.yellow, c.yellow, c.yellow, c.redLight} {}
};

// Las listas de colores se crean una vez (los colores no cambian tras cargar los datos) y se comparten.
const Palettes& palettes(const EffectColors& c) {
    static std::vector<std::unique_ptr<Palettes>> cache;  // (nunca se borran: los emisores apuntan a ellas)
    static std::vector<EffectColors> keys;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (std::memcmp(&keys[i], &c, sizeof(EffectColors)) == 0) return *cache[i];
    }
    keys.push_back(c);
    cache.push_back(std::make_unique<Palettes>(c));
    return *cache.back();
}

// FireControl.FireEmitter: una lengua de fuego (los demás fuegos parten de ella y cambian sus valores).
class FireEmitter : public RisingParticleEmitter {
public:
    FireEmitter(int x, int y, const std::vector<Color32>& fire) {
        x_ = x;
        y_ = y + rangeI(2, -3);
        updateFrequency_ = 1;
        setColors(fire);
        rotation_ = rangeF(0.0f, kTwoPi);
        rotationSpeed_ = 0.2f;
        rotationAmplitude_ = 0.05f;
        drag_ = 0.1f;
        setLife(rangeI(20, 55));
        xSpeedVariance_ = 0.5f;
        arraySize_ = 5;
        riseSpeed_ = 0.2f;
        baseWidth_ = 3.0f;
        cycleColor();
        populateArray();
    }
};

// TinyExplosionControl.SmallExplosion: una chispa diminuta que sube despacio.
class TinyExplosion : public FireEmitter {
public:
    TinyExplosion(int x, int y, const std::vector<Color32>& fire) : FireEmitter(x, y, fire) {
        x_ = x;
        y_ = y;
        rotation_ = rangeF(0.0f, kTwoPi);
        rotationSpeed_ = 0.2f;
        rotationAmplitude_ = 0.05f;
        drag_ = 0.1f;
        setLife(rangeI(5, 15));
        xSpeedVariance_ = 0.05f;
        arraySize_ = 3;
        riseSpeed_ = 0.05f;
        baseWidth_ = 1.0f;
        cycleColor();
        populateArray();
    }
};

// SmallExplosionControl.SmallExplosion (y SmallColoredSplash / ColoredSpellParticles: otros colores y tamaños).
class BurstEmitter : public FireEmitter {
public:
    BurstEmitter(int x, int y, const std::vector<Color32>& fire, const std::vector<Color32>& colors, float rise, float variance,
                 int lifeMin, int lifeMax, int size, bool randomColors)
        : FireEmitter(x, y, fire), randomColors_(randomColors) {
        setColors(colors);
        updateFrequency_ = 0;
        riseSpeed_ = rise;
        xSpeedVariance_ = variance;
        drag_ = 0.0f;
        setLife(rangeI(lifeMin, lifeMax));
        arraySize_ = size;
        cycleColor();
        populateArray();
    }

protected:
    void cycleColor() override {
        if (!randomColors_) {
            RisingParticleEmitter::cycleColor();
            return;
        }
        if (colors_ && !colors_->empty()) color_ = (*colors_)[static_cast<size_t>(rnd().range(0, static_cast<int>(colors_->size())))];
    }

private:
    bool randomColors_;
};

// Los fuegos continuos (antorchas, braseros) y el surtidor de agua.
class FlameEmitter : public FireEmitter {
public:
    FlameEmitter(int x, int y, const Palettes& p, Particles::Flame kind) : FireEmitter(x, y, p.fire) {
        switch (kind) {
            case Particles::Flame::Large:  // FlameLarge
                x_ = x;
                y_ = y + rangeI(2, -3);
                updateFrequency_ = 1;
                setColors(p.fire);
                rotation_ = rangeF(0.0f, kTwoPi);
                rotationSpeed_ = 0.2f;
                rotationAmplitude_ = 0.05f;
                drag_ = 0.1f;
                setLife(rangeI(30, 65));
                xSpeedVariance_ = 0.5f;
                arraySize_ = 5;
                riseSpeed_ = 0.3f;
                baseWidth_ = 4.0f;
                cycleColor();
                populateArray();
                break;
            case Particles::Flame::MediumGreen: setColors(p.fireGreen); break;    // FireEmitterGreen
            case Particles::Flame::MediumPurple: setColors(p.firePurple); break;  // FireEmitterPurple
            case Particles::Flame::Small:  // FlameSmall
                x_ = x;
                y_ = y + rangeI(1, -2);
                rotation_ = rangeF(0.0f, kTwoPi);
                rotationSpeed_ = 0.2f;
                rotationAmplitude_ = 0.05f;
                drag_ = 0.1f;
                setLife(rangeI(10, 40));
                xSpeedVariance_ = 0.1f;
                arraySize_ = 3;
                riseSpeed_ = 0.15f;
                baseWidth_ = 1.0f;
                cycleColor();
                populateArray();
                break;
            case Particles::Flame::Tiny:  // FlameTiny
                x_ = x + rangeI(-1, 2);
                y_ = y + rangeI(1, -2);
                rotation_ = rangeF(0.0f, kTwoPi);
                setColors(p.flameTiny);
                rotationSpeed_ = 0.2f;
                rotationAmplitude_ = 0.05f;
                drag_ = 0.1f;
                setLife(rangeI(5, 1));
                xSpeedVariance_ = 0.1f;
                arraySize_ = 3;
                riseSpeed_ = 0.15f;
                baseWidth_ = 0.0f;
                cycleColor();
                populateArray();
                break;
            case Particles::Flame::Medium: break;
        }
    }
};

class WaterSpurt : public FireEmitter {  // FountainMediumControl.WaterSpurt
public:
    WaterSpurt(int x, int y, const Palettes& p) : FireEmitter(x, y, p.fire) {
        updateFrequency_ = 0;
        setColors(p.water);
        rotation_ = 0.0f;
        rotationSpeed_ = 0.0f;
        rotationAmplitude_ = 0.0f;
        drag_ = 0.001f;
        setLife(rangeI(20, 30));
        xSpeedVariance_ = 0.15f;
        arraySize_ = 5;
        riseSpeed_ = 0.8f;
        baseWidth_ = 1.0f;
        yGravity_ = -0.02f;
        cycleColor();
        populateArray();
    }
};

class SmokeEmitter : public RisingParticleEmitter {  // SmokeControl.SmokeEmitter
public:
    SmokeEmitter(int x, int y, const Palettes& p) {
        count_ = 8;
        setColors(p.smoke);
        rotation_ = rangeF(0.0f, kTwoPi);
        setLife(rangeI(15, 60));
        cycleColor();
        for (size_t i = 0; i + 4 < count_; i += 4) {
            particles_[i] = rangeF(-0.5f, 0.8f);
            particles_[i + 1] = rangeF(0.1f, 0.6f);
            particles_[i + 2] = static_cast<float>(x + rangeI(-2, 2));
            particles_[i + 3] = static_cast<float>(y);
        }
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        cycleColor();
        rotation_ = std::fmod(rotation_ + 0.1f, kTwoPi);
        for (size_t i = 0; i + 4 < count_; i += 4) {
            float vx = particles_[i], vy = particles_[i + 1], px = particles_[i + 2], py = particles_[i + 3];
            px += vx + 0.5f * std::sin(rotation_);
            py += vy;
            if (vx > 0.2f) vx -= 0.05f;
            if (vx < 0.2f) vx += 0.05f;
            setPixel(target, roundInt(px) - xOffset, roundInt(py) - yOffset, color_);
            particles_[i] = vx;
            particles_[i + 1] = vy;
            particles_[i + 2] = px;
            particles_[i + 3] = py;
        }
    }
};

// --- Controles ---

class SmokeControl : public EmitterControl {
public:
    SmokeControl(int life, int density, int x, int y, const Palettes& p) : EmitterControl(life, density, x, y), p_(&p) {}

protected:
    void addEmitter() override {
        if (!isDead()) children_.push_back(std::make_unique<SmokeEmitter>(x_, y_, *p_));
    }

private:
    const Palettes* p_;
};

// FireControl con un emisor concreto: FlameFlashMedium (60, 3), las llamas continuas (-1, 2 o 1), el surtidor.
class FireControl : public EmitterControl {
public:
    enum class Child { Fire, Flame, Fountain, SmallExplosion, ColoredSplash, ColoredSpell, TinyExplosion };
    FireControl(int life, int density, int x, int y, const Palettes& p, Child child, Particles::Flame flame = Particles::Flame::Medium,
                const std::vector<Color32>* colors = nullptr)
        : EmitterControl(life, density, x, y), p_(&p), child_(child), flame_(flame) {
        colors_ = colors;
    }

protected:
    void addEmitter() override {
        switch (child_) {
            case Child::Fire: children_.push_back(std::make_unique<FireEmitter>(x_, y_, p_->fire)); break;
            case Child::Flame: children_.push_back(std::make_unique<FlameEmitter>(x_, y_, *p_, flame_)); break;
            case Child::Fountain: children_.push_back(std::make_unique<WaterSpurt>(x_, y_, *p_)); break;
            case Child::SmallExplosion:  // SmallExplosionControl.SmallExplosion
                children_.push_back(std::make_unique<BurstEmitter>(x_, y_, p_->fire, p_->fire, 0.6f, 0.2f, 5, 30, 5, false));
                break;
            case Child::ColoredSplash:  // SmallColoredSplashControl.SmallColoredSplash
                children_.push_back(std::make_unique<BurstEmitter>(x_, y_, p_->fire, *colors_, 0.4f, 0.1f, 5, 15, 3, true));
                break;
            case Child::TinyExplosion: children_.push_back(std::make_unique<TinyExplosion>(x_, y_, p_->fire)); break;
            case Child::ColoredSpell:  // ColoredSpellParticlesControl.ColoredSpellParticles
                children_.push_back(std::make_unique<BurstEmitter>(x_, y_, p_->fire, *colors_, 0.2f, 0.1f, 5, 20, 2, true));
                break;
        }
    }
    const Palettes* p_;
    Child child_;
    Particles::Flame flame_;
};

// AuraControl: partículas de colores en un anillo que crece (8 → 30 px, +4 por tick).
class AuraControl : public FireControl {
public:
    AuraControl(int x, int y, const Palettes& p, const std::vector<Color32>& colors)
        : FireControl(45, 3, x, y, p, Child::ColoredSpell, Particles::Flame::Medium, &colors) {}
    void update(int xOffset, int yOffset, Image& target) override {
        if (radius_ < 30) radius_ += 4;
        FireControl::update(xOffset, yOffset, target);
    }

protected:
    void addEmitter() override {
        const float f = rangeF(0.0f, kTwoPi);
        const int dx = roundInt(static_cast<float>(radius_) * std::sin(f)), dy = roundInt(static_cast<float>(radius_) * std::cos(f));
        children_.push_back(std::make_unique<FireControl>(10, 3, x_ + dx, y_ + dy, *p_, Child::ColoredSpell, Particles::Flame::Medium, colors_));
    }

private:
    int radius_ = 8;
};

// FireballControl: pequeñas explosiones en un círculo que crece (0 → 30 px, +3 por tick).
class FireballControl : public FireControl {
public:
    FireballControl(int x, int y, const Palettes& p) : FireControl(15, 8, x, y, p, Child::SmallExplosion) {}
    void update(int xOffset, int yOffset, Image& target) override {
        if (radius_ < 30) radius_ += 3;
        FireControl::update(xOffset, yOffset, target);
    }

protected:
    void addEmitter() override {
        const float f = rangeF(0.0f, kTwoPi);
        const int dx = roundInt(static_cast<float>(radius_) * std::sin(f)), dy = roundInt(static_cast<float>(radius_) * std::cos(f));
        children_.push_back(std::make_unique<FireControl>(15, 3, x_ + dx, y_ + dy, *p_, Child::SmallExplosion));
    }

private:
    int radius_ = 0;
};

// SprayControl: chorro en la dirección dominante hacia el objetivo (línea, o cono de ±45°), 6 → 45 px.
class SprayControl : public FireControl {
public:
    SprayControl(int xStart, int yStart, int xTarget, int yTarget, const Palettes& p, bool cone, bool fire, const std::vector<Color32>* colors)
        : FireControl(25, 8, xStart, yStart, p, Child::SmallExplosion, Particles::Flame::Medium, colors), cone_(cone), fire_(fire) {
        const int dx = xTarget - xStart, dy = yTarget - yStart;
        const int ax = std::abs(dx), ay = std::abs(dy);
        if (ax > ay) facing_ = dx > 0 ? kPi / 2.0f : -kPi / 2.0f;
        else if (ax < ay) facing_ = dy > 0 ? 0.0f : -kPi;
    }
    void update(int xOffset, int yOffset, Image& target) override {
        if (radius_ < 45) radius_ += 3;
        FireControl::update(xOffset, yOffset, target);
    }

protected:
    void addEmitter() override {
        float f = facing_;
        if (cone_) f += rangeF(-kPi / 4.0f, kPi / 4.0f);
        const int dx = roundInt(static_cast<float>(radius_) * std::sin(f)), dy = roundInt(static_cast<float>(radius_) * std::cos(f));
        if (fire_) children_.push_back(std::make_unique<FireControl>(15, 3, x_ + dx, y_ + dy, *p_, Child::SmallExplosion));
        else children_.push_back(std::make_unique<FireControl>(10, 3, x_ + dx, y_ + dy, *p_, Child::ColoredSplash, Particles::Flame::Medium, colors_));
    }

private:
    int radius_ = 6;
    float facing_ = 0.0f;
    bool cone_, fire_;
};

// --- Efectos con dirección ---

class DirectionalEffect : public Emitter {
protected:
    DirectionalEffect(int xs, int ys, int xt, int yt) : xStart_(xs), yStart_(ys), xTarget_(xt), yTarget_(yt) {}
    int xStart_, yStart_, xTarget_, yTarget_;
};

// FlyEmitter (luciérnagas y moscas): 9 partículas que revolotean alrededor de su punto; no mueren solas.
class FlyEmitter : public DirectionalEffect {
public:
    FlyEmitter(int x, int y, std::vector<Color32> colors, float maxSpeed, float correction)
        : DirectionalEffect(x, y, x, y), maxSpeed_(maxSpeed), correction_(correction) {
        setOwnColors(std::move(colors));
        particles_.assign(40, 0.0f);
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {
            const float f = rangeF(0.0f, kTwoPi);
            particles_[i] = maxSpeed_ * std::sin(f);
            particles_[i + 1] = maxSpeed_ * std::cos(f);
            particles_[i + 2] = static_cast<float>(x);
            particles_[i + 3] = static_cast<float>(y);
        }
    }
    void update(int xOffset, int yOffset, Image& target) override {
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {
            float vx = particles_[i], vy = particles_[i + 1], px = particles_[i + 2], py = particles_[i + 3];
            px += vx;
            py += vy;
            const float tx = static_cast<float>(xTarget_), ty = static_cast<float>(yTarget_);
            if (px < tx && vx < maxSpeed_) vx += correction_ + rangeF(-0.005f, 0.005f);
            if (px > tx && vx > -maxSpeed_) vx -= correction_ + rangeF(-0.005f, 0.005f);
            if (py < ty && vy < maxSpeed_) vy += correction_ + rangeF(-0.005f, 0.005f);
            if (py > ty && vy > -maxSpeed_) vy -= correction_ + rangeF(-0.005f, 0.005f);
            setColor();
            setPixel(target, roundInt(px) - xOffset, roundInt(py) - yOffset, color_);
            particles_[i] = vx;
            particles_[i + 1] = vy;
            particles_[i + 2] = px;
            particles_[i + 3] = py;
        }
    }

private:
    std::vector<float> particles_;
    float maxSpeed_, correction_;
};

// HomingParticleEmitter: 29 partículas que salen en todas direcciones y van hacia el objetivo (60 ticks).
class HomingEmitter : public DirectionalEffect {
public:
    HomingEmitter(int xs, int ys, int xt, int yt, const EffectColors& c) : DirectionalEffect(xs, ys, xt, yt) {
        setOwnColors({c.white, c.yellow});
        setLife(60);
        particles_.assign(120, 0.0f);
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {
            const float f = rangeF(0.0f, kTwoPi);
            particles_[i] = std::sin(f) * 2.0f;
            particles_[i + 1] = std::cos(f) * 2.0f;
            particles_[i + 2] = static_cast<float>(xs);
            particles_[i + 3] = static_cast<float>(ys);
        }
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        constexpr float kMax = 3.0f, kCorrection = 0.2f;
        for (size_t i = 0; i + 4 < particles_.size(); i += 4) {
            float vx = particles_[i], vy = particles_[i + 1], px = particles_[i + 2], py = particles_[i + 3];
            px += vx;
            py += vy;
            const float tx = static_cast<float>(xTarget_), ty = static_cast<float>(yTarget_);
            if (px < tx && vx < kMax) vx += kCorrection;
            if (px > tx && vx > -kMax) vx -= kCorrection;
            if (py < ty && vy < kMax) vy += kCorrection;
            if (py > ty && vy > -kMax) vy -= kCorrection;
            setColor();
            setPixel(target, roundInt(px) - xOffset, roundInt(py) - yOffset, color_);
            particles_[i] = vx;
            particles_[i + 1] = vy;
            particles_[i + 2] = px;
            particles_[i + 3] = py;
        }
    }

private:
    std::vector<float> particles_;
};

// LightningEmitter: un rayo quebrado (3 recodos con ±8 px al azar en cada tick), 30 ticks.
class LightningEmitter : public DirectionalEffect {
public:
    LightningEmitter(int xs, int ys, int xt, int yt, const Palettes& p) : DirectionalEffect(xs, ys, xt, yt) {
        setColors(p.lightning);
        setColor();
        setLife(30);
        createBends();
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        setColor();
        createBends();
        for (size_t i = 0; i + 2 < bends_.size(); i += 2) {
            drawRay(target, bends_[i] - xOffset, bends_[i + 1] - yOffset, bends_[i + 2] - xOffset, bends_[i + 3] - yOffset, color_);
        }
    }

private:
    void createBends() {
        constexpr int kBends = 3, kJitter = 8;
        bends_.assign(kBends * 2 + 4, 0);
        bends_[0] = xStart_;
        bends_[1] = yStart_;
        bends_[bends_.size() - 2] = xTarget_;
        bends_[bends_.size() - 1] = yTarget_;
        const int stepX = (xTarget_ - xStart_) / kBends, stepY = (yTarget_ - yStart_) / kBends;  // (división entera, como el original)
        for (size_t i = 2; i + 2 < bends_.size(); i += 2) {
            bends_[i] = bends_[i - 2] + stepX + rangeI(-kJitter, kJitter);
            bends_[i + 1] = bends_[i - 1] + stepY + rangeI(-kJitter, kJitter);
        }
    }
    std::vector<int> bends_;
};

// Ray: una línea recta que cambia de color, 30 ticks.
class RayEmitter : public DirectionalEffect {
public:
    RayEmitter(int xs, int ys, int xt, int yt, const EffectColors& c) : DirectionalEffect(xs, ys, xt, yt) {
        setOwnColors({c.white, c.white, c.red, c.yellow, c.redLight});
        setColor();
        setLife(30);
    }
    void update(int xOffset, int yOffset, Image& target) override {
        testLife();
        setColor();
        drawRay(target, xStart_ - xOffset, yStart_ - yOffset, xTarget_ - xOffset, yTarget_ - yOffset, color_);
    }
};

// Arrow (Projectile): 8 px por tick, 8 px de largo, en blanco; hay que esperar a que llegue.
class ArrowEmitter : public DirectionalEffect {
public:
    ArrowEmitter(int xs, int ys, int xt, int yt, const EffectColors& c) : DirectionalEffect(xs, ys, xt, yt) {
        color_ = c.white;
        const float fx = static_cast<float>(xt - xs), fy = static_cast<float>(yt - ys);
        x_f = static_cast<float>(xs);
        y_f = static_cast<float>(ys);
        const float ax = std::fabs(fx), ay = std::fabs(fy);
        yStep_ = sign(fy);
        xStep_ = sign(fx);
        if (ax > ay) {
            greatest_ = ax;
            yStep_ = sign(fy) * (ay / ax);
        } else if (ax < ay) {
            greatest_ = ay;
            xStep_ = sign(fx) * (ax / ay);
        }
        waitToFinish_ = true;
    }
    void update(int xOffset, int yOffset, Image& target) override {
        distance_ += kSpeed;
        testLife();
        x_f += xStep_ * kSpeed;
        y_f += yStep_ * kSpeed;
        const int x = roundInt(x_f) - xOffset, y = roundInt(y_f) - yOffset;
        drawRay(target, x, y, roundInt(static_cast<float>(x) + xStep_ * kLength), roundInt(static_cast<float>(y) + yStep_ * kLength), color_);
    }

protected:
    void testLife() override {
        if (distance_ >= greatest_) dead_ = true;
    }

private:
    static constexpr float kSpeed = 8.0f, kLength = 8.0f;
    float xStep_ = 0.0f, yStep_ = 0.0f, x_f = 0.0f, y_f = 0.0f, distance_ = 0.0f, greatest_ = 0.0f;
};

}  // namespace

// ---------------------------------------------------------------------------------------------
// Particles (ParticleSystem)

Particles::Particles() = default;
Particles::~Particles() = default;

void Particles::addParticles(int size, Color32 color, float x, float y, float xSpeed, float ySpeed, float xGravity, float yGravity,
                             int life, float ground) {
    emitters_.push_back(std::make_unique<ParticleEmitter>(size, color, x, y, xSpeed, ySpeed, xGravity, yGravity, life, ground));
}

void Particles::addBlood(float x, float y, const EffectColors& c) {
    addParticles(10, c.red, x, y, 0.75f, 0.75f, 0.0f, -0.05f, 35, y - 5.0f);
    addParticles(4, c.redLight, x, y, 0.75f, 0.75f, 0.0f, -0.05f, 35, y - 5.0f);
}

void Particles::addSparks(float x, float y, const EffectColors& c) {
    addParticles(5, c.yellow, x, y, 0.75f, 0.75f, 0.0f, -0.02f, 30, y - 10.0f);
    addParticles(5, c.cyan, x, y, 0.75f, 0.75f, 0.0f, -0.02f, 30, y - 10.0f);
    addParticles(5, c.white, x, y, 0.75f, 0.75f, 0.0f, -0.02f, 30, y - 10.0f);
}

void Particles::addSweat(float x, float y, const EffectColors& c) {
    addParticles(2, c.blue, x, y, 0.75f, 0.75f, 0.0f, -0.05f, 20, y - 10.0f);
    addParticles(2, c.cyan, x, y, 0.75f, 0.75f, 0.0f, -0.05f, 20, y - 10.0f);
    addParticles(2, c.white, x, y, 0.75f, 0.75f, 0.0f, -0.05f, 20, y - 10.0f);
}

void Particles::addArrow(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c) {
    emitters_.push_back(std::make_unique<ArrowEmitter>(xStart, yStart, xTarget, yTarget, c));
}

void Particles::addLightning(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c) {
    addSparks(static_cast<float>(xTarget), static_cast<float>(yTarget), c);
    const Palettes& p = palettes(c);
    for (int i = 0; i < 3; ++i) emitters_.push_back(std::make_unique<LightningEmitter>(xStart, yStart, xTarget, yTarget, p));
}

void Particles::addRay(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c) {
    auto ray = std::make_unique<RayEmitter>(xStart, yStart, xTarget, yTarget, c);
    addSparks(static_cast<float>(xTarget), static_cast<float>(yTarget), c);
    emitters_.push_back(std::move(ray));
}

void Particles::addHoming(int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c) {
    emitters_.push_back(std::make_unique<HomingEmitter>(xStart, yStart, xTarget, yTarget, c));
}

void Particles::addSmokeMedium(int x, int y, int life, const EffectColors& c) {
    emitters_.push_back(std::make_unique<SmokeControl>(life, 2, x, y, palettes(c)));
}

void Particles::addFireFlashMedium(int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FireControl>(60, 3, x, y, palettes(c), FireControl::Child::Fire));
}

void Particles::addFireFlashTiny(int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FireControl>(5, 1, x, y, palettes(c), FireControl::Child::TinyExplosion));
}

void Particles::addFireball(int x, int y, const EffectColors& c) { emitters_.push_back(std::make_unique<FireballControl>(x, y, palettes(c))); }

void Particles::addSpray(Spray kind, int xStart, int yStart, int xTarget, int yTarget, const EffectColors& c) {
    const Palettes& p = palettes(c);
    switch (kind) {
        case Spray::FireLine: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, false, true, nullptr)); break;
        case Spray::FireCone: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, true, true, nullptr)); break;
        case Spray::AcidLine: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, false, false, &p.acid)); break;
        case Spray::IceLine: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, false, false, &p.water)); break;
        case Spray::AcidCone: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, true, false, &p.acid)); break;
        case Spray::IceCone: emitters_.push_back(std::make_unique<SprayControl>(xStart, yStart, xTarget, yTarget, p, true, false, &p.water)); break;
    }
}

void Particles::addAura(Aura kind, int x, int y, const EffectColors& c) {
    const Palettes& p = palettes(c);
    const std::vector<Color32>& colors = kind == Aura::Green ? p.positive : (kind == Aura::Red ? p.negative : p.water);
    emitters_.push_back(std::make_unique<AuraControl>(x, y, p, colors));
}

void Particles::addSplashAcid(int x, int y, const EffectColors& c) {
    const Palettes& p = palettes(c);
    emitters_.push_back(std::make_unique<FireControl>(30, 3, x, y, p, FireControl::Child::ColoredSplash, Flame::Medium, &p.acid));
}

void Particles::addSplashPoison(int x, int y, const EffectColors& c) {
    const Palettes& p = palettes(c);
    emitters_.push_back(std::make_unique<FireControl>(30, 3, x, y, p, FireControl::Child::ColoredSplash, Flame::Medium, &p.poison));
}

void Particles::addFlameContinual(Flame kind, int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FireControl>(-1, kind == Flame::Tiny ? 1 : 2, x, y, palettes(c), FireControl::Child::Flame, kind));
}

void Particles::addFountainMedium(int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FireControl>(-1, 2, x, y, palettes(c), FireControl::Child::Fountain));
}

void Particles::addFirefly(int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FlyEmitter>(x, y, std::vector<Color32>{c.yellow}, 0.5f, 0.005f));
}

void Particles::addCorpsefly(int x, int y, const EffectColors& c) {
    emitters_.push_back(std::make_unique<FlyEmitter>(x, y, std::vector<Color32>{c.grayDark, c.grayLight}, 0.65f, 0.015f));
}

void Particles::update(int xOffset, int yOffset, Image& target) {
    // Los muertos no se actualizan y se quitan al final (como el original).
    for (auto& e : emitters_) {
        if (!e->isDead()) e->update(xOffset, yOffset, target);
    }
    emitters_.erase(std::remove_if(emitters_.begin(), emitters_.end(), [](const std::unique_ptr<Emitter>& e) { return e->isDead(); }),
                    emitters_.end());
}

void Particles::setLife(int life) {
    for (auto& e : emitters_) e->setLife(life);
}

bool Particles::waitForFinish() const {
    for (const auto& e : emitters_) {
        if (e->shouldWait()) return true;
    }
    return false;
}

bool Particles::anyActive() const {
    for (const auto& e : emitters_) {
        if (!e->isDead()) return true;
    }
    return false;
}

bool Particles::anyPerpetualActive() const {
    for (const auto& e : emitters_) {
        if (e->isPerpetual()) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// VisualEffects

void VisualEffects::reset() {
    negativeFlash_ = positiveFlash_ = damageFlash_ = shaken_ = forceHighlight_ = 0;
    particles_.reset();
    light_.reset();
}

void VisualEffects::setEffectsLighting(float value) {
    if (!light_) light_ = std::make_unique<LightLevel>(8.0f);  // getAndSetLightLevelControl (con clearLightEffects)
    light_->setLightLevel(value);
}

void VisualEffects::tick(int xOffset, int yOffset, Image& target) {
    // updateLocalVFX: los contadores bajan uno por tick; luego las partículas y la luz (que se apaga cuando no
    // queda ningún efecto).
    for (int* c : {&negativeFlash_, &positiveFlash_, &damageFlash_, &shaken_, &forceHighlight_}) {
        if (*c > 0) --*c;
    }
    if (particles_) particles_->update(xOffset, yOffset, target);
    if (light_) {
        if (!anyActive()) light_->clearIlluminated();
        light_->update();
    }
}

bool VisualEffects::anyActive() const {
    if (particles_ && particles_->anyActive()) return true;
    return negativeFlash_ > 0 || positiveFlash_ > 0 || damageFlash_ > 0 || shaken_ > 0 || forceHighlight_ > 0;
}

}  // namespace skald
