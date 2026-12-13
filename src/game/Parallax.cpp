#include "game/Parallax.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/Weather.h"

namespace skald {

namespace {
constexpr int kWidth = 480, kHeight = 270;
}

// ParallaxControl.ParallaxLayer
class ParallaxControl::Layer {
public:
    Layer(const Image* texture, float horizontal, float vertical) : texture_(texture) {
        maxX_ = horizontal;
        maxY_ = vertical;
        xScroll_ = -maxX_;
        yScroll_ = -maxY_;
        setParallaxSpeedRatio(15);
        if (texture_) buildRuns();
    }
    virtual ~Layer() = default;

    void setTarget(const CutSceneDef::Layer& raw) {
        xBase_ = static_cast<float>(raw.xBase);
        yBase_ = static_cast<float>(raw.yBase);
        xTarget_ = static_cast<float>(raw.xTarget);
        yTarget_ = static_cast<float>(raw.yTarget);
        homing_ = raw.homingSpeed;
    }
    void setParallaxSpeedRatio(int ratio) {
        speedRatio_ = static_cast<float>(ratio);
        updateScrollSpeed(1.0f, 1.0f);
    }
    void toggleArrivalScroll() { arrivalScroll_ = true; }
    virtual void setRaining() {}

    void update(float horizontal, float vertical) {
        // updateParallax
        if (arrivalScroll_) updateScrollSpeed(horizontal, vertical);
        xScroll_ += xSpeed_;
        yScroll_ += ySpeed_;
        // updateGeneralMovement
        if (xTarget_ > xBase_) {
            if (xSpeed_ >= 0.0f) xBase_ += homing_;
        } else if (xTarget_ < xBase_ && xSpeed_ <= 0.0f) {
            xBase_ -= homing_;
        }
        if (yTarget_ > yBase_) {
            if (ySpeed_ >= 0.0f) yBase_ += homing_;
        } else if (yTarget_ < yBase_ && ySpeed_ <= 0.0f) {
            yBase_ -= homing_;
        }
    }

    virtual void draw(Image& target) {
        // texture.applyOverlay((int)xBase + (int)xScroll, (int)yBase + (int)yScroll, target): por tramos opacos.
        if (!texture_) return;
        drawRuns(*texture_, target, static_cast<int>(xBase_) + static_cast<int>(xScroll_), static_cast<int>(yBase_) + static_cast<int>(yScroll_));
    }

protected:
    // Copia de 'source' (del tamaño de la textura) los tramos donde la textura es opaca.
    void drawRuns(const Image& source, Image& target, int dx, int dy) const {
        for (int sy = 0; sy < source.height(); ++sy) {
            const int ty = dy + sy;
            if (ty < 0 || ty >= target.height()) continue;
            const Color32* src = &source.at(0, sy);
            Color32* dst = &target.at(0, ty);
            for (const auto& [x0, x1] : runs_[static_cast<size_t>(sy)]) {
                const int a = std::max(x0 + dx, 0), b = std::min(x1 + dx, target.width());
                if (a < b) std::memcpy(dst + a, src + (a - dx), static_cast<size_t>(b - a) * sizeof(Color32));
            }
        }
    }
    int scrollX() const { return static_cast<int>(xScroll_); }
    int scrollY() const { return static_cast<int>(yScroll_); }
    const Image* texture_;

private:
    void buildRuns() {
        runs_.resize(static_cast<size_t>(texture_->height()));
        for (int y = 0; y < texture_->height(); ++y) {
            const Color32* row = &texture_->at(0, y);
            for (int x = 0; x < texture_->width();) {
                if (row[x].a == 0) {
                    ++x;
                    continue;
                }
                int end = x;
                while (end < texture_->width() && row[end].a != 0) ++end;
                runs_[static_cast<size_t>(y)].push_back({x, end});
                x = end;
            }
        }
    }
    void updateScrollSpeed(float horizontal, float vertical) {
        const float xTarget = -maxX_ + maxX_ * 2.0f * horizontal;
        const float yTarget = -maxY_ + maxY_ * 2.0f * vertical;
        const float dx = xTarget - xScroll_, dy = yTarget - yScroll_;
        xSpeed_ = std::fabs(dx) <= 1.0f ? 0.0f : dx / speedRatio_;
        ySpeed_ = std::fabs(dy) <= 1.0f ? 0.0f : dy / speedRatio_;
    }

