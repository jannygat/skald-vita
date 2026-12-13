#pragma once

#include <cstdint>
#include <vector>

#include "core/Image.h"
#include "core/Random.h"

namespace skald {

class Map;

// Tramos de píxeles opacos de una imagen que no cambia (equivale a TextureData.compress del original):
// permite aplicar una capa a pantalla completa recorriendo solo lo que tiene contenido.
class OpaqueSpans {
public:
    void build(const Image& image);
    // Opacos en las dos imágenes; si 'differing' no es nulo, rellena los píxeles opacos solo en una.
    void buildBothOpaque(const Image& a, const Image& b, std::vector<int>* differing = nullptr);
    void drawOnto(const Image& source, Image& target) const;          // applyOverlay
    void drawNightOverlay(const Image& source, Image& target) const;  // applyNightOverlay

private:
    std::vector<std::pair<int, int>> spans_;  // [inicio, fin) en índices lineales
};

// Niebla de guerra con transición "celular" (MapIllustrator.CellularOverlayManager / FogOfWarManager):
// al cambiar, los píxeles aparecen o desaparecen al azar según sus vecinos.
//
// Optimización (mismo resultado): el original revisa en cada tick todos los píxeles con niebla; aquí solo
// se revisan los que cambian de transparencia (en el mismo orden, para consumir el azar igual) y los que son
// opacos en ambas imágenes se copian por tramos.
class CellularOverlay {
public:
    CellularOverlay(int width, int height, int baseChance, int neighbourWeight);

    Image& oldImage() { return old_; }
    Image& newImage() { return new_; }
    // La "vieja" es igual que la "nueva" de la última transición: se reutiliza sin redibujarla.
    bool canReuseTargetAsOld() const { return hasCurrent_; }
    void reuseTargetAsOld() { old_ = target_; }
    // Empieza la transición de oldImage() a newImage() (setImages).
    void start();
    // Aplica la niebla al lienzo y avanza la transición un paso (applyEffect). Una vez por tick.
    void apply(Image& canvas, Random& random);
    // Termina de golpe la transición en curso (clearImage).
    void finish();
    bool hasCurrent() const { return hasCurrent_; }  // ya se ha empezado alguna vez (si no, apply no dibuja)
    bool transitioning() const { return transitioning_; }

private:
    bool testUndrawnNeighbours(int i, Random& random) const;
    bool testDrawnNeighbours(int i, Random& random) const;

    int baseChance_;
    int neighbourWeight_;
    Image old_, new_;
    Image current_, target_;
    std::vector<int> changing_;  // píxeles cuya transparencia difiere entre current_ y target_ (en orden)
    std::vector<int> filled_;    // píxeles que ya se rellenaron durante la transición (se copian cada tick)
    OpaqueSpans bothOpaque_;     // opacos en current_ y target_ al empezar: no cambian durante la transición
    OpaqueSpans spans_;          // de current_ cuando no hay transición
    bool hasCurrent_ = false;
    bool transitioning_ = false;
};

// Techos del mapa superior con fundido aleatorio al entrar/salir de un edificio (MapIllustrator.ForegroundManager).
class ForegroundFader {
public:
    ForegroundFader(int width, int height);

    // 'imageChanged' = false si la imagen es la misma de la llamada anterior (la cámara no se ha movido).
    void setFadeInImage(const Image& image, bool imageChanged = true);
    void setFadeOutImage(const Image& image, bool imageChanged = true);
    void apply(Image& canvas, Random& random);
    // Vuelve al estado inicial (sin techos): la próxima setFadeInImage los hará aparecer con fundido.
    void reset();

private:
    void startTransition();

    bool fadeIn_ = false;
    bool transitioning_ = false;
    Image current_, target_;
    std::vector<int> changing_;  // píxeles con transparencia distinta entre current_ y target_
    std::vector<int> filled_;    // ya opacos en ambas durante la transición
    OpaqueSpans bothOpaque_;
    OpaqueSpans spans_;  // de current_ cuando no hay transición
};

// Oscurece el lienzo casilla a casilla según su nivel de luz (MapIllustrator.DarknessControl, "fancy lighting").
// 'blackTiles' (opcional, columns x rows): casillas que la niebla ha dejado enteras en negro; si la zona de una
// casilla solo tiene negro, no se recorre (el negro sigue negro, mismo resultado).
void applyDarkness(Image& canvas, const Map& map, int firstTileX, int firstTileY, int columns, int rows,
                   const uint8_t* blackTiles = nullptr);

}  // namespace skald
