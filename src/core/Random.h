#pragma once

#include <cstdint>

namespace skald {

// Generador pseudoaleatorio rápido (xorshift32) para efectos visuales, como UnityEngine.Random en el original.
// Con semilla fija es determinista (útil para las capturas de prueba).
class Random {
public:
    explicit Random(uint32_t seed = 0x12345678u) { setSeed(seed); }
    void setSeed(uint32_t seed) { state_ = seed ? seed : 0x12345678u; }

    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    // Entero en [min, max) como Random.Range(int, int). Multiplica y desplaza en vez de usar '%': la CPU de
    // la Vita (Cortex-A9) no tiene división entera por hardware y esto se llama una vez por píxel en los fundidos.
    int range(int min, int max) {
        if (max <= min) return min;
        const uint64_t scaled = static_cast<uint64_t>(next()) * static_cast<uint32_t>(max - min);
        return min + static_cast<int>(scaled >> 32);
    }
    // Real en [min, max) como Random.Range(float, float).
    float rangeFloat(float min, float max) {
        const float unit = static_cast<float>(next() >> 8) * (1.0f / 16777216.0f);  // 24 bits: [0, 1)
        return min + (max - min) * unit;
    }

private:
    uint32_t state_;
};

// Generador compartido por los efectos visuales.
Random& visualRandom();

}  // namespace skald
