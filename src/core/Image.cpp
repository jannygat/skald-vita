#include "core/Image.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

#if defined(__ARM_FEATURE_SIMD32)
#include <arm_acle.h>
#endif

namespace skald {

Image::Image(int width, int height)
    : width_(width), height_(height), pixels_(static_cast<size_t>(std::max(0, width * height))) {}

Image Image::fromTopDownRGBA(int width, int height, const unsigned char* rgba) {
    Image image(width, height);
    const size_t rowBytes = static_cast<size_t>(width) * 4;
    for (int row = 0; row < height; ++row) {
        // La fila 'row' del PNG (desde arriba) es la fila height-1-row de Unity (desde abajo).
        std::memcpy(static_cast<void*>(&image.pixels_[static_cast<size_t>(height - 1 - row) * width]),
                    rgba + row * rowBytes, rowBytes);
    }
    // Los PNG pueden guardar un color en píxeles totalmente transparentes. Dibujando da igual (se ignoran),
    // pero al copiar bloques enteros (memcpy) ese color invisible podría acabar en pantalla: se normaliza a 0.
    for (Color32& p : image.pixels_) {
        if (p.a == 0) p = kTransparent;
    }
    return image;
}

void Image::clear(Color32 color) {
    std::fill(pixels_.begin(), pixels_.end(), color);
}

namespace {

// Recorta el rectángulo de origen contra el destino. Devuelve false si no hay nada que copiar.
struct Clip {
    int srcX, srcY, dstX, dstY, w, h;
};

bool clipRect(int srcW, int srcH, int dstW, int dstH, int x, int y, Clip& c) {
    c.srcX = std::max(0, -x);
    c.srcY = std::max(0, -y);
    c.dstX = x + c.srcX;
    c.dstY = y + c.srcY;
    c.w = std::min(srcW - c.srcX, dstW - c.dstX);
    c.h = std::min(srcH - c.srcY, dstH - c.dstY);
    return c.w > 0 && c.h > 0;
}

}  // namespace

void Image::drawOnto(Image& target, int x, int y) const {
    Clip c;
    if (empty() || !clipRect(width_, height_, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        const Color32* src = &pixels_[(c.srcY + row) * width_ + c.srcX];
        Color32* dst = &target.pixels_[(c.dstY + row) * target.width_ + c.dstX];
        for (int i = 0; i < c.w; ++i) {
            if (src[i].a != 0) dst[i] = src[i];
        }
    }
}

void Image::drawOntoTinted(Image& target, int x, int y, Color32 tint) const {
    Clip c;
    if (empty() || !clipRect(width_, height_, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        const Color32* src = &pixels_[(c.srcY + row) * width_ + c.srcX];
        Color32* dst = &target.pixels_[(c.dstY + row) * target.width_ + c.dstX];
        for (int i = 0; i < c.w; ++i) {
            if (src[i].a != 0) dst[i] = tint;
        }
    }
}

void Image::drawUnder(Image& target, int x, int y) const {
    Clip c;
    if (empty() || !clipRect(width_, height_, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        const Color32* src = &pixels_[(c.srcY + row) * width_ + c.srcX];
        Color32* dst = &target.pixels_[(c.dstY + row) * target.width_ + c.dstX];
        for (int i = 0; i < c.w; ++i) {
            if (src[i].a != 0 && dst[i].a == 0) dst[i] = src[i];
        }
    }
}

void Image::drawRegionOnto(Image& target, int srcX, int srcY, int w, int h, int x, int y) const {
    // Recorta la región a la imagen de origen y luego al destino.
    if (srcX < 0) { w += srcX; x -= srcX; srcX = 0; }
    if (srcY < 0) { h += srcY; y -= srcY; srcY = 0; }
    w = std::min(w, width_ - srcX);
    h = std::min(h, height_ - srcY);
    if (w <= 0 || h <= 0) return;
    Clip c;
    if (!clipRect(w, h, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        const Color32* src = &pixels_[(srcY + c.srcY + row) * width_ + srcX + c.srcX];
        Color32* dst = &target.pixels_[(c.dstY + row) * target.width_ + c.dstX];
        for (int i = 0; i < c.w; ++i) {
            if (src[i].a != 0) dst[i] = src[i];
        }
    }
}

namespace {

// Suma de 4 bytes con saturación a 255 (r, g, b, a empaquetados en 32 bits, little-endian).
inline uint32_t addSaturate8x4(uint32_t a, uint32_t b) {
#if defined(__ARM_FEATURE_SIMD32)
    return __uqadd8(a, b);  // una sola instrucción en la CPU de la Vita
#else
    const uint32_t low = (a & 0x7F7F7F7Fu) + (b & 0x7F7F7F7Fu);
    const uint32_t sum = low ^ ((a ^ b) & 0x80808080u);
    const uint32_t carry = ((a & b) | ((a | b) & ~sum)) & 0x80808080u;
    return sum | ((carry >> 7) * 0xFFu);
#endif
}

}  // namespace

void Image::drawAdditive(Image& target, int x, int y) const {
    Clip c;
    if (empty() || !clipRect(width_, height_, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        const Color32* src = &pixels_[(c.srcY + row) * width_ + c.srcX];
        Color32* dst = &target.pixels_[(c.dstY + row) * target.width_ + c.dstX];
        for (int i = 0; i < c.w; ++i) {
            uint32_t s, d;
            std::memcpy(&s, &src[i], 4);
            std::memcpy(&d, &dst[i], 4);
            // Solo píxeles opacos del halo sobre píxeles del destino que no sean negros ni transparentes. Sin
            // saltos (se escribe siempre; el mismo valor si no toca): los saltos al azar cuestan más que la suma.
            const uint32_t apply = 0u - (static_cast<uint32_t>((s >> 24) != 0) & static_cast<uint32_t>((d >> 24) != 0) &
                                         static_cast<uint32_t>((d & 0x00FFFFFFu) != 0));
            const uint32_t sum = addSaturate8x4(d, s & 0x00FFFFFFu);  // el alfa del destino no cambia
            d = (sum & apply) | (d & ~apply);
            std::memcpy(static_cast<void*>(&dst[i]), &d, 4);
        }
    }
}

void Image::copyOnto(Image& target, int x, int y) const {
    Clip c;
    if (empty() || !clipRect(width_, height_, target.width_, target.height_, x, y, c)) return;
    for (int row = 0; row < c.h; ++row) {
        std::memcpy(&target.pixels_[(c.dstY + row) * target.width_ + c.dstX], &pixels_[(c.srcY + row) * width_ + c.srcX],
                    static_cast<size_t>(c.w) * sizeof(Color32));
    }
}

void Image::fillRect(int x, int y, int w, int h, Color32 color) {
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(width_, x + w), y1 = std::min(height_, y + h);
    for (int row = y0; row < y1; ++row) {
        std::fill(pixels_.begin() + row * width_ + x0, pixels_.begin() + row * width_ + x1, color);
    }
}

void Image::drawNightOverlay(Image& target) const {
    const size_t n = std::min(pixels_.size(), target.pixels_.size());
    for (size_t i = 0; i < n; ++i) {
        if (pixels_[i].a != 0 && notBlackOrTransparent(target.pixels_[i])) target.pixels_[i] = pixels_[i];
    }
}

Image Image::region(int x, int y, int w, int h) const {
    Image out(w, h);
    for (int row = 0; row < h; ++row) {
        const int sy = y + row;
        if (sy < 0 || sy >= height_) continue;
        for (int col = 0; col < w; ++col) {
            const int sx = x + col;
            if (sx >= 0 && sx < width_) out.at(col, row) = at(sx, sy);
        }
    }
    return out;
}

Image Image::subImage(int sub, int columns) const {
    if (empty()) return Image();
    // Reglas copiadas de TextureTools.getSubImage.
    int side = 16;
    if (width_ > 67) {
        side = (width_ - (columns - 1)) / columns;
    } else if (width_ < 16) {
        side = width_;
    }
    int x = 0, y = 0;
    if (sub != 0 && width_ > 16) {
        const int row = sub / columns;
        const int col = sub - row * columns;
        y = row * side + row;
        x = col * side + col;
    }
    return region(x, y, side, side);
}

Image Image::trimmedLetter() const {
    int left = -1, top = -1, right = -1;
    for (int x = 0; x < width_; ++x) {
        for (int y = 0; y < height_; ++y) {
            if (at(x, y).a != 0) {
                if (left == -1) left = x;
                top = std::max(top, y);
                right = std::max(right, x);
            }
        }
    }
    // Una letra vacía (el espacio) queda de 1 px de ancho y 0 de alto, como en el original.
    const int w = right - left + 1;
    const int h = top + 1;
    if (h <= 0) return Image(w, 0);
    return region(left, 0, w, h);
}

namespace {
// TextureData.isPixelTransparent(int): fuera de la imagen cuenta como NO transparente.
bool transparentIndex(const Image& image, int i) {
    const int count = image.width() * image.height();
    if (i < 0 || i >= count) return false;
    return image.data()[i].a == 0;
}
}  // namespace

Image Image::outline(Color32 color) const {
    Image padded(width_ + 2, height_ + 2);
    drawOnto(padded, 1, 1);
    Image result(width_ + 2, height_ + 2);
    const int w = padded.width();
    const int count = w * padded.height();
    for (int i = 0; i < count; ++i) {
        if (!transparentIndex(padded, i)) continue;
        const bool touches = (i != 0 && !transparentIndex(padded, i - 1)) ||
                             (i != count - 1 && !transparentIndex(padded, i + 1)) ||
                             (i < count - w && !transparentIndex(padded, i + w)) ||
                             (i > w && !transparentIndex(padded, i - w));
        if (touches) result.data()[i] = color;
    }
    return result;
}

Image Image::dropDownShadow(Color32 color, bool outline) const {
    if (outline) return this->outline(color);  // applyOverlayColor(getOutline(color), 0, 0, color)
    Image result(width_ + 2, height_ + 2);
    drawOntoTinted(result, 1, 1, color);
    drawOntoTinted(result, 0, 0, color);
    drawOntoTinted(result, 1, 0, color);
    // TextureData.fillHoles
    const int w = result.width();
    const int count = w * result.height();
    for (int i = 0; i < count; ++i) {
        if (transparentIndex(result, i) && !transparentIndex(result, i + 1) && !transparentIndex(result, i - 1) &&
            !transparentIndex(result, i + w) && !transparentIndex(result, i - w)) {
            result.data()[i] = color;
        }
    }
    return result;
}

void Image::flipHorizontally() {
    for (int y = 0; y < height_; ++y) {
        std::reverse(pixels_.begin() + y * width_, pixels_.begin() + (y + 1) * width_);
    }
}

}  // namespace skald
