#pragma once

#include <algorithm>
#include <cmath>

namespace skald {

// LightLevelControl: un nivel de luz que se funde hacia su objetivo en 'fadeFrames' ticks, más la luz temporal de
// los efectos (fuegos, destellos de hechizos…), que se borra en cada dibujado y se vuelve a poner.
class LightLevel {
public:
    explicit LightLevel(float fadeFrames = 15.0f) : fadeFrames_(fadeFrames) {}
    bool isIlluminated() const { return level() > 0.5f; }
    float level() const { return std::clamp(level_ + effects_, 0.0f, 1.0f); }  // getLightLevel
    float target() const { return target_; }
    void setLightLevel(float value) {  // solo sube el objetivo
        if (value <= target_) return;
        target_ = std::clamp(value, 0.0f, 1.0f);
        fadeDelta_ = (target_ - level_) / fadeFrames_;
    }
    void clearIlluminated() {
        target_ = 0.0f;
        if (level_ != 0.0f) fadeDelta_ = (target_ - level_) / fadeFrames_;
        else fadeDelta_ = 0.0f;
    }
    void setLightEffectsLevel(float value) {  // solo sube
        value = std::clamp(value, 0.0f, 1.0f);
        if (value > effects_) effects_ = value;
    }
    void clearLightEffects() { effects_ = 0.0f; }
    void update() {  // updateLightLevel
        if (target_ == level_) return;
        level_ += fadeDelta_;
        const float step = std::fabs(fadeDelta_);
        if (level_ < target_ + step && level_ > target_ - step) {
            level_ = target_;
            fadeDelta_ = 0.0f;
        }
        level_ = std::clamp(level_, 0.0f, 1.0f);
    }

private:
    float level_ = 0.0f;
    float target_ = 0.0f;
    float effects_ = 0.0f;
    float fadeDelta_ = 1.0f;
    float fadeFrames_ = 15.0f;
};

}  // namespace skald
