#include "game/Weather.h"

#include <cmath>
#include <cstdlib>

#include "core/Random.h"

namespace skald {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr int kMapHalfWidth = 23 / 2;  // MapIllustrator.ScreenDimensions.getIllustratedMapHalfWidth

Random& rnd() { return visualRandom(); }  // (el azar de los efectos: no cambia las tiradas del juego)

int roundInt(float v) { return static_cast<int>(std::nearbyint(v)); }  // Mathf.RoundToInt

// ProceduralFog.Wave
struct Wave {
    float phase = 0.0f, frequency = 0.0f, delta = 0.0f, weight = 1.0f, twoPiFrequency = 0.0f;
    Wave() {
        phase = rnd().rangeFloat(0.0f, kTwoPi);
        frequency = rnd().rangeFloat(2.0f, 6.0f);
        weight = 1.0f;
        delta = rnd().rangeFloat(-0.015f, 0.015f);
        twoPiFrequency = kTwoPi * frequency;
    }
    Wave(float p, float f, float w) : phase(p), frequency(f), delta(0.0f), weight(w), twoPiFrequency(kTwoPi * f) {}
    void update() { phase += delta; }
    float value(float at) const { return weight * std::sin(phase + twoPiFrequency * at); }
};

constexpr int kFogWidth = 220;

// La onda portadora es la misma en todos los bancos (fase 0 y sin deriva): su cubo en cada columna
// (getCarrierWaveAtPoint) se calcula una sola vez.
const float* carrierCubes() {
    static const std::vector<float> table = [] {
        std::vector<float> t(kFogWidth);
        const Wave carrier(0.0f, 0.5f, 1.0f);
        for (int i = 0; i < kFogWidth; ++i) {
            t[static_cast<size_t>(i)] = std::pow(carrier.value(static_cast<float>(i) / static_cast<float>(kFogWidth)), 3.0f);
        }
        return t;
    }();
    return table.data();
}

// FogMaker.ProceduralFog: un banco de niebla de 220 px cuyo alto ondula; se pinta en filas alternas (tramado).
// (Rendimiento: cada 6 ticks se recalcula el alto de las 220 columnas con 6 ondas de ruido; con unos 27 bancos
// eran ~37.000 senos de golpe, un tirón en la Vita. Como sen(fase + b) = sen(fase)·cos(b) + cos(fase)·sen(b) y
// b solo depende de la columna, cada banco guarda sen(b) y cos(b) de sus ondas y el recálculo son multiplicaciones.)
class ProceduralFog {
public:
    float x, y;
    ProceduralFog(float px, float py, float xSpeed, Color32 color) : x(px), y(py), xSpeed_(xSpeed), color_(color) {
        height_ = static_cast<int>(kMaxMagnitude) * 3;
        growthRate_ = rnd().rangeFloat(0.0005f, 0.0015f);
        samples_.assign(kWidth, 0);
        for (Wave& w : noise_) w = Wave();
        trig_.resize(static_cast<size_t>(kNoise * kWidth * 2));
        for (int k = 0; k < kNoise; ++k) {  // b = 2π·frecuencia·columna/220, por rotaciones en doble precisión
            const double step = static_cast<double>(noise_[k].twoPiFrequency) / kWidth;
            const double cs = std::cos(step), sn = std::sin(step);
            double c = 1.0, s = 0.0;
            float* cosB = &trig_[static_cast<size_t>(k * kWidth * 2)];
            float* sinB = cosB + kWidth;
            for (int i = 0; i < kWidth; ++i) {
                cosB[i] = static_cast<float>(c);
                sinB[i] = static_cast<float>(s);
                const double next = c * cs - s * sn;
                s = s * cs + c * sn;
                c = next;
            }
        }
    }
    int height() const { return height_; }
    float xSpeed() const { return xSpeed_; }

    void update() {
        if (updateCounter_ > 0) {
            --updateCounter_;
            return;
        }
        updateCounter_ = 5;
        grow();
        for (Wave& w : noise_) w.update();
        // getHeightAtPoint de cada columna
        float sinPhase[kNoise], cosPhase[kNoise];
        for (int k = 0; k < kNoise; ++k) {
            sinPhase[k] = static_cast<float>(std::sin(static_cast<double>(noise_[k].phase)));
            cosPhase[k] = static_cast<float>(std::cos(static_cast<double>(noise_[k].phase)));
        }
        const float* carrier = carrierCubes();
        const float max = kMaxMagnitude * magnitude_;
        for (int i = 0; i < kWidth; ++i) {
            const float c = carrier[i];
            if (c < 0.1f) {
                samples_[static_cast<size_t>(i)] = 0;
                continue;
            }
            float n = 1.0f;
            for (int k = 0; k < kNoise; ++k) {
                const float* cosB = &trig_[static_cast<size_t>(k * kWidth * 2)];
                n *= noise_[k].weight * (sinPhase[k] * cosB[i] + cosPhase[k] * cosB[kWidth + i]);
            }
            samples_[static_cast<size_t>(i)] = roundInt(c * (max + max * n));
        }
    }

