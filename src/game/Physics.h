#pragma once

#include <cmath>

#include "core/Random.h"

namespace skald {

// SkaldPhysicalObject.SkaldObjectPhysicsControl: posición dibujada de un objeto (en píxeles, y hacia arriba) que
// se acerca a su objetivo acelerando ("homing") o se desliza tras un empujón ("gliding"), más la altura (vadear,
// hierba alta) y la ocultación, que se ajustan de 1 en 1 por tick.
class PhysicsControl {
public:
    // Mathf.RoundToInt: redondeo al par en .5.
    int currentXInt() const { return static_cast<int>(std::nearbyint(currentX_)); }
    int currentYInt() const { return static_cast<int>(std::nearbyint(currentY_)); }
    int currentHeight() const { return currentHeight_; }
    int concealmentOffset() const { return currentConcealment_; }

    void jumpToPixelTarget() {
        currentX_ = targetX_;
        currentY_ = targetY_;
        currentHeight_ = targetHeight_;
        currentConcealment_ = targetConcealment_;
    }
    void setImpulse(float speed, float rotation) {
        currentSpeed_ = speed;
        rotation_ = rotation;
        gliding_ = true;
    }
    void clearStates() { gliding_ = false; }
    void setPosition(int x, int y) {
        currentX_ = static_cast<float>(x);
        currentY_ = static_cast<float>(y);
        targetX_ = static_cast<float>(x);
        targetY_ = static_cast<float>(y);
    }
    // applyImpulsePush: empuja a otro objeto en la dirección de este (1,5-2,5 px por tick).
    void applyImpulsePush(PhysicsControl& other, Random& random) const { other.setImpulse(random.rangeFloat(1.5f, 2.5f), rotation_); }
    float distanceToTarget() const {
        const float dx = targetX_ - currentX_, dy = targetY_ - currentY_;
        return std::sqrt(dx * dx + dy * dy);
    }
    void setTargetHeight(int height) { targetHeight_ = height; }
    void setConcealmentOffset(int target) { targetConcealment_ = target; }

    void setTarget(int x, int y, float maxSpeed) {
        if (homing_) return;
        maxSpeed_ = maxSpeed;
        targetX_ = static_cast<float>(x);
        targetY_ = static_cast<float>(y);
        if (distanceToTarget() > 32.0f) jumpToPixelTarget();
        else homing_ = true;
    }
    // setTarget(objeto): a medio camino hacia él (el amago de un ataque).
    void setTargetHalfway(int objectX, int objectY, float maxSpeed) {
        if (homing_) return;
        const int x = static_cast<int>(currentX_ + (static_cast<float>(objectX) - currentX_) * 0.5f);
        const int y = static_cast<int>(currentY_ + (static_cast<float>(objectY) - currentY_) * 0.5f);
        setTarget(x, y, maxSpeed);
    }
    void setPixelTargetInterpolated(int x, int y, float maxSpeed, float interpolation) {
        if (homing_ || interpolation <= 0.0f) return;
        x = static_cast<int>(std::nearbyint(currentX_ + (static_cast<float>(x) - currentX_) * interpolation));
        y = static_cast<int>(std::nearbyint(currentY_ + (static_cast<float>(y) - currentY_) * interpolation));
        setTarget(x, y, maxSpeed);
    }

    bool isDead() const { return gliding_; }  // tras un empujón ya no busca su sitio
    bool isMoving() const {
        if (isDead()) return false;
        if (currentSpeed_ != 0.0f) return true;
        return !(currentX_ == targetX_ && currentY_ == targetY_);
    }
    void clearHoming() { homing_ = false; }

    void update() {
        if (currentHeight_ < targetHeight_) ++currentHeight_;
        if (currentHeight_ > targetHeight_) --currentHeight_;
        if (currentConcealment_ < targetConcealment_) ++currentConcealment_;
        if (currentConcealment_ > targetConcealment_) --currentConcealment_;
        if (gliding_ && currentSpeed_ > 0.0f) currentSpeed_ -= kDrag;
        if (currentSpeed_ < 0.0f + kDeadSpace) currentSpeed_ = 0.0f;
        if (homing_ && !gliding_) {
            // homeTowards: el ángulo se mide desde las posiciones redondeadas.
            rotation_ = std::atan2(targetX_ - static_cast<float>(currentXInt()), targetY_ - static_cast<float>(currentYInt()));
            if (currentX_ < targetX_ + maxSpeed_ && currentX_ > targetX_ - maxSpeed_ && currentY_ < targetY_ + maxSpeed_ &&
                currentY_ > targetY_ - maxSpeed_) {
                jumpToPixelTarget();
                currentSpeed_ = 0.0f;
            } else {
                if (currentSpeed_ < maxSpeed_) currentSpeed_ += kAcceleration;
                if (currentSpeed_ > maxSpeed_) currentSpeed_ = maxSpeed_;
            }
        }
        currentX_ += std::sin(rotation_) * currentSpeed_;
        currentY_ += std::cos(rotation_) * currentSpeed_;
    }

private:
    static constexpr float kAcceleration = 2.0f;
    static constexpr float kDrag = 0.2f;
    static constexpr float kDeadSpace = 0.11f;

    float currentX_ = 0.0f, currentY_ = 0.0f;
    float targetX_ = 0.0f, targetY_ = 0.0f;
    float rotation_ = 0.0f;
    float currentSpeed_ = 0.0f;
    float maxSpeed_ = 8.0f;
    bool homing_ = false;
    bool gliding_ = false;
    int targetHeight_ = 0, targetConcealment_ = 0;
    int currentHeight_ = 0, currentConcealment_ = 0;
};

}  // namespace skald
