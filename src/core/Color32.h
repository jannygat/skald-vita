#pragma once

#include <cstdint>

namespace skald {

// Mismo layout en memoria que Color32 de Unity (r, g, b, a): un píxel = 4 bytes.
struct Color32 {
    uint8_t r = 0, g = 0, b = 0, a = 0;
};

constexpr Color32 kTransparent{0, 0, 0, 0};
constexpr Color32 kBlack{0, 0, 0, 255};
constexpr Color32 kWhite{255, 255, 255, 255};

}  // namespace skald