    std::vector<std::vector<std::pair<int, int>>> runs_;
    float xScroll_ = 0, yScroll_ = 0, xBase_ = 0, yBase_ = 0, xTarget_ = 0, yTarget_ = 0, homing_ = 0;
    float maxX_ = 0, maxY_ = 0, xSpeed_ = 0, ySpeed_ = 0, speedRatio_ = 15;
    bool arrivalScroll_ = false;
};

namespace {

// FogParallaxLayer: una fila de niebla a una altura, en su propio lienzo que se borra en cada dibujado. La niebla
// solo pinta una franja de filas: se borran y se copian solo esas (mismo resultado que con el lienzo entero).
class FogLayer : public ParallaxControl::Layer {
public:
    FogLayer(const EffectColors& colors, float horizontal, float vertical, int height)
        : Layer(nullptr, horizontal, vertical), weather_(colors), canvas_(kWidth, kHeight) {
        weather_.setFogRow(height);
        weather_.setWriteLog(&written_);
    }
    void draw(Image& target) override {
        // canvas_.clear(): las filas que se pintaron la última vez (el resto sigue transparente).
        for (int y = firstRow_; y <= lastRow_; ++y) std::fill_n(&canvas_.at(0, y), kWidth, kTransparent);
        written_.clear();
        weather_.applyEffect(canvas_, 0, 0);
        firstRow_ = 0;
        lastRow_ = -1;
        if (written_.empty()) return;
        const auto [lo, hi] = std::minmax_element(written_.begin(), written_.end());
        firstRow_ = *lo / kWidth;
        lastRow_ = *hi / kWidth;
        // canvas_.drawOnto(target, scrollX(), scrollY()), solo en esas filas.
        const int dx = scrollX(), dy = scrollY();
        const int x0 = std::max(0, -dx), x1 = std::min(kWidth, target.width() - dx);
        for (int y = firstRow_; y <= lastRow_; ++y) {
            const int ty = y + dy;
            if (ty < 0 || ty >= target.height() || x0 >= x1) continue;
            const Color32* src = &canvas_.at(0, y);
            Color32* dst = &target.at(0, ty) + dx;
            for (int x = x0; x < x1; ++x) {
                if (src[x].a != 0) dst[x] = src[x];
            }
        }
    }

private:
    Weather weather_;
    Image canvas_;
    std::vector<int> written_;
    int firstRow_ = 0, lastRow_ = -1;
};

// RainParallaxLayer: su imagen con lluvia encima (que solo salpica sobre la imagen) cuando llueve.
class RainLayer : public ParallaxControl::Layer {
public:
    RainLayer(const EffectColors& colors, const Image* texture, float horizontal, float vertical)
        : Layer(texture, horizontal, vertical), weather_(colors), output_(texture->width(), texture->height()) {}
    void setRaining() override { raining_ = true; }
    void draw(Image& target) override {
        // output_.clear() + texture.drawOnto(output_): una copia (los píxeles transparentes ya son (0,0,0,0)).
        texture_->copyOnto(output_, 0, 0);
        written_.clear();
        if (raining_) {
            weather_.setRain(100);
            weather_.setRainSplashOnColor();
            weather_.setWriteLog(&written_);
            weather_.applyEffect(output_, 0, 0);
        }
        // output_.drawOnto(target, scrollX(), scrollY()): los tramos opacos de la textura y los píxeles de la lluvia.
        const int dx = scrollX(), dy = scrollY();
        drawRuns(output_, target, dx, dy);
        const int w = output_.width();
        const Color32* src = output_.data();
        for (int index : written_) {
            const int x = index % w + dx, y = index / w + dy;
            if (x >= 0 && x < target.width() && y >= 0 && y < target.height() && src[index].a != 0) target.at(x, y) = src[index];
        }
    }

private:
    Weather weather_;
    Image output_;
    std::vector<int> written_;
    bool raining_ = false;
};

}  // namespace

ParallaxControl::ParallaxControl(Assets& assets, const EffectColors& colors)
    : assets_(assets), colors_(colors), output_(kWidth, kHeight) {}

ParallaxControl::~ParallaxControl() = default;

void ParallaxControl::setBasePath(const std::string& folder) { basePath_ = "images/cutscenes/" + folder + "/"; }

void ParallaxControl::addLayer(const CutSceneDef::Layer& raw) {
    if (raw.imagePath.empty()) return;
    if (const Image* image = assets_.image(basePath_ + raw.imagePath)) {
        auto layer = std::make_unique<Layer>(image, static_cast<float>(raw.xDegree), static_cast<float>(raw.yDegree));
        layer->setTarget(raw);
        layers_.push_back(std::move(layer));
    }
}

void ParallaxControl::addLayer(const std::string& name, int xDegree, int yDegree) {
    if (const Image* image = assets_.image(basePath_ + name)) {
        layers_.push_back(std::make_unique<Layer>(image, static_cast<float>(xDegree), static_cast<float>(yDegree)));
    }
}

void ParallaxControl::addRainLayer(const std::string& name, int xDegree, int yDegree) {
    if (const Image* image = assets_.image(basePath_ + name)) {
        layers_.push_back(std::make_unique<RainLayer>(colors_, image, static_cast<float>(xDegree), static_cast<float>(yDegree)));
    }
}

void ParallaxControl::addFogLayer(int xDegree, int yDegree, int height) {
    layers_.push_back(std::make_unique<FogLayer>(colors_, static_cast<float>(xDegree), static_cast<float>(yDegree), height));
}

void ParallaxControl::setParallaxSpeedRatio(int ratio) {
    for (auto& l : layers_) l->setParallaxSpeedRatio(ratio);
}

void ParallaxControl::toggleArrivalScroll() {
    for (auto& l : layers_) l->toggleArrivalScroll();
}

void ParallaxControl::setRaining() {
    for (auto& l : layers_) l->setRaining();
}

const Image& ParallaxControl::drawAndGetOutput() {
    const float degree = panLeft_ ? 0.0f : 1.0f;  // getHorizontalDegree / getVerticalDegree
    for (auto& l : layers_) l->update(degree, degree);
    for (auto& l : layers_) l->draw(output_);
    return output_;
}

}  // namespace skald
