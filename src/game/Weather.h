#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Image.h"
#include "game/VisualEffects.h"

namespace skald {

// WeatherEffectsControl: niebla (bancos que ondulan y se desplazan), una fila de niebla fija y lluvia (gotas en
// diagonal que salpican al acabar). Se pinta sobre una imagen; 'punchOut' (opcional) protege sus píxeles opacos.
class Weather {
public:
    explicit Weather(const EffectColors& colors);
    ~Weather();

    void applyEffect(Image& input, int xScrollOffset, int yScrollOffset, const Image* punchOut = nullptr);
    void setXScroll(int value) { xScroll_ = value; }
    void setYScroll(int value) { yScroll_ = value; }
    std::string printDescription() const;
    bool isFoggy() const { return fog_ != nullptr; }
    bool isRainy() const;
    int rainDuration() const;  // RainMaker.getDuration (0 sin lluvia)
    bool active() const { return fog_ || fogRow_ || rain_; }

    void setRain(int duration);
    void clearRain();
    void setFog(int value);
    void clearFog();
    void setRainSplashOnColor();
    void setFogRow(int yPosition);
    // Apunta en 'log' el índice de cada píxel que se pinta (para no recorrer luego la imagen entera). Nulo = no.
    void setWriteLog(std::vector<int>* log) { writeLog_ = log; }

    class FogMaker;
    class RainMaker;

private:
    const EffectColors& colors_;
    std::unique_ptr<RainMaker> rain_;
    std::unique_ptr<FogMaker> fog_, fogRow_;
    int xScroll_ = 0, yScroll_ = 0;
    std::vector<int>* writeLog_ = nullptr;
};

}  // namespace skald
