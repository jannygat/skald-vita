#include "game/MapEffects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/Map.h"

namespace skald {

namespace {
// Píxel como entero de 32 bits (r,g,b,a en little-endian) sin romper el "strict aliasing" con Color32.
using Pixel32 = uint32_t __attribute__((may_alias));

bool transparentAt(const Image& image, int index) {  // TextureData.isPixelTransparent(int)
    if (index < 0 || index >= image.width() * image.height()) return false;
    return image.data()[index].a == 0;
}
}  // namespace

// ---------------------------------------------------------------------------------------------
// OpaqueSpans

namespace {
// ¿Los 4 píxeles desde p tienen alfa distinto de 0? (sin saltos)
inline bool allOpaque4(const Pixel32* p) {
    return ((static_cast<uint32_t>((p[0] >> 24) != 0) & static_cast<uint32_t>((p[1] >> 24) != 0) &
             static_cast<uint32_t>((p[2] >> 24) != 0) & static_cast<uint32_t>((p[3] >> 24) != 0))) != 0;
}
inline bool allTransparent4(const Pixel32* p) { return ((p[0] | p[1] | p[2] | p[3]) >> 24) == 0; }
}  // namespace

void OpaqueSpans::build(const Image& image) {
    // Las zonas grandes transparentes u opacas se recorren de 4 en 4 píxeles (mismos tramos).
    spans_.clear();
    const auto* p = reinterpret_cast<const Pixel32*>(image.data());
    const int n = image.width() * image.height();
    for (int i = 0; i < n;) {
        while (i + 4 <= n && allTransparent4(p + i)) i += 4;
        while (i < n && (p[i] >> 24) == 0) ++i;
        if (i >= n) break;
        const int start = i;
        while (i + 4 <= n && allOpaque4(p + i)) i += 4;
        while (i < n && (p[i] >> 24) != 0) ++i;
        spans_.emplace_back(start, i);
    }
}

void OpaqueSpans::buildBothOpaque(const Image& a, const Image& b, std::vector<int>* differing) {
    // Una sola pasada: tramos opacos en las dos imágenes y, si se pide, píxeles cuya transparencia difiere.
    spans_.clear();
    if (differing) differing->clear();
    const auto* pa = reinterpret_cast<const Pixel32*>(a.data());
    const auto* pb = reinterpret_cast<const Pixel32*>(b.data());
    const int n = std::min(a.width() * a.height(), b.width() * b.height());
    int spanStart = -1;
    for (int i = 0; i < n; ++i) {
        // Bloques de 4 píxeles iguales en las dos (opacos o transparentes): de golpe.
        while (i + 4 <= n) {
            if (allOpaque4(pa + i) && allOpaque4(pb + i)) {
                if (spanStart < 0) spanStart = i;
            } else if (allTransparent4(pa + i) && allTransparent4(pb + i)) {
                if (spanStart >= 0) {
                    spans_.emplace_back(spanStart, i);
                    spanStart = -1;
                }
            } else {
                break;
            }
            i += 4;
        }
        if (i >= n) break;
        const bool opaqueA = (pa[i] >> 24) != 0, opaqueB = (pb[i] >> 24) != 0;
        if (opaqueA && opaqueB) {
            if (spanStart < 0) spanStart = i;
            continue;
        }
        if (spanStart >= 0) {
            spans_.emplace_back(spanStart, i);
            spanStart = -1;
        }
        if (differing && opaqueA != opaqueB) differing->push_back(i);
    }
    if (spanStart >= 0) spans_.emplace_back(spanStart, n);
}

void OpaqueSpans::drawOnto(const Image& source, Image& target) const {
    const Color32* src = source.data();
    Color32* dst = target.data();
    for (const auto& [start, end] : spans_) {  // cada tramo es opaco entero: se copia de golpe
        std::memcpy(static_cast<void*>(dst + start), src + start, static_cast<size_t>(end - start) * sizeof(Color32));
    }
}

void OpaqueSpans::drawNightOverlay(const Image& source, Image& target) const {
    // Píxeles como enteros de 32 bits (r,g,b,a en little-endian): "ni negro ni transparente" =
    // alfa distinto de 0 y algún canal RGB distinto de 0.
    // Sin saltos (se escribe siempre, el mismo valor si no toca) para que el compilador lo vectorice con NEON.
    const auto* src = reinterpret_cast<const Pixel32*>(source.data());
    auto* dst = reinterpret_cast<Pixel32*>(target.data());
    for (const auto& [start, end] : spans_) {
        const Pixel32* __restrict s = src + start;
        Pixel32* __restrict d = dst + start;
        const int n = end - start;
        for (int i = 0; i < n; ++i) {
            const uint32_t p = d[i];
            const uint32_t replace = 0u - (static_cast<uint32_t>((p >> 24) != 0) & static_cast<uint32_t>((p & 0x00FFFFFFu) != 0));
            d[i] = (s[i] & replace) | (p & ~replace);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// CellularOverlay

CellularOverlay::CellularOverlay(int width, int height, int baseChance, int neighbourWeight)
    : baseChance_(baseChance),
      neighbourWeight_(neighbourWeight),
      old_(width, height),
      new_(width, height),
      current_(width, height),  // mismo tamaño en las cuatro: start() las intercambia
      target_(width, height) {}

void CellularOverlay::start() {
    // Intercambio en vez de copia: old_/new_ se vuelven a dibujar (o se reutiliza target_) antes del próximo start.
    std::swap(current_, old_);
    std::swap(target_, new_);
    hasCurrent_ = true;
    transitioning_ = true;
    filled_.clear();
    bothOpaque_.buildBothOpaque(current_, target_, &changing_);
}

bool CellularOverlay::testUndrawnNeighbours(int i, Random& random) const {
    int chance = baseChance_;
    const int w = current_.width();
    if (transparentAt(current_, i - 1)) chance += neighbourWeight_;
    if (transparentAt(current_, i + 1)) chance += neighbourWeight_;
    if (transparentAt(current_, i + w)) chance += neighbourWeight_;
    if (transparentAt(current_, i - w)) chance += neighbourWeight_;
    return chance != 0 && random.range(0, 100) < chance;
}

bool CellularOverlay::testDrawnNeighbours(int i, Random& random) const {
    // Igual que el original: fuera de la imagen cuenta como "dibujado" (salvo a la izquierda del píxel 0).
    int chance = baseChance_;
    const int w = current_.width();
    if (i != 0 && !transparentAt(current_, i - 1)) chance += neighbourWeight_;
    if (!transparentAt(current_, i + 1)) chance += neighbourWeight_;
    if (!transparentAt(current_, i + w)) chance += neighbourWeight_;
    if (!transparentAt(current_, i - w)) chance += neighbourWeight_;
    return chance != 0 && random.range(0, 100) < chance;
}

void CellularOverlay::apply(Image& canvas, Random& random) {
    if (!hasCurrent_) return;
    if (!transitioning_) {
        spans_.drawNightOverlay(current_, canvas);
        return;
    }
    // Durante la transición el original dibuja todo píxel opaco de current_ (sin mirar si el destino es negro).
    // Los opacos en ambas imágenes no cambian: se copian por tramos; los ya rellenados, de uno en uno.
    Color32* cur = current_.data();
    const Color32* tgt = target_.data();
    Color32* out = canvas.data();
    bothOpaque_.drawOnto(current_, canvas);
    for (int j : filled_) out[j] = cur[j];

    const bool done = changing_.empty();  // el original termina tras una pasada sin píxeles distintos
    size_t keep = 0;
    for (size_t n = 0; n < changing_.size(); ++n) {
        const int j = changing_[n];
        if (tgt[j].a == 0) {  // hay que borrar este píxel de niebla
            if (testUndrawnNeighbours(j, random)) cur[j] = tgt[j];
            out[j] = cur[j];  // el original lo dibuja este tick aunque se acabe de borrar
            if (cur[j].a != 0) changing_[keep++] = j;
        } else {  // hay que pintar este píxel de niebla
            if (testDrawnNeighbours(j, random)) cur[j] = tgt[j];
            if (cur[j].a == 0) changing_[keep++] = j;
            else filled_.push_back(j);  // se dibuja a partir del siguiente tick, como en el original
        }
    }
    changing_.resize(keep);
    if (done) {
        current_ = target_;
        transitioning_ = false;
        spans_.build(current_);
    }
}

void CellularOverlay::finish() {
    if (!transitioning_) return;
    current_ = target_;
    transitioning_ = false;
    spans_.build(current_);
}

// ---------------------------------------------------------------------------------------------
// ForegroundFader

ForegroundFader::ForegroundFader(int width, int height) : current_(width, height), target_(width, height) {}

void ForegroundFader::reset() {
    fadeIn_ = false;
    transitioning_ = false;
    current_.clear();
    spans_.build(current_);
}

void ForegroundFader::startTransition() {
    transitioning_ = true;
    filled_.clear();
    bothOpaque_.buildBothOpaque(current_, target_, &changing_);
}

void ForegroundFader::setFadeInImage(const Image& image, bool imageChanged) {
    if (!fadeIn_) {
        fadeIn_ = true;
        current_.clear();
        target_ = image;
        startTransition();
    } else if (imageChanged || transitioning_) {  // si no, current_ ya es esa imagen
        current_ = image;
        transitioning_ = false;
        spans_.build(current_);
    }
}

void ForegroundFader::setFadeOutImage(const Image& image, bool imageChanged) {
    (void)imageChanged;  // al desvanecerse, la imagen solo importa al empezar
    if (fadeIn_) {
        fadeIn_ = false;
        current_ = image;
        target_.clear();
        startTransition();
    } else if (transitioning_) {  // si no, current_ ya está vacía
        current_.clear();
        transitioning_ = false;
        spans_.build(current_);
    }
}

void ForegroundFader::apply(Image& canvas, Random& random) {
    if (!transitioning_) {
        spans_.drawOnto(current_, canvas);
        return;
    }
    Color32* cur = current_.data();
    const Color32* tgt = target_.data();
    Color32* out = canvas.data();
    bothOpaque_.drawOnto(current_, canvas);
    for (int j : filled_) out[j] = cur[j];

    const bool done = changing_.empty();
    size_t keep = 0;
    for (size_t n = 0; n < changing_.size(); ++n) {
        const int j = changing_[n];
        if (random.range(0, 100) < 15) cur[j] = tgt[j];
        if (cur[j].a != 0) out[j] = cur[j];
        if ((tgt[j].a == 0) != (cur[j].a == 0)) changing_[keep++] = j;  // sigue pendiente
        else if (cur[j].a != 0) filled_.push_back(j);                   // ya opaco en ambas
    }
    changing_.resize(keep);
    if (done) {
        current_ = target_;
        transitioning_ = false;
        spans_.build(current_);
    }
}

// ---------------------------------------------------------------------------------------------
// Oscuridad

namespace {

constexpr float kBaseDarkness = 0.1f;      // DarknessControl.baseDarknessScalar
constexpr float kBaseDarknessBlue = 0.7f;  // el azul se oscurece menos: noche azulada

// DarknessControl.colorBuffer: caché de (valor * escala) por índice de escala.
uint8_t gScaleCache[521][256];
// Cuántas veces se ha guardado un valor nuevo en la caché (para saber si un resultado 0 sigue valiendo).
uint32_t gScaleCacheGeneration = 0;
// Algún valor de la casilla en curso dio 0 sin guardarse (se recalcula cada vez: puede cambiar si otra
// casilla con la misma fila de la caché guarda después un valor distinto de 0).
bool gZeroResult = false;

// scaleByte con la fila de la caché ya elegida. Un 0 en la caché significa "sin calcular" (como en el
// original), así que los valores que dan 0 se recalculan cada vez.
inline uint32_t scaleByte(uint8_t* row, uint32_t value, float scale) {
    uint8_t cached = row[value];
    if (cached == 0 && value != 0) {
        cached = static_cast<uint8_t>(std::clamp(static_cast<float>(value) * scale, 0.0f, 255.0f));
        row[value] = cached;
        if (cached != 0) ++gScaleCacheGeneration;
        else gZeroResult = true;
    }
    return cached;
}

int roundToInt(float v) { return static_cast<int>(std::nearbyint(v)); }

constexpr int kDarkSize = 18;

// Patrón de damero de los bordes de DarknessControl.colorInTile, precalculado: en el original 'flag'
// alterna por columna (i) y 'flag2' por fila (j); con 18 (par) iteraciones, flag = (i par) y flag2 = (j par).
struct DarknessMask {
    bool apply[kDarkSize][kDarkSize];  // [j][i]
    DarknessMask() {
        constexpr int last = kDarkSize - 1, beforeLast = kDarkSize - 2;
        for (int i = 0; i < kDarkSize; ++i) {
            const bool flag = (i % 2) == 0;
            for (int j = 0; j < kDarkSize; ++j) {
                const bool flag2 = (j % 2) == 0;
                apply[j][i] = (flag || j != 0) && (!flag || j != 1) && (!flag || j != beforeLast) && (flag || j != last) &&
                              (flag2 || i != 0) && (!flag2 || i != 1) && (!flag2 || i != beforeLast) && (flag2 || i != last);
            }
        }
    }
};
const DarknessMask kDarknessMask;

// El mismo patrón como tramos de columnas por fila: [i0, i1).
struct DarknessRuns {
    int count[kDarkSize] = {};
    int run[kDarkSize][kDarkSize][2] = {};
    DarknessRuns() {
        for (int j = 0; j < kDarkSize; ++j) {
            for (int i = 0; i < kDarkSize;) {
                if (!kDarknessMask.apply[j][i]) {
                    ++i;
                    continue;
                }
                const int start = i;
                while (i < kDarkSize && kDarknessMask.apply[j][i]) ++i;
                run[j][count[j]][0] = start;
                run[j][count[j]][1] = i;
                ++count[j];
            }
        }
    }
};
const DarknessRuns kDarknessRuns;

// Resultado de la última vez de cada casilla interior (ver applyDarkness): si su zona de 18x18 y su nivel de
// luz no han cambiado, el resultado es el mismo y basta con copiarlo.
struct DarkTileMemo {
    bool valid = false;
    bool zeroResult = false;
    uint32_t generation = 0;
    float level = 0.0f;
    uint32_t in[kDarkSize * kDarkSize];
    uint32_t out[kDarkSize * kDarkSize];
};
std::vector<DarkTileMemo> gDarkMemo;
int gDarkMemoColumns = 0, gDarkMemoRows = 0;

void colorInTile(Image& target, int x, int y, float level) {
    // DarknessControl.colorInTile: zona de 18x18 alrededor de la casilla con los bordes en damero, para que
    // las casillas vecinas se mezclen. Mismos píxeles e índices lineales que el original (incluido el "salto"
    // de fila en el borde izquierdo), pero recorridos fila a fila: el original iba por columnas, y en la Vita
    // saltar 1600 bytes por píxel desperdicia la caché. El orden dentro de una casilla no cambia el resultado.
    const float scale = kBaseDarkness + (1.0f - kBaseDarkness) * level;
    const float scaleBlue = kBaseDarknessBlue + (1.0f - kBaseDarknessBlue) * level;
    const int index = roundToInt(scale * 256.0f);
    const int indexBlue = roundToInt(scaleBlue * 256.0f) + 260;
    uint8_t* rowRG = gScaleCache[index];
    uint8_t* rowB = gScaleCache[indexBlue];
    const int width = target.width();
    const int length = width * target.height();
    auto* px = reinterpret_cast<Pixel32*>(target.data());
    const int start = ((y - 2) * width + (x - 2)) - width;
    for (int j = 0; j < kDarkSize; ++j) {
        const int rowStart = start + (j + 1) * width;
        // Píxeles iguales seguidos (muy frecuentes en el pixel art) dan el mismo resultado: se reutiliza.
        uint32_t lastIn = 0, lastOut = 0;
        for (int r = 0; r < kDarknessRuns.count[j]; ++r) {
            // El original termina la casilla al primer índice fuera del lienzo; con nuestro lienzo de 25x19
            // casillas ninguna zona llega a salirse por arriba, así que basta con recortar.
            const int k0 = std::max(rowStart + kDarknessRuns.run[j][r][0], 0);
            const int k1 = std::min(rowStart + kDarknessRuns.run[j][r][1], length);
            for (int k = k0; k < k1; ++k) {
                const uint32_t p = px[k];
                if ((p & 0x00FFFFFFu) == 0) continue;  // el negro sigue negro: ahorra las búsquedas
                if (p == lastIn) {
                    px[k] = lastOut;
                    continue;
                }
                const uint32_t o = (p & 0xFF000000u) | scaleByte(rowRG, p & 0xFFu, scale) |
                                   (scaleByte(rowRG, (p >> 8) & 0xFFu, scale) << 8) |
                                   (scaleByte(rowB, (p >> 16) & 0xFFu, scaleBlue) << 16);
                px[k] = o;
                lastIn = p;
                lastOut = o;
            }
        }
    }
}

}  // namespace

void applyDarkness(Image& canvas, const Map& map, int firstTileX, int firstTileY, int columns, int rows,
                   const uint8_t* blackTiles) {
    auto black = [&](int i, int j) { return blackTiles[j * columns + i] != 0; };
    if (gDarkMemoColumns != columns || gDarkMemoRows != rows) {
        gDarkMemo.assign(static_cast<size_t>(columns * rows), DarkTileMemo{});
        gDarkMemoColumns = columns;
        gDarkMemoRows = rows;
    }
    const int width = canvas.width();
    auto* px = reinterpret_cast<Pixel32*>(canvas.data());
    constexpr size_t kRowBytes = kDarkSize * sizeof(uint32_t);
    for (int i = 0; i < columns; ++i) {
        for (int j = 0; j < rows; ++j) {
            const float level = map.lightLevelForTile(firstTileX + i, firstTileY + j);
            if (level >= 1.0f) continue;
            // La zona de 18x18 se mete 2 px en las casillas de la izquierda y de abajo. Si esas y la propia
            // están en negro, no hay nada que oscurecer (y en el original scaleByte(0) no toca la caché). En la
            // primera columna la zona da la vuelta a la fila anterior: se recorre siempre.
            if (blackTiles && i > 0 && black(i, j) && black(i - 1, j) &&
                (j == 0 || (black(i, j - 1) && black(i - 1, j - 1)))) {
                continue;
            }
            // Casillas interiores (su zona de 18x18 cabe entera en el lienzo): si la zona y el nivel son los
            // mismos que la última vez, el resultado también (la caché solo guarda valores la primera vez; si
            // algún valor dio 0 sin guardarse, además hace falta que la caché no haya cambiado desde entonces).
            const int x = i * 16, y = j * 16;
            if (i == 0 || j == 0 || x + 16 > width || y + 16 > canvas.height()) {
                colorInTile(canvas, x, y, level);
                continue;
            }
            DarkTileMemo& memo = gDarkMemo[static_cast<size_t>(j * columns + i)];
            Pixel32* region = px + (y - 2) * width + (x - 2);
            bool same = memo.valid && memo.level == level && (!memo.zeroResult || memo.generation == gScaleCacheGeneration);
            for (int r = 0; same && r < kDarkSize; ++r) same = std::memcmp(region + r * width, memo.in + r * kDarkSize, kRowBytes) == 0;
            if (same) {
                for (int r = 0; r < kDarkSize; ++r) std::memcpy(region + r * width, memo.out + r * kDarkSize, kRowBytes);
                continue;
            }
            for (int r = 0; r < kDarkSize; ++r) std::memcpy(memo.in + r * kDarkSize, region + r * width, kRowBytes);
            gZeroResult = false;
            colorInTile(canvas, x, y, level);
            for (int r = 0; r < kDarkSize; ++r) std::memcpy(memo.out + r * kDarkSize, region + r * width, kRowBytes);
            memo.valid = true;
            memo.level = level;
            memo.zeroResult = gZeroResult;
            memo.generation = gScaleCacheGeneration;
        }
    }
}

}  // namespace skald