    void draw(Image& target, int drawX, int drawY, const Image* punchOut, std::vector<int>* log) const {
        if (drawY > target.height()) return;
        int column = drawX + kWidth / 2 - kWidth / 2;
        const int w = target.width();
        const int size = w * target.height();
        Color32* pixels = target.data();
        int shift = 0;
        if (drawY < 0) {
            shift += drawY;
            drawY = 0;
        }
        for (int i = 0; i < kWidth; ++i) {
            int length = samples_[static_cast<size_t>(i)] + shift;
            int startY = drawY;
            if (startY < 0) {
                length += startY;
                startY = 0;
            }
            if (column % 2 != 0) ++startY;
            ++column;
            int x = column;
            if (x > w) x %= w;  // (con x == ancho cae en la fila siguiente, como el original)
            else if (x < 0) x = w - std::abs(x) % w;
            int index = startY * w + x;
            const int end = startY + length;
            for (int j = startY; j < end; j += 2) {
                if (index >= size) break;
                if (index >= 0 && (!punchOut || punchOut->data()[index].a == 0)) {
                    pixels[index] = color_;
                    if (log) log->push_back(index);
                }
                index += w * 2;
            }
        }
    }

private:
    static constexpr int kWidth = kFogWidth, kNoise = 6;
    static constexpr float kMaxMagnitude = 24.0f;
    void grow() {
        if (expand_ && magnitude_ < 1.0f) {
            magnitude_ += growthRate_;
            if (magnitude_ >= 1.0f) expand_ = false;
        } else if (!expand_ && magnitude_ > 0.75f) {
            magnitude_ -= growthRate_;
            if (magnitude_ <= 0.75f) expand_ = true;
        }
    }
    float xSpeed_;
    Color32 color_;
    int height_ = 0;
    float magnitude_ = 0.5f, growthRate_ = 0.05f;
    bool expand_ = true;
    int updateCounter_ = 0;
    Wave noise_[kNoise];
    std::vector<float> trig_;  // por onda: cos(b) de las 220 columnas y luego sen(b)
    std::vector<int> samples_;
};

}  // namespace

// FogMaker (y FogRow: una sola fila de bancos quietos a una altura fija).
class Weather::FogMaker {
public:
    FogMaker(Color32 color, bool row, int rowY) : color_(color), row_(row), rowY_(rowY) {}

    void update(Image& target, int xScrollOffset, int yScrollOffset, int xScroll, int yScroll, const Image* punchOut,
                std::vector<int>* log) {
        if (fog_.empty()) populate(target);
        for (ProceduralFog& f : fog_) {
            f.x += f.xSpeed();
            f.x += static_cast<float>(xScroll);
            f.y += static_cast<float>(yScroll);
            if (f.y > static_cast<float>(target.height())) f.y = static_cast<float>(-f.height());
            else if (f.y < static_cast<float>(-f.height())) f.y = static_cast<float>(target.height());
            f.update();
            f.draw(target, static_cast<int>(f.x) + xScrollOffset, static_cast<int>(f.y) + yScrollOffset, punchOut, log);
        }
    }

private:
    void populate(const Image& target) {
        if (row_) {  // FogRow.populate
            const float x = static_cast<float>(rnd().range(-100, kMapHalfWidth * 16));
            fog_.emplace_back(x, static_cast<float>(rowY_), 0.0f, color_);
            fog_.emplace_back(x + 150.0f, static_cast<float>(rowY_), 0.0f, color_);
            fog_.emplace_back(x - 150.0f, static_cast<float>(rowY_), 0.0f, color_);
            return;
        }
        float y = 0.0f;
        bool left = true;
        while (y < static_cast<float>(target.height())) {
            y += static_cast<float>(rnd().range(24, 50));
            float speed = 0.0f;
            const float x = static_cast<float>(rnd().range(-100, kMapHalfWidth * 16));
            if (left) {
                left = false;
                while (speed > -0.05f) speed = rnd().rangeFloat(-0.1f, 0.0f);
            } else {
                left = true;
                while (speed < 0.05f) speed = rnd().rangeFloat(0.0f, 0.1f);
            }
            fog_.emplace_back(x, y, speed, color_);
            fog_.emplace_back(x + 45.0f, y, speed, color_);
            fog_.emplace_back(x - 45.0f, y, speed, color_);
        }
    }

    Color32 color_;
    bool row_;
    int rowY_;
    std::vector<ProceduralFog> fog_;
};

// RainMaker: hasta 30 gotas de 16 px que caen en diagonal 8 ticks y salpican (6 píxeles blancos) al acabar.
class Weather::RainMaker {
public:
    explicit RainMaker(const EffectColors& c) : colors_{c.grayLight, c.gray, c.grayDark, c.white, c.cyan}, white_(c.white) {}
    void setSplashOnColor() { splashOnColor_ = true; }
    void setDuration(int d) { duration_ = d; }
    int duration() const { return duration_; }
    bool isRaining() const { return duration_ > 0; }

