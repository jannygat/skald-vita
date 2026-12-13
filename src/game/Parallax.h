#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "game/VisualEffects.h"

namespace skald {

// ParallaxControl: capas que se desplazan de −grado a +grado (con "arrivalScroll", frenando al llegar) y se
// mueven hacia su objetivo; se dibujan en orden sobre un lienzo de 480x270 que no se borra nunca. Lo usan las
// escenas animadas y el fondo de los menús (con capas de niebla y de lluvia).
class ParallaxControl {
public:
    ParallaxControl(Assets& assets, const EffectColors& colors);
    ~ParallaxControl();

    void setBasePath(const std::string& folder);  // images/cutscenes/<folder>/
    void addLayer(const CutSceneDef::Layer& raw);
    void addLayer(const std::string& name, int xDegree, int yDegree);
    void addRainLayer(const std::string& name, int xDegree, int yDegree);
    void addFogLayer(int xDegree, int yDegree, int height);
    void setParallaxSpeedRatio(int ratio);
    void toggleArrivalScroll();
    void setRaining();
    void togglePan() { panLeft_ = !panLeft_; }
    // drawAndGetOutput: un tick de todas las capas y su dibujo.
    const Image& drawAndGetOutput();

    class Layer;

private:
    Assets& assets_;
    const EffectColors& colors_;
    std::string basePath_ = "images/backgrounds/";
    std::vector<std::unique_ptr<Layer>> layers_;
    Image output_;
    bool panLeft_ = false;
};

}  // namespace skald
