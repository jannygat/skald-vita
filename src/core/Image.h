#pragma once

#include <vector>

#include "core/Color32.h"

namespace skald {

// Imagen RGBA en memoria, equivalente a TextureTools.TextureData del original.
//
// IMPORTANTE: como en Unity, la fila 0 es la de ABAJO (y crece hacia arriba). Todo el motor usa esta
// convención para poder copiar coordenadas del código original sin traducirlas. Solo se invierte al
// cargar un PNG (fromTopDownRGBA) y al presentar el fotograma en pantalla (capa de plataforma).
class Image {
public:
    Image() = default;
    Image(int width, int height);  // transparente

    // Crea una imagen a partir de píxeles RGBA con la primera fila ARRIBA (formato PNG).
    static Image fromTopDownRGBA(int width, int height, const unsigned char* rgba);

    int width() const { return width_; }
    int height() const { return height_; }
    bool empty() const { return pixels_.empty(); }

    Color32* data() { return pixels_.data(); }
    const Color32* data() const { return pixels_.data(); }
    Color32& at(int x, int y) { return pixels_[y * width_ + x]; }
    const Color32& at(int x, int y) const { return pixels_[y * width_ + x]; }

    void clear(Color32 color = kTransparent);

    // Copia los píxeles no transparentes de esta imagen sobre 'target' con la esquina inferior
    // izquierda en (x, y). Sin mezcla alfa: el original solo distingue a == 0 (TextureData.applyOverlay).
    void drawOnto(Image& target, int x, int y) const;
    // Igual, pero pintando todos los píxeles opacos de un solo color (overlayColor del original).
    void drawOntoTinted(Image& target, int x, int y, Color32 tint) const;
    // Solo pinta donde 'target' es transparente (TextureData.applyUnderlay).
    void drawUnder(Image& target, int x, int y) const;
    // Dibuja solo el rectángulo (srcX, srcY, w, h) de esta imagen con su esquina en (x, y) del destino.
    void drawRegionOnto(Image& target, int srcX, int srcY, int w, int h, int x, int y) const;
    // Suma RGB con saturación sobre píxeles del destino que no sean negros ni transparentes
    // (TextureData.applyOverlayAddative: luces).
    void drawAdditive(Image& target, int x, int y) const;
    // Misma imagen y tamaño que 'target': copia sus píxeles opacos donde el destino no es negro ni
    // transparente (TextureData.applyNightOverlay: niebla de guerra).
    void drawNightOverlay(Image& target) const;
    // Copia los píxeles tal cual, también los transparentes (filas enteras con memcpy).
    void copyOnto(Image& target, int x, int y) const;
    void fillRect(int x, int y, int w, int h, Color32 color);

    // TextureData.notBlackOrTransparent
    static bool notBlackOrTransparent(const Color32& c) { return c.a != 0 && (c.r != 0 || c.g != 0 || c.b != 0); }

    // Recorte de una subimagen de una hoja de sprites (TextureTools.getSubImage).
    // 'columns' es el mosaicSize del original; la separación entre celdas es siempre 1 px.
    Image subImage(int sub, int columns) const;
    // Copia de una región (x, y en coordenadas de abajo a arriba).
    Image region(int x, int y, int w, int h) const;
    // Recorta columnas vacías a izquierda/derecha y filas vacías por arriba (TextureTools.trimLetter).
    Image trimmedLetter() const;
    void flipHorizontally();
    // TextureData.getOutline: imagen 2 px más ancha y alta con solo el contorno (los píxeles transparentes que
    // tocan uno opaco a izquierda, derecha, arriba o abajo, en índices lineales como el original).
    Image outline(Color32 color) const;
    // TextureData.getDropDownShadow (modo sin contorno): la silueta en (1,1), (0,0) y (1,0) de una imagen 2 px
    // mayor, sin huecos. Se dibuja en (x - 1, y - 1): queda una sombra debajo y a la izquierda de las letras.
    // 'outline' (FontSettings.getOutlineShadow): el contorno (getOutline) en vez de la sombra.
    Image dropDownShadow(Color32 color, bool outline = false) const;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Color32> pixels_;
};

}  // namespace skald
