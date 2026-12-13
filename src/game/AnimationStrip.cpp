#include "game/AnimationStrip.h"

namespace skald {

AnimationStrip::AnimationStrip(float fps, bool randomStartingFrame) {
    def_.frames = {0, 1, 2, 3};
    def_.fps = fps;
    start(randomStartingFrame);
}

AnimationStrip::AnimationStrip(const AnimationDef& def) : def_(def) {
    if (def_.frames.empty()) def_.frames = {0};
    start(def_.randomStartingFrame);
}

void AnimationStrip::start(bool randomStartingFrame) {
    // AnimationStrip.setStartingConditions
    if (def_.fps == 0.0f) def_.fps = 1.0f;
    maxTick_ = 60.0f / def_.fps;
    if (randomStartingFrame) current_ = visualRandom().range(0, static_cast<int>(def_.frames.size()));
}

void AnimationStrip::tick() {
    if (dead_) return;
    tick_ += 1.0f;
    if (tick_ > maxTick_) {
        tick_ = 0.0f;
        if (def_.randomFrameLength) maxTick_ = 60.0f / def_.fps * visualRandom().rangeFloat(0.5f, 1.5f);
        nextFrame();
    }
}

void AnimationStrip::nextFrame() {
    const int count = static_cast<int>(def_.frames.size());
    ++current_;
    if (current_ >= count && !def_.looping) {
        dead_ = true;
        current_ = count - 1;
        return;
    }
    if (def_.nonLinear) current_ = visualRandom().range(0, count);
    else if (current_ < 0 || current_ >= count) current_ = 0;
}

int AnimationStrip::frame() const {
    if (dead_ && !def_.looping) return def_.frames.back();
    return def_.frames[current_];
}

}  // namespace skald