    void apply(Image& input, const Image* punchOut, std::vector<int>* log) {
        if (duration_ == 0 && drops_.empty()) return;
        if (current_ < static_cast<float>(kMaxDrops) && duration_ != 0) current_ += kIncrement;
        if (duration_ > 0) --duration_;
        else current_ -= kIncrement;
        if (static_cast<float>(drops_.size()) < current_) addDrop(input.width(), input.height());
        if (drops_.empty()) return;
        const int w = input.width(), h = input.height();
        const int size = w * h;
        Color32* pixels = input.data();
        auto transparent = [&](const Image* img, int index) { return index < 0 || index >= size || img->data()[index].a == 0; };
        std::vector<size_t> dead;
        for (size_t k = 0; k < drops_.size(); ++k) {
            Drop& d = drops_[k];
            d.y += kYSpeed;
            d.x += kXSpeed;
            --d.life;
            if (d.life <= 0 || d.y < 0 || d.y + kDropSize >= h || d.x - kDropSize < 0 || d.x >= w) {
                dead.push_back(k);
                const bool onImage = d.x >= 0 && d.x < w && d.y >= 0 && d.y < h;
                if (d.life > 0 || (splashOnColor_ && (!onImage || transparent(&input, d.y * w + d.x)))) continue;
                if (!punchOut || (onImage && transparent(punchOut, d.y * w + d.x))) {
                    for (int i = 0; i < 6; ++i) {
                        const int sx = d.x + rnd().range(-4, 4), sy = d.y + rnd().range(0, 4);
                        if (sx >= 0 && sx < w && sy >= 0 && sy < h) {  // (fuera, el original se salta)
                            input.at(sx, sy) = white_;
                            if (log) log->push_back(sy * w + sx);
                        }
                    }
                }
                continue;
            }
            int index = d.x + d.y * w;
            for (int j = 0; j < kDropSize; ++j) {
                index -= w - 1;  // (xSpeed != 0: en diagonal)
                if (index >= 0 && index < size && (!punchOut || punchOut->data()[index].a == 0)) {
                    pixels[index] = d.color;
                    if (log) log->push_back(index);
                }
            }
        }
        for (auto it = dead.rbegin(); it != dead.rend(); ++it) drops_.erase(drops_.begin() + static_cast<long>(*it));
    }

private:
    struct Drop {
        Color32 color;
        int x, y, life;
    };
    static constexpr int kMaxDrops = 30, kDropSize = 16, kXSpeed = 6, kYSpeed = -6;
    static constexpr float kIncrement = 0.05f;
    void addDrop(int w, int h) {
        const int x = rnd().range(0, w), y = rnd().range(0, h);
        drops_.push_back({colors_[rnd().range(0, 5)], x, y, 8});
    }
    Color32 colors_[5];
    Color32 white_;
    int duration_ = 0;
    float current_ = 0.0f;
    bool splashOnColor_ = false;
    std::vector<Drop> drops_;
};

Weather::Weather(const EffectColors& colors) : colors_(colors) {}

Weather::~Weather() = default;

void Weather::clearRain() { rain_.reset(); }

void Weather::applyEffect(Image& input, int xScrollOffset, int yScrollOffset, const Image* punchOut) {
    if (fog_) fog_->update(input, xScrollOffset, yScrollOffset, xScroll_, yScroll_, punchOut, writeLog_);
    if (fogRow_) fogRow_->update(input, xScrollOffset, yScrollOffset, xScroll_, yScroll_, punchOut, writeLog_);
    if (rain_) rain_->apply(input, punchOut, writeLog_);
    xScroll_ = 0;
    yScroll_ = 0;
}

std::string Weather::printDescription() const {
    if (isFoggy() && isRainy()) return "Fog and Rain";
    if (isFoggy()) return "Foggy";
    if (isRainy()) return "Raining";
    return "Overcast";
}

bool Weather::isRainy() const { return rain_ && rain_->isRaining(); }

int Weather::rainDuration() const { return rain_ ? rain_->duration() : 0; }

void Weather::setRain(int duration) {
    if (duration <= 0) clearRain();
    if (!rain_) rain_ = std::make_unique<RainMaker>(colors_);
    rain_->setDuration(duration);
}

void Weather::setFog(int) {
    if (!fog_) fog_ = std::make_unique<FogMaker>(colors_.blue, false, 0);
}

void Weather::clearFog() {
    fog_.reset();
    fogRow_.reset();
}

void Weather::setRainSplashOnColor() {
    if (rain_) rain_->setSplashOnColor();
}

void Weather::setFogRow(int yPosition) {
    if (!fogRow_) fogRow_ = std::make_unique<FogMaker>(colors_.blue, true, yPosition);
}

}  // namespace skald
