#include "game/MapView.h"
#include "game/ItemIcons.h"
#include "game/Props.h"

#include "core/Log.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

#include "core/Profile.h"
#include "game/Settings.h"

namespace skald {

namespace {
std::string upperAscii(std::string s) {
    for (char& ch : s) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    return s;
}
}  // namespace

namespace {
constexpr int kScrollSpeed = 2;              // MapIllustrator.SCROLL_SPEED
constexpr int kHorizontalDeadspace = 5;      // MapTileGrid.VIEWPORT_HORIZONAL_DEADSPACE
constexpr int kVerticalDeadspace = 3;        // MapTileGrid.VIEWPORT_VERTICAL_DEADSPACE

int tilesFor(int pixels) { return (pixels + 15) / 16; }  // TextureData.getTileWidth/Height
}  // namespace

MapView::MapView(Assets& assets)
    : assets_(assets),
      canvas_(kCanvasWidth, kCanvasHeight),
      terrain_(kCanvasWidth, kCanvasHeight),
      terrainOverlay_(kCanvasWidth, kCanvasHeight),
      animatedForeground_(kCanvasWidth, kCanvasHeight),
      foreground_(kCanvasWidth, kCanvasHeight),
      fog_(kCanvasWidth, kCanvasHeight, /*baseChance=*/0, /*neighbourWeight=*/25),
      roofs_(kCanvasWidth, kCanvasHeight) {
    for (int i = 0; i < 16; ++i) {
        fogTiles_[i] = assets_.subImage("images/tiles/fogofwar", i);
        edgeFog_[i] = assets_.subImage("images/tiles/edgefog", i);
    }
    shadow_ = assets_.image("images/models/shadowsmall");
}

// --- Cámara ------------------------------------------------------------------------------------

void MapView::center(int x, int y) {
    viewportX_ = x;
    viewportY_ = y;
    scrollX_ = scrollY_ = 16;
}

void MapView::setViewport(int x, int y) {
    // ScrollControl.setScroll: arranca el desplazamiento desde el lado contrario.
    if (x < viewportX_) scrollX_ = 32;
    if (x > viewportX_) scrollX_ = 0;
    if (y < viewportY_) scrollY_ = 32;
    if (y > viewportY_) scrollY_ = 0;
    viewportX_ = x;
    viewportY_ = y;
}

void MapView::onPartyMoved(int dx, int dy, int newX, int newY) {
    const bool insideDeadspace = newX > viewportX_ - kHorizontalDeadspace && newX < viewportX_ + kHorizontalDeadspace &&
                                 newY > viewportY_ - kVerticalDeadspace && newY < viewportY_ + kVerticalDeadspace;
    if (!insideDeadspace) setViewport(viewportX_ + dx, viewportY_ + dy);
}

// --- Visión, luz, techos y niebla (Map.updateDrawLogic) --------------------------------------

void MapView::refresh(Map& map, const Party& /*party*/) {
    prof::Scope profile(prof::Refresh);
    // Si la cámara no se ha movido (lo normal: tiene zona muerta), el terreno y los techos siguen igual y la
    // niebla "vieja" es la "nueva" del paso anterior: se reutilizan en vez de redibujarlos.
    const bool sameView = builtValid_ && viewportX_ == builtViewportX_ && viewportY_ == builtViewportY_;
    map.updateDrawOverlay(map.partyX(), map.partyY());  // (MapTileGrid: la posición del grupo, también en combate)
    const bool reuse = sameView && map.drawOverlay() == fogDrawOverlay_ && fog_.canReuseTargetAsOld();
    if (!reuse) {
        computeFogKeys(map, fogKeys_);
        drawFog(map, fog_.oldImage(), fogKeys_);  // cacheFogOfWarOverlay: estado anterior de la niebla
        oldFogKeys_ = fogKeys_;
    }
    map.updateDrawLogic(map.partyX(), map.partyY(), viewportX_, viewportY_);
    if (!sameView) {
        const int dx = viewportX_ - builtViewportX_, dy = viewportY_ - builtViewportY_;
        if (builtValid_ && terrainShiftable_ && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) scrollTerrain(map, dx, dy);
        else buildTerrain(map);
    }
    if (!map.drawOverlay()) roofs_.setFadeOutImage(foreground_, !sameView);
    else roofs_.setFadeInImage(foreground_, !sameView);
    computeFogKeys(map, fogKeys_);
    fogDrawOverlay_ = map.drawOverlay();
    if (reuse && fogKeys_ == targetFogKeys_) {
        // La niebla nueva es igual que la vieja (esperar, chocar, abrir un cofre…). El original empezaría una
        // transición entre dos imágenes iguales, que equivale a terminar ya la que hubiera en curso.
        fog_.finish();
    } else {
        if (reuse) {
            fog_.reuseTargetAsOld();
            oldFogKeys_ = targetFogKeys_;
        }
        drawFog(map, fog_.newImage(), fogKeys_);  // makeFogOfWarOverlay
        fog_.start();
        targetFogKeys_ = fogKeys_;
    }
    builtValid_ = true;
    builtViewportX_ = viewportX_;
    builtViewportY_ = viewportY_;
}

void MapView::buildTerrain(const Map& map) {
    // Tres imágenes por casilla de la vista: terreno (en casillas "overlay" solo el suelo), capas superiores
    // de las casillas "overlay" y techos del mapa superior.
    terrain_.clear();
    terrainOverlay_.clear();
    foreground_.clear();
    terrainShiftable_ = true;
    for (int i = 0; i < kColumns; ++i) {
        for (int j = 0; j < kRows; ++j) drawTerrainTile(map, i, j);
    }
    terrainOverlaySpans_.build(terrainOverlay_);
}

namespace {
// Desplaza el contenido (dx, dy) píxeles (y hacia arriba) y deja transparente lo que queda al descubierto.
void shiftImage(Image& image, int dx, int dy) {
    const int w = image.width(), h = image.height();
    Color32* p = image.data();
    const int copyW = w - std::abs(dx);
    const int srcX = dx < 0 ? -dx : 0, dstX = dx > 0 ? dx : 0;
    auto moveRow = [&](int dstRow, int srcRow) {
        std::memmove(static_cast<void*>(p + dstRow * w + dstX), p + srcRow * w + srcX,
                     static_cast<size_t>(copyW) * sizeof(Color32));
    };
    if (dy > 0) {
        for (int y = h - 1; y >= dy; --y) moveRow(y, y - dy);
    } else {
        for (int y = 0; y < h + dy; ++y) moveRow(y, y - dy);
    }
    if (dx > 0) image.fillRect(0, 0, dx, h, kTransparent);
    else if (dx < 0) image.fillRect(w + dx, 0, -dx, h, kTransparent);
    if (dy > 0) image.fillRect(0, 0, w, dy, kTransparent);
    else if (dy < 0) image.fillRect(0, h + dy, w, -dy, kTransparent);
}
}  // namespace

void MapView::scrollTerrain(const Map& map, int dx, int dy) {
    // La vista avanza (dx, dy) casillas: el contenido se mueve al revés.
    for (Image* image : {&terrain_, &terrainOverlay_, &foreground_}) shiftImage(*image, -dx * kTile, -dy * kTile);
    if (dx != 0) {
        const int i = dx > 0 ? kColumns - 1 : 0;
        for (int j = 0; j < kRows; ++j) drawTerrainTile(map, i, j);
    }
    if (dy != 0) {
        const int j = dy > 0 ? kRows - 1 : 0;
        for (int i = 0; i < kColumns; ++i) {
            if (dx != 0 && i == (dx > 0 ? kColumns - 1 : 0)) continue;  // ya dibujada con la columna
            drawTerrainTile(map, i, j);
        }
    }
    if (!terrainShiftable_) {  // una capa más grande que la casilla: hay que rehacerlo todo en orden
        buildTerrain(map);
        return;
    }
    terrainOverlaySpans_.build(terrainOverlay_);
}

void MapView::drawTerrainTile(const Map& map, int i, int j) {
    // Sobre la zona de la casilla ya vacía en las tres imágenes.
    const Map* above = map.above();
    const int x = firstTileX() + i, y = firstTileY() + j;
    const int px = i * kTile, py = j * kTile;
    if (map.isValid(x, y)) {
        const MapCell& cell = map.cell(x, y);
        if (cell.overlay) {
            drawTileLayers(terrain_, cell, 0, static_cast<size_t>(cell.groundLayers), px, py);
            const size_t first = cell.layers.size() > 1 ? static_cast<size_t>(cell.groundLayers) : 0;
            drawTileLayers(terrainOverlay_, cell, first, cell.layers.size(), px, py);
        } else {
            drawTileLayers(terrain_, cell, 0, cell.layers.size(), px, py);
        }
    }
    if (above && above->isValid(x, y) && !above->cell(x, y).voidTile) {
        const MapCell& cell = above->cell(x, y);
        const size_t count = cell.overlay ? static_cast<size_t>(cell.groundLayers) : cell.layers.size();
        drawTileLayers(foreground_, cell, 0, count, px, py);
    }
}

void MapView::computeFogKeys(const Map& map, std::vector<uint8_t>& keys) const {
    // FogOfWarManager.drawTargetImage, primera mitad: qué pieza de niebla lleva cada casilla de la vista
    // (0-15 = subimagen de "fogofwar"; 6 = sin niebla, con niebla de borde si toca el borde del mapa).
    keys.resize(static_cast<size_t>(kColumns * kRows));
    const Map* above = map.above();
    for (int i = 0; i < kColumns; ++i) {
        for (int j = 0; j < kRows; ++j) {
            const int x = firstTileX() + i, y = firstTileY() + j;
            const bool valid = map.isValid(x, y);
            bool fogged;
            if (!map.drawOverlay()) {
                fogged = !valid || !map.state(x, y).spotted;
            } else if (above && above->isValid(x, y) && !above->cell(x, y).voidTile) {
                fogged = !above->state(x, y).spotted;
            } else {
                fogged = !valid || !map.state(x, y).spotted;
            }
            keys[static_cast<size_t>(j * kColumns + i)] = static_cast<uint8_t>(fogged ? 0 : map.findFogSubImage(x, y));
        }
    }
}

void MapView::drawFog(const Map& map, Image& target, const std::vector<uint8_t>& keys) {
    // FogOfWarManager.drawTargetImage, segunda mitad.
    // Cada casilla del lienzo se escribe entera una sola vez: copiando la subimagen (que cae sobre una zona
    // vacía, así que copiar equivale a pintar encima) o dejándola transparente. No hace falta borrar antes.
    auto put = [&](const Image* img, int px, int py) {
        if (img && img->width() == kTile && img->height() == kTile) img->copyOnto(target, px, py);
        else {
            target.fillRect(px, py, kTile, kTile, kTransparent);
            if (img) img->drawOnto(target, px, py);
        }
    };
    for (int i = 0; i < kColumns; ++i) {
        for (int j = 0; j < kRows; ++j) {
            const int x = firstTileX() + i, y = firstTileY() + j;
            const int px = i * kTile, py = j * kTile;
            const int sub = keys[static_cast<size_t>(j * kColumns + i)];
            if (sub != 6) {
                put(fogTiles_[sub], px, py);
                continue;
            }
            // Sin niebla; en el borde del mapa, niebla de borde (pueden ir dos piezas en la misma casilla).
            target.fillRect(px, py, kTile, kTile, kTransparent);
            auto edge = [&](int s) {
                if (edgeFog_[s]) edgeFog_[s]->drawOnto(target, px, py);
            };
            if (x == 0) edge(5);
            else if (x == map.width() - 1) edge(7);
            if (y == 0) edge(2);
            else if (y == map.height() - 1) edge(10);
        }
    }
}

// --- Composición por tick (MapIllustrator.updateAnimated) ------------------------------------

void MapView::drawTileLayers(Image& target, const MapCell& cell, size_t first, size_t last, int px, int py) {
    for (size_t i = first; i < last && i < cell.layers.size(); ++i) {
        if (const Image* img = cell.layers[i].image) {
            if (img->width() > kTile || img->height() > kTile) terrainShiftable_ = false;  // pinta en las vecinas
            img->drawOnto(target, px, py);
        }
    }
}

void MapView::markForeground(int x, int y, int w, int h) {
    // Rectángulo (recortado al lienzo) que contiene todo lo dibujado en la capa delantera este tick.
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(kCanvasWidth, x + w), y1 = std::min(kCanvasHeight, y + h);
    if (x0 >= x1 || y0 >= y1) return;
    if (!foregroundUsed_) {
        fgX0_ = x0; fgY0_ = y0; fgX1_ = x1; fgY1_ = y1;
        foregroundUsed_ = true;
    } else {
        fgX0_ = std::min(fgX0_, x0); fgY0_ = std::min(fgY0_, y0);
        fgX1_ = std::max(fgX1_, x1); fgY1_ = std::max(fgY1_, y1);
    }
}

void MapView::drawProps(Map& map) {
    // Props a la vista (MapIllustrator.isFieldInView con margen 2), del más alto al más bajo en Y para que
    // los de delante tapen a los de detrás (findAllTilesWithProps; en empate, primero el último de la lista).
    const int left = viewportX_ - kHalfWidth, right = left + kViewWidth;
    const int bottom = viewportY_ - (kHalfHeight - 1), top = bottom + kViewHeight - 2;
    auto inView = [&](int x, int y) { return x >= left - 2 && x < right + 2 && y >= bottom - 2 && y < top + 2; };

    std::vector<MapProp*> pending;
    for (MapProp& prop : map.props()) {
        if (prop.removed) continue;  // shouldBeRemovedFromGame
        // Sin imagen (Prop.shouldNotBeDrawn: luciérnagas, moscas…) ocupa una casilla y no se dibuja, pero sí
        // suelta sus partículas.
        const Image* img = prop.currentImage();
        const int w = img ? tilesFor(img->width()) : 1, h = img ? tilesFor(img->height()) : 1;
        bool visible = false;
        for (int i = 0; i < w && !visible; ++i) {
            for (int j = 0; j < h && !visible; ++j) visible = inView(prop.x + i, prop.y + j);
        }
        if (visible) pending.push_back(&prop);
    }

    const int xOffset = firstTileX() * kTile, yOffset = firstTileY() * kTile;
    while (!pending.empty()) {
        size_t pick = 0;
        for (size_t k = 0; k < pending.size(); ++k) {
            if (pending[k]->y >= pending[pick]->y) pick = k;
        }
        MapProp& prop = *pending[pick];
        pending.erase(pending.begin() + static_cast<long>(pick));

        if (prop.animated()) {
            // El original pide el fotograma dos veces por dibujado (getModelTexture + getTileMatrix).
            prop.tickAnimation(*data_);
            prop.tickAnimation(*data_);
        }
        const Image* img = propImage(prop, prop.currentImage());
        bool spotted = false;  // alguna de sus casillas se ve
        // Se dibuja por bloques de 16x16; cada bloque va delante del grupo si su casilla es "overlay".
        for (int i = 0; img && i < tilesFor(img->width()); ++i) {
            for (int j = 0; j < tilesFor(img->height()); ++j) {
                const int tx = prop.x + i, ty = prop.y + j;
                if (!map.isValid(tx, ty)) continue;
                if (map.state(tx, ty).spotted) spotted = true;
                const int ax = prop.x * kTile - xOffset + i * kTile + prop.data->pixelXOffset;
                const int ay = prop.y * kTile - yOffset + j * kTile + prop.data->pixelYOffset;
                const bool front = map.cell(tx, ty).overlay && prop.data->preferForeground;
                if (front) markForeground(ax, ay, kTile, kTile);
                img->drawRegionOnto(front ? animatedForeground_ : canvas_, i * kTile, j * kTile, kTile, kTile, ax, ay);
            }
        }
        // El contorno: con la tecla de resaltar, resaltado forzado, bajo el ratón o al final del camino del ratón.
        const bool forced = prop.effects && prop.effects->forceHighlight();
        const bool underMouse = map.hasMouseTile() && map.propAt(map.mouseX(), map.mouseY()) == &prop;
        const bool examined = map.examineX() >= 0 && map.propAt(map.examineX(), map.examineY()) == &prop;
        if (img && spotted && props::shouldBeHighlighted(prop) && (overlandHighlights_ || forced || underMouse || examined)) {
            Color32 color = paletteColor("COL_Yellow", Color32{238, 238, 119, 255});  // Prop.getHighlightedColor
            const Color32 gray = paletteColor("COL_GrayLight", Color32{178, 178, 178, 255});
            if (prop.data->type == "lightSources") color = gray;   // PropLightSource
            else if (prop.data->activatable && !prop.active) color = gray;  // PropActivatable apagado
            if (forced && animation_.frame() % 2 == 0) color = paletteColor("COL_GreenLight", Color32{170, 255, 102, 255});
            UISprite s;
            s.image = propOutline(*img, color);
            s.x = prop.x * kTile - xOffset - 1 + prop.data->pixelXOffset;
            s.y = prop.y * kTile - yOffset - 1 + prop.data->pixelYOffset;
            uiSprites_.push_back(std::move(s));
        }
        updatePropParticles(prop, xOffset, yOffset);
    }
}

bool MapView::drawTacticalSymbols() const {
    if (!combat_.active) return false;
    if (settings().gameplay.tacticalIcons && tacticalPlanningPlayer_) return !tacticalKey_;
    return tacticalKey_;
}

const Image* MapView::propImage(MapProp& prop, const Image* image) {
    if (!image || !prop.data->colorSwap || prop.data->apperance.empty() || !data_) return image;
    if (prop.swapColors.empty()) {
        // Prop.setColorContainer: uno al azar de cada lista (main, sec, tertiary, hair, skin), sin restringirlos.
        const AppearanceDef* app = data_->appearance(prop.data->apperance);
        if (!app) return image;
        auto pick = [](const std::vector<std::string>& list) {
            return list.empty() ? std::string() : list[static_cast<size_t>(visualRandom().range(0, static_cast<int>(list.size())))];
        };
        const std::string main = pick(app->mainColors), secondary = pick(app->secColors), tertiary = pick(app->tertiaryColors);
        const std::string hair = pick(app->hairColors), skin = pick(app->skinColors);
        prop.swapColors = {skin, hair, main, secondary, tertiary};
    }
    auto it = prop.swappedImages.find(image);
    if (it != prop.swappedImages.end()) return &it->second;
    // C64Color.getSwapDictionary + TextureData.paletteSwap
    std::vector<std::pair<Color32, Color32>> swap;
    static const char* const kMarkers[5] = {"SWAP_SKIN", "SWAP_HAIR", "SWAP_MAIN", "SWAP_SECONDARY", "SWAP_TERTIARY"};
    for (size_t k = 0; k < 5 && k < prop.swapColors.size(); ++k) {
        const ColorDef* color = prop.swapColors[k].empty() ? nullptr : data_->color(prop.swapColors[k]);
        Color32 key, keyShade;
        if (!color || !data_->markerColor(kMarkers[k], key) || !data_->markerColor(std::string(kMarkers[k]) + "_SHADE", keyShade)) continue;
        const ColorDef* shade = data_->color(color->shade);
        swap.emplace_back(key, color->color);
        swap.emplace_back(keyShade, shade ? shade->color : color->color);
    }
    Image swapped = *image;
    Color32* p = swapped.data();
    for (int i = 0, n = swapped.width() * swapped.height(); i < n; ++i) {
        for (const auto& [from, to] : swap) {
            if (p[i].r == from.r && p[i].g == from.g && p[i].b == from.b && p[i].a == from.a) {
                p[i] = to;
                break;
            }
        }
    }
    return &prop.swappedImages.emplace(image, std::move(swapped)).first->second;
}

const Image* MapView::propOutline(const Image& image, Color32 color) {
    const uint32_t key = static_cast<uint32_t>(color.r) | (static_cast<uint32_t>(color.g) << 8) | (static_cast<uint32_t>(color.b) << 16);
    auto it = propOutlines_.find({&image, key});
    if (it != propOutlines_.end()) return &it->second;
    return &propOutlines_.emplace(std::make_pair(&image, key), image.outline(color)).first->second;
}

void MapView::updatePropParticles(MapProp& prop, int xOffset, int yOffset) {
    // Prop.updateParticleEffects (PropLightSource: encendida y sin efectos, sus partículas continuas; apagada con
    // continuas, que se acaben en 15 ticks y las de apagarse). Las partículas salen del píxel del prop + emisor.
    if (prop.data->type == "lightSources" && data_ && effectColors_) {
        const int ex = prop.x * kTile + prop.data->emitterX, ey = prop.y * kTile + prop.data->emitterY;
        auto continual = [&](const std::string& name) {  // VisualEffectsControl.setContinualEffectFromString
            if (name.empty()) return;
            if (!prop.effects) prop.effects = std::make_shared<VisualEffects>();
            VisualEffects& ve = *prop.effects;
            Particles& p = ve.particles();
            const std::string id = upperAscii(name);
            if (id == "FLAMECONTINUALMEDIUMGREEN") p.addFlameContinual(Particles::Flame::MediumGreen, ex, ey, *effectColors_);
            else if (id == "FLAMECONTINUALMEDIUMPURPLE") p.addFlameContinual(Particles::Flame::MediumPurple, ex, ey, *effectColors_);
            else if (id == "FLAMECONTINUALLARGE") p.addFlameContinual(Particles::Flame::Large, ex, ey, *effectColors_);
            else if (id == "FLAMECONTINUALMEDIUM") p.addFlameContinual(Particles::Flame::Medium, ex, ey, *effectColors_);
            else if (id == "FLAMECONTINUALSMALL") p.addFlameContinual(Particles::Flame::Small, ex, ey, *effectColors_);
            else if (id == "FLAMECONTINUALTINY") p.addFlameContinual(Particles::Flame::Tiny, ex, ey, *effectColors_);
            else if (id == "SMOKEMEDIUM") p.addSmokeMedium(ex, prop.y * kTile + 4, 75, *effectColors_);
            else if (id == "FOUNTAINMEDIUM") p.addFountainMedium(ex, prop.y * kTile + 21, *effectColors_);
            else if (id == "FIREFLY") p.addFirefly(ex, ey, *effectColors_);
            else if (id == "CORPSEFLY") p.addCorpsefly(ex, ey, *effectColors_);
            if (id.rfind("FLAMECONTINUAL", 0) == 0) ve.setEffectsLighting(1.0f);
        };
        const bool anyActive = prop.effects && prop.effects->anyActive();
        if (prop.active && !anyActive) {
            continual(prop.data->particleEffect);
        } else if (!prop.active && prop.effects && prop.effects->anyPerpetualActive()) {
            prop.effects->setParticleLife(15);
            continual(prop.data->deactivateEffect);
        }
    }
    if (prop.effects) prop.effects->tick(xOffset, yOffset, canvas_);
}

void MapView::tick(Map& map, Party& party, bool overlandMap, const std::function<void(Character&)>& ensureModel) {
    // ScrollControl.scroll
    // (con el tiempo atmosférico: la niebla se desplaza con la cámara)
    // (DisplaySettings "Weather Effects": sin ellos, la lluvia no se dibuja ni se acaba, como en el original)
    Weather* weather = effectColors_ && settings().display.weatherEffects ? &map.weather(*effectColors_) : nullptr;
    if (scrollX_ > 16) {
        scrollX_ -= kScrollSpeed;
        if (weather) weather->setXScroll(kScrollSpeed);
    } else if (scrollX_ < 16) {
        scrollX_ += kScrollSpeed;
        if (weather) weather->setXScroll(-kScrollSpeed);
    }
    if (scrollY_ > 16) {
        scrollY_ -= kScrollSpeed;
        if (weather) weather->setYScroll(kScrollSpeed);
    } else if (scrollY_ < 16) {
        scrollY_ += kScrollSpeed;
        if (weather) weather->setYScroll(-kScrollSpeed);
    }
    animation_.tick();
    waterAnimation_.tick();

    if (foregroundUsed_) {  // solo se limpia el rectángulo que el tick anterior usó
        animatedForeground_.fillRect(fgX0_, fgY0_, fgX1_ - fgX0_, fgY1_ - fgY0_, kTransparent);
        foregroundUsed_ = false;
    }
    const int fx = firstTileX(), fy = firstTileY();
    using Clock = std::chrono::steady_clock;
    auto mark = Clock::now();
    auto lap = [&](Section section) {
        const auto now = Clock::now();
        profile_[section] += std::chrono::duration<double, std::milli>(now - mark).count();
        mark = now;
    };
    ++profileTicks_;

    // 1) Terreno ya compuesto en refresh() (en casillas "overlay" solo las capas de suelo).
    canvas_ = terrain_;
    lap(Terrain);

    // 2) Fundido de luz de cada casilla visible y tiles animados (agua, oleaje: por debajo si drawBehind).
    //    En combate, además, las casillas donde colocar al grupo y la sombra de la casilla bajo el ratón.
    uiSprites_.clear();
    uiSpritesTop_.clear();
    if (propOutlines_.size() > 512) propOutlines_.clear();  // (ningún sprite apunta ya a ellos)
    mapForPath_ = &map;
    const Character* focus = combat_.active ? combat_.current : party.current();  // getIllustratedOutputMap(null…)
    const bool evenFrame = animation_.frame() % 2 == 0;
    const bool tactical = drawTacticalSymbols();
    for (int i = 0; i < kColumns; ++i) {
        for (int j = 0; j < kRows; ++j) {
            const int x = fx + i, y = fy + j;
            if (!map.isValid(x, y)) continue;
            map.updateTileLightValue(x, y);
            map.state(x, y).light.clearLightEffects();  // MapTile.clearLightEffectsLevel
            if (combat_.combatHighlights && map.isPreCombatPlacementTile(x, y) && !map.party(x, y)) {
                UISprite s;
                s.image = assets_.image("images/guiicons/potentialmoveshadow1");
                s.x = i * kTile;
                s.y = j * kTile;
                if (s.image) uiSprites_.push_back(std::move(s));
            }
            if (combat_.combatHighlights && focus && focus->isPC() && focus->areaEffectSelectionContains(x, y)) {
                // La zona de efecto del hechizo o de la maniobra que se está apuntando.
                UISprite s;
                s.image = assets_.image(evenFrame ? "images/guiicons/targetshadowspells1" : "images/guiicons/targetshadowspells2");
                s.x = i * kTile;
                s.y = j * kTile;
                if (s.image) uiSpritesTop_.push_back(std::move(s));
            } else if (focus && focus->isPC() && !focus->hasAreaEffectSelectionSet() && map.hasMouseTile() && x == map.mouseX() &&
                       y == map.mouseY() && map.state(x, y).spotted) {
                const Character* live = map.liveCharacterAt(x, y);
                const char* shadow = nullptr;
                if (live && live->isHostile()) shadow = evenFrame ? "images/guiicons/targetshadowopponent1" : "images/guiicons/targetshadowopponent2";
                if (live && !live->isHostile() && combat_.combatHighlights && live != focus) {
                    shadow = evenFrame ? "images/guiicons/targetshadowswap1" : "images/guiicons/targetshadowswap2";
                } else if (!live && (combat_.combatHighlights || !map.propAt(x, y) || !props::shouldBeHighlighted(*map.propAt(x, y)))) {
                    if (!map.isPassable(x, y)) shadow = evenFrame ? "images/guiicons/targetshadowblocked1" : "images/guiicons/targetshadowblocked2";
                    else shadow = evenFrame ? "images/guiicons/targetshadow1" : "images/guiicons/targetshadow2";
                }
                UISprite s;
                s.image = shadow ? assets_.image(shadow) : nullptr;
                s.x = i * kTile;
                s.y = j * kTile;
                if (s.image) uiSpritesTop_.push_back(std::move(s));
            }
            const MapCell& cell = map.cell(x, y);
            if (!cell.animation.empty()) {
                const int frame = cell.animateAsWater ? (x + waterAnimation_.frame()) % 4 : animation_.frame();
                if (const Image* img = cell.animationFrames[frame]) {
                    if (cell.drawBehind) img->drawUnder(canvas_, i * kTile, j * kTile);
                    else img->drawOnto(canvas_, i * kTile, j * kTile);
                }
            }
            if (tactical && settings().gameplay.tacticalGrid && map.canDrawTacticalGrid(x, y)) {
                const bool white = map.meta() && map.meta()->whiteGround;
                if (const Image* grid = assets_.image(white ? "images/guiicons/tacticalgridnongray" : "images/guiicons/tacticalgrid")) {
                    grid->drawOnto(canvas_, i * kTile, j * kTile);
                }
            }
            // Objetos en el suelo (Inventory.getTileImagePath: el saco), si la casilla es transitable y no es la de
            // un contenedor, y el barco atracado (su fotograma quieto, 2 px a la izquierda).
            if (const Inventory* inv = map.existingTileInventory(x, y); inv && !inv->empty() && map.isPassable(x, y) &&
                                                                        !(cell.prop >= 0 && map.props()[cell.prop].data->container)) {
                if (const Image* bag = assets_.subImage("images/props/bag", 0)) {
                    bag->drawOnto(canvas_, i * kTile, j * kTile);
                    if (overlandHighlights_) {  // contorno amarillo con la tecla de resaltar
                        UISprite s;
                        s.image = propOutline(*bag, paletteColor("COL_Yellow", Color32{238, 238, 119, 255}));
                        s.x = i * kTile - 1;
                        s.y = j * kTile - 1;
                        uiSprites_.push_back(std::move(s));
                    }
                }
            }
            if (const VehicleDef* v = map.vehicleAt(x, y)) {
                if (const Image* ship = vehicleFrame(*v, waterAnimation_.frame() + 4)) {
                    ship->drawOnto(canvas_, i * kTile - 2, j * kTile);
                    if (overlandHighlights_) {
                        UISprite s;
                        s.image = propOutline(*ship, paletteColor("COL_Yellow", Color32{238, 238, 119, 255}));
                        s.x = i * kTile - 3;
                        s.y = j * kTile - 1;
                        uiSprites_.push_back(std::move(s));
                    }
                }
            }
        }
    }
    lap(Animated);

    // 3) Props y los objetos temporales de las casillas de la vista (fuego: sus partículas y su luz; el original
    //    pinta su halo en una posición equivocada, fuera del lienzo, así que no se ve).
    drawProps(map);
    {
        auto& objects = map.tileObjects();
        for (auto& o : objects) {
            if (o->x < fx || o->x >= fx + kColumns || o->y < fy || o->y >= fy + kRows) continue;
            o->effects.tick(fx * kTile, fy * kTile, canvas_);  // updateMapObject
            map.applyEffectLight(o->x, o->y, VisualEffects::lightDistance(), o->effects.lightStrength());
        }
        objects.erase(std::remove_if(objects.begin(), objects.end(), [](const std::unique_ptr<Map::TileObject>& o) {
                          return !o->effects.anyActiveOrLight();  // clearMapObjectIfDead
                      }),
                      objects.end());
    }

    // 4) Los personajes (MapIllustrator.drawParty): primero los muertos y luego los vivos, en el orden en que
    //    el original recorre las casillas (por columnas, de izquierda a derecha y de arriba abajo).
    charactersInView_.clear();
    corpsesInView_.clear();
    for (int i = 0; i < kColumns; ++i) {
        for (int j = kRows - 1; j >= 0; --j) {
            const int x = fx + i, y = fy + j;
            if (!map.isValid(x, y)) continue;
            if (map.party(x, y)) charactersInView_.emplace_back(x, y);
            if (map.deadParty(x, y)) corpsesInView_.emplace_back(x, y);
        }
    }
    for (const auto& [x, y] : corpsesInView_) {
        if (Party* p = map.deadParty(x, y)) drawParty(map, *p, x, y, party, overlandMap, ensureModel);
    }
    for (const auto& [x, y] : charactersInView_) {
        if (Party* p = map.partyRaw(x, y)) drawParty(map, *p, x, y, party, overlandMap, ensureModel);
    }
    // drawPartyFX: los efectos de cada personaje (destellos que se apagan, sangre, flechas...).
    {
        const int xOff = fx * kTile, yOff = fy * kTile;
        const Map* above = map.above();
        auto fxFor = [&](Party* p, int x, int y) {
            if (!p || p->isEmpty()) return;
            const bool front = above && !map.cell(x, y).overlay && above->isVoid(x, y);
            if (front) markForeground(0, 0, kCanvasWidth, kCanvasHeight);
            p->current()->effects().tick(xOff, yOff, front ? animatedForeground_ : canvas_);
        };
        for (const auto& [x, y] : corpsesInView_) fxFor(map.deadParty(x, y), x, y);
        for (const auto& [x, y] : charactersInView_) fxFor(map.partyRaw(x, y), x, y);
    }

    lap(Props);

    // 5) Halos de las fuentes de luz (MapIllustrator.drawLight: suma centrada en la casilla).
    const int xOffset = fx * kTile, yOffset = fy * kTile;
    for (int index : map.lightProps()) {
        const MapProp& prop = map.props()[index];
        if (!prop.lightImage) continue;
        const int cx = prop.x * kTile - xOffset + 8, cy = prop.y * kTile - yOffset + 8;
        prop.lightImage->drawAdditive(canvas_, cx - prop.lightImage->width() / 2, cy - prop.lightImage->height() / 2);
    }

    lap(Lights);

    // 6) Capas superiores de las casillas "overlay" (MapTile.getOverlayImage), por encima del grupo.
    terrainOverlaySpans_.drawOnto(terrainOverlay_, canvas_);

    // 7) Techos del mapa superior, capa delantera, niebla y oscuridad.
    roofs_.apply(canvas_, visualRandom());
    if (foregroundUsed_) animatedForeground_.drawRegionOnto(canvas_, fgX0_, fgY0_, fgX1_ - fgX0_, fgY1_ - fgY0_, fgX0_, fgY0_);
    lap(Overlays);
    // MapIllustrator: el tiempo atmosférico (niebla y lluvia) va en la capa delantera, encima de todo lo de antes
    // salvo la niebla de guerra y la oscuridad (bajo techo, sin pintar sobre los techos del mapa superior). Como
    // solo escribe píxeles opacos y no lee lo que hay debajo, se pinta directamente aquí (mismo resultado).
    if (weather && weather->active()) weather->applyEffect(canvas_, scrollX_, scrollY_, map.drawOverlay() ? nullptr : &foreground_);
    lap(Climate);
    fog_.apply(canvas_, visualRandom());
    lap(Fog);
    // Casillas con la pieza de niebla 0 (opaca y negra entera): quedan en negro. Durante una transición solo
    // si también lo eran en la niebla vieja (entonces se copian enteras, sin cambiar).
    const uint8_t* black = nullptr;
    if (fog_.hasCurrent() && targetFogKeys_.size() == static_cast<size_t>(kColumns * kRows) &&
        oldFogKeys_.size() == targetFogKeys_.size()) {
        blackTiles_.resize(targetFogKeys_.size());
        const bool transitioning = fog_.transitioning();
        for (size_t t = 0; t < blackTiles_.size(); ++t) {
            blackTiles_[t] = targetFogKeys_[t] == 0 && (!transitioning || oldFogKeys_[t] == 0);
        }
        black = blackTiles_.data();
    }
    if (settings().display.fancyLighting) applyDarkness(canvas_, map, fx, fy, kColumns, kRows, black);  // DarknessControl
    lap(Darkness);

    // 8) Interfaz sobre el mapa (UISprites): contornos, iconos y textos flotantes.
    for (const std::vector<UISprite>* list : {&uiSprites_, &uiSpritesTop_}) {
        for (const UISprite& s : *list) {
            if (s.barks) s.barks->draw(canvas_, s.x, s.y);
            else if (s.image) s.image->drawOnto(canvas_, s.x, s.y);
            else s.owned.drawOnto(canvas_, s.x, s.y);
        }
    }

    // 9) Temblor (TextureTools.shakeScreen): el lienzo sin un margen de 4 px se copia desplazado al azar.
    //    (GenericEffectsControl.shakeScreen: el contador baja aunque el ajuste "Screen Shaking" lo impida)
    if (screenShake_ != 0) {
        --screenShake_;
        if (settings().display.screenShake) {
            constexpr int kMargin = 4;
            const int dx = visualRandom().range(0, kMargin * 2), dy = visualRandom().range(0, kMargin);
            shakeBuffer_ = canvas_.region(kMargin, kMargin, kCanvasWidth - 2 * kMargin, kCanvasHeight - 2 * kMargin);
            shakeBuffer_.copyOnto(canvas_, dx, dy);
        }
    }

    // 10) Cortina al entrar en un mapa (GenericEffectsControl.pullCurtain): negro desde los dos lados que se
    //     abre desde el centro.
    if (curtain_ != 0.0f) {
        curtain_ = std::max(0.0f, curtain_ - 0.02f);
        const float degree = std::min(curtain_, 1.0f);
        const float limit = static_cast<float>(kCanvasWidth / 2) * degree;
        int columns = 0;  // el original pinta j = 0, 1, … mientras j < limit
        while (static_cast<float>(columns) < limit) ++columns;
        if (columns > 0) {
            canvas_.fillRect(0, 0, columns, kCanvasHeight, kBlack);
            canvas_.fillRect(kCanvasWidth - columns, 0, columns, kCanvasHeight, kBlack);
        }
    }
}

Color32 MapView::paletteColor(const char* id, Color32 fallback) const {
    const ColorDef* d = data_ ? data_->color(id) : nullptr;
    return d ? d->color : fallback;
}

Color32 MapView::outlineColor(const Character& c, bool flash) const {
    // Character.getOutlineColor: 'flag' = resaltado forzado o es el que se señala en la lista de iniciativa.
    auto col = [&](const char* id, Color32 fallback) { return paletteColor(id, fallback); };
    const bool even = animation_.frame() % 2 == 0;  // MapIllustrator.CURRENT_FRAME
    const bool flag = c.effects().forceHighlight() || (combat_.active && combat_.initiativeHover == &c);
    const Color32 white = col("COL_White", kWhite), grayLight = col("COL_GrayLight", Color32{178, 178, 178, 255});
    if (c.isHostile()) {
        if (flash || flag) return even ? grayLight : col("COL_RedLight", Color32{255, 119, 119, 255});
        return col("COL_RedLight", Color32{255, 119, 119, 255});
    }
    const Color32 greenLight = col("COL_GreenLight", Color32{170, 255, 102, 255});
    if (flash) return even ? white : greenLight;
    // shouldBeIndicatedAsPersonOfInterest: mercenarios, PJ y únicos con algo que decir al tocarlos.
    const CharacterDef& d = c.def();
    const bool interest = c.isMercenary() || c.isPC() || (c.isUnique() && (!d.contactTrigger.empty() || !d.firstTimeContactTrigger.empty()));
    if (interest) {
        if (c.isPC()) return flag ? (even ? white : greenLight) : col("COL_Green", Color32{0, 204, 85, 255});
        const Color32 cyan = col("COL_Cyan", Color32{170, 255, 238, 255});
        return flag ? (even ? white : cyan) : cyan;
    }
    if (flag) return even ? white : grayLight;
    return col("COL_Gray", Color32{119, 119, 119, 255});
}

void MapView::drawCharacterPath(Character& c, int xOffset, int yOffset) {
    // MapIllustrator.drawCharacterPath (solo los PJ con movimientos que les queden).
    if (!c.navigationCourseHasNodes() || !c.isPC() || !c.hasRemainingCombatMovesOrAttacks()) return;
    const std::vector<std::pair<int, int>>& course = c.navigationCourse();
    const int remaining = c.exactRemainingCombatMovesIncludingAttacks();
    for (size_t i = 0; i < course.size(); ++i) {
        const int x = course[i].first, y = course[i].second;
        if (!mapForPath_ || !mapForPath_->isPointInView(x, y, 0)) continue;
        if (i == course.size() - 1 && (mapForPath_->partyRaw(x, y) || mapForPath_->propAt(x, y))) break;
        UISprite s;
        const bool red = static_cast<int>(i) >= remaining && combat_.combatHighlights;
        s.image = assets_.image(red ? "images/guiicons/pathpipred" : "images/guiicons/pathpipgreen");
        s.x = x * kTile - xOffset + 5;
        s.y = y * kTile - yOffset + 5;
        if (s.image) uiSprites_.push_back(std::move(s));
    }
}

const Image* MapView::vehicleFrame(const VehicleDef& v, int frame) {
    // Vehicle.getModelTexture / getIdleModelTexture: images/models/<modelPath> (vacío: "Caravel"), hoja de 4 columnas.
    const std::string path = "images/models/" + (v.modelPath.empty() ? std::string("caravel") : v.modelPath);
    return assets_.subImage(path, frame);
}

void MapView::drawParty(Map& map, Party& party, int tileX, int tileY, Party& playerParty, bool overlandMap,
                        const std::function<void(Character&)>& ensureModel) {
    if (party.isEmpty()) return;
    const MapCell& cell = map.cell(tileX, tileY);
    const TileState& tile = map.state(tileX, tileY);
    const bool illuminated = tile.light.isIlluminated();
    // MapTile.getHeightOffset / getConcealmentOffset / wading (hierba alta, o agua animada con hierba alta)
    const bool wading = cell.concealment && cell.animateAsWater;
    party.setTargetHeight(wading ? -8 : (cell.concealment ? -1 : 0));
    party.setConcealmentOffset(wading ? 8 : (cell.concealment ? 8 : 0));
    party.setWading(wading);
    if (&party != &playerParty) party.updatePhysics();  // (el del jugador ya lo ha hecho el juego en este tick)

    const int xOffset = firstTileX() * kTile, yOffset = firstTileY() * kTile;
    int num = party.pixelX() - xOffset;
    int num2 = party.pixelY() - yOffset;
    Character& c = *party.current();
    if (!c.visual().model && ensureModel) ensureModel(c);
    // En combate los vivos se apartan 2 px de las casillas ocupadas de al lado (getPixelOffsetForNearbyCharacters).
    if (!c.isDead() && combat_.active) {
        int dx = 0, dy = 0;
        map.pixelOffsetForNearbyCharacters(tileX, tileY, dx, dy);
        num += dx;
        num2 += dy;
    }
    const Character* focus = combat_.active ? combat_.current : playerParty.current();
    const bool tactical = drawTacticalSymbols();
    const int tilePixelX = tileX * kTile - xOffset, tilePixelY = tileY * kTile - yOffset;
    if (tactical && tile.spottedOnce && c.isSpotted() && !party.isPartyDead() && focus) {
        if (tacticalIcon_.empty()) {
            if (const Image* icon = assets_.image("images/guiicons/tacticalcharacterindicator")) tacticalIcon_ = *icon;
        }
        if (!tacticalIcon_.empty()) {  // clearToColorIfNotBlack con su color de contorno
            const bool flash = &c == focus || (focus->isPC() && &c == focus->targetOpponent());
            const Color32 color = outlineColor(c, flash);
            Color32* px = tacticalIcon_.data();
            for (int k = 0, n = tacticalIcon_.width() * tacticalIcon_.height(); k < n; ++k) {
                if (px[k].a != 0 && (px[k].r | px[k].g | px[k].b) != 0) px[k] = color;
            }
            UISprite s;
            s.image = &tacticalIcon_;
            s.x = tilePixelX;
            s.y = tilePixelY;
            uiSprites_.push_back(std::move(s));
        }
    }
    // Character.getXOffset / getYOffset
    const int padding = c.isPaperDoll() ? CharacterModel::kXPadding : CharacterModel::kPadding;
    int xOff = padding + c.def().modelXOffset;
    int yOff = 4 + c.currentHeight() + c.def().modelYOffset;
    if (c.isPaperDoll() && c.isDead() && !c.hasDynamicAnimation()) {
        xOff = c.facesRight() ? 30 : 0;
        yOff = -8 + c.currentHeight();
    }
    const int num4 = -xOff;
    int num5 = yOff;
    int num6 = 2;
    if (tileY == map.height() - 1) {
        num5 = 0;
        num6 = -3;
    }
    // Bajo un mapa superior vacío (cielo abierto), en la capa delantera para no quedar bajo los aleros.
    const Map* above = map.above();
    const bool front = above && !cell.overlay && above->isVoid(tileX, tileY) && !party.isPartyDead();
    Image& target = front ? animatedForeground_ : canvas_;
    auto draw = [&](const Image& image, int x, int y) {
        if (front) markForeground(x, y, image.width(), image.height());
        image.drawOnto(target, x, y);
    };

    if (c.concealmentOffset() == 0 && !party.isPartyDead() && !party.vehicle && shadow_) draw(*shadow_, num, num2 + num6);
    num2 += party.bounceOffset();
    if (illuminated || party.isSpotted() || party.isPC()) {
        const Image* texture = nullptr;
        if (party.vehicle) {
            // Party.getModelTexture con barco: su fotograma con 16 px a cada lado, mirando como el protagonista.
            if (const Image* ship = vehicleFrame(*party.vehicle, waterAnimation_.frame())) {
                vehicleModel_ = Image(ship->width() + 32, ship->height());
                ship->drawOnto(vehicleModel_, 16, 0);
                const Character* main = party.mainCharacter();
                if (main && !main->facesRight()) vehicleModel_.flipHorizontally();
                texture = &vehicleModel_;
            }
        } else if (CharacterModel* model = c.visual().model.get()) {
            const bool overlandItem = c.isPC() && overlandMap;  // drawOverlandItem: el estandarte
            texture = model->frame(c.currentFrame(overlandMap), c.facesRight(), overlandItem, false, c.isInCombat());
        }
        if (tile.spottedOnce && c.isSpotted() && texture && !c.isDead()) {
            // ¿Se resalta con un contorno? (bajo techo o al aire libre bajo un mapa superior, escondido, el del
            // turno y su objetivo, el que se señala en la iniciativa o con el ratón…)
            const bool forceOutside = above && above->isValid(tileX, tileY) && above->cell(tileX, tileY).forceOutside;
            bool highlight = c.effects().forceHighlight() || overlandHighlights_ || combat_.highlightAll ||
                             (combat_.active && combat_.initiativeHover == &c) ||
                             cell.overlay || forceOutside;
            if (!highlight && combat_.combatHighlights && focus && &c == focus->targetOpponent() &&
                (!focus->isPC() || !focus->hasAreaEffectSelectionSet())) {
                highlight = true;
            }
            if (!highlight && combat_.combatHighlights && &c == focus) highlight = true;
            if (!highlight) highlight = c.isHidden();
            if (!highlight && map.hasMouseTile() && tileX == map.mouseX() && tileY == map.mouseY() && !combat_.anyKeyDown) highlight = true;
            if (highlight && !tactical) {
                UISprite s;
                const bool flash = focus && (&c == focus || (focus->isPC() && &c == focus->targetOpponent()));
                s.owned = texture->outline(outlineColor(c, flash));
                s.x = num - 1 + num4;  // (el contorno tiene 1 px más por cada lado)
                s.y = num2 - 1 + num5;
                uiSprites_.push_back(std::move(s));
            }
            int extra = 0;
            if (combat_.combatHighlights && focus && &c == focus->targetOpponent()) {
                // TextureTools.createShortHealthBar: vitalidad (verde) y heridas (violeta) en 15 px.
                UISprite s;
                const Image* box = assets_.image("images/guiicons/lifebox");
                s.owned = box ? *box : Image(17, 4);
                auto bar = [&](int y, Color32 color, float fraction) {
                    int i = 1;
                    const float limit = 15.0f * fraction;
                    for (; static_cast<float>(i) < limit; ++i) {
                        if (i < s.owned.width() && y < s.owned.height()) s.owned.at(i, y) = color;
                    }
                };
                const float vit = c.maxVitality() == 0 ? 0.0f : static_cast<float>(c.vitality()) / static_cast<float>(c.maxVitality());
                const float wnd = c.maxWounds() == 0 ? 0.0f : static_cast<float>(c.wounds()) / static_cast<float>(c.maxWounds());
                bar(2, paletteColor("COL_Green", Color32{86, 172, 77, 255}), vit);
                bar(1, paletteColor("COL_Violet", Color32{142, 60, 151, 255}), wnd);
                s.x = tactical ? tilePixelX : num;  // con los símbolos tácticos, sobre la casilla
                s.y = tactical ? tilePixelY + 14 : num2 + num5 + 21;
                uiSprites_.push_back(std::move(s));
                extra = 4;
            }
            const int y2 = num2 + num5 + 23 + extra;
            if (c.isFlanked()) {
                UISprite s;
                s.image = assets_.image("images/guiicons/flankedicon");
                s.x = num + 3;
                s.y = y2;
                if (s.image) uiSprites_.push_back(std::move(s));
            }
            if (&c == focus && c.isPC() && c.chargeCounter() > 0) {
                for (int i = 0; i < c.chargeCounter(); ++i) {
                    UISprite s;
                    s.image = assets_.image("images/guiicons/momentumicon");
                    s.x = num + 4 + 3 * i;
                    s.y = y2;
                    if (s.image) uiSprites_.push_back(std::move(s));
                }
            }
        }
        if (c.effects().shaken()) screenShake_ = 10;  // genericEffectsControl.setScreenShake(10)
        if (texture && !c.isHidden()) {
            if (cell.concealment) {
                // TextureData.clearPartially / drawWaterEdge: lo que queda por debajo de la hierba o del agua.
                conceal_ = *texture;
                int height = c.concealmentOffset();
                if (wading) {
                    const int phase = (tileX + waterAnimation_.frame()) % 4;
                    if (phase == 1 || phase == 3) ++height;
                    else if (phase == 2) height += 2;
                }
                const int w = conceal_.width();
                for (int y = 0; y < height && y < conceal_.height(); ++y) {
                    for (int x = 0; x < w; ++x) conceal_.at(x, y) = Color32{0, 0, 0, 0};
                }
                if (wading && data_) {
                    auto paint = [&](int row, const char* colorId) {
                        const ColorDef* d = data_->color(colorId);
                        if (!d || row < 0 || row >= conceal_.height()) return;
                        for (int x = 0; x < w; ++x) {
                            Color32& px = conceal_.at(x, row);
                            if (px.a != 0 && !(px.r == 0 && px.g == 0 && px.b == 0)) px = d->color;
                        }
                    };
                    paint(height + 1, "COL_BlueLight");
                    paint(height, "COL_Blue");
                }
                texture = &conceal_;
            }
            // Destellos: la silueta de un color al azar (estados malos, buenos) o roja a medias (daño).
            auto tinted = [&](std::initializer_list<const char*> ids) {
                const int pick = visualRandom().range(0, static_cast<int>(ids.size()));
                const Color32 color = paletteColor(*(ids.begin() + pick), kWhite);
                if (front) markForeground(num + num4, num2 + num5, texture->width(), texture->height());
                texture->drawOntoTinted(target, num + num4, num2 + num5, color);
            };
            if (c.effects().negativeFlash()) tinted({"COL_White", "COL_Violet", "COL_Blue", "COL_Red", "COL_RedLight"});
            else if (c.effects().positiveFlash()) tinted({"COL_White", "COL_BlueLight", "COL_Cyan", "COL_GreenLight"});
            else if (c.effects().damageFlash() && visualRandom().range(0, 100) < 50) tinted({"COL_Red", "COL_RedLight"});
            else draw(*texture, num + num4, num2 + num5);
        }
    } else if (!cell.concealment && tile.spotted) {
        UISprite s;
        s.image = assets_.subImage("images/models/unseenicon", animation_.frame());
        s.x = num;
        s.y = num2 + num5;
        if (s.image) uiSprites_.push_back(std::move(s));
    }
    // El líder escondido: "N% Stealth" (amarillo si alguien le está mirando) bajo sus pies.
    if (c.isPC() && &c == playerParty.current() && c.isHidden() && data_) {
        const ColorDef* color = data_->color(c.isBeingObserved() ? "COL_Yellow" : "COL_GreenLight");
        const std::string text = std::to_string(c.hiddenDegree()) + "% Stealth";
        const Color32 col = color ? color->color : kWhite;
        if (text != stealthText_ || !(col.r == stealthColor_.r && col.g == stealthColor_.g && col.b == stealthColor_.b)) {
            stealthText_ = text;
            stealthColor_ = col;
            stealthImage_ = bakeFancyString(assets_, data_->font("FON_TinyFont"), text, col);
        }
        UISprite s;
        s.image = &stealthImage_;
        s.x = num - 16;
        s.y = num2 + num5 + 21;
        uiSprites_.push_back(std::move(s));
    }
    // Combate: la mira sobre el objetivo del PJ del turno, el camino que va a seguir y los textos tácticos.
    if (combat_.active && focus && focus->isPC() && focus->targetOpponent() == &c && !focus->isVulnerable() && !focus->isDead() &&
        focus->hasRemainingCombatMovesOrAttacks() && !c.isDead() && !focus->hasAreaEffectSelectionSet()) {
        UISprite s;  // getCrosshairPath: "CrosshairSword"
        s.image = assets_.subImage("images/guiicons/crosshairsword", animation_.frame());
        const bool onTile = tactical && !party.isPartyDead();
        s.x = onTile ? tilePixelX : num;
        s.y = onTile ? tilePixelY : num2 + num5;
        if (s.image) uiSprites_.push_back(std::move(s));
    }
    if (combat_.active && &c == focus) drawCharacterPath(c, xOffset, yOffset);
    const std::string tacticalText = c.takeTacticalHoverText();
    if (!tacticalText.empty()) tacticalTexts_.push_back({tacticalText, num + 8, num2 + 40});
    // Textos flotantes (BarkControl.getBarkSprites): avanzan solo los de los personajes que se dibujan (los del
    // grupo del jugador fuera de combate los avanza el juego) y se paran mientras hay un texto táctico.
    if (!combat_.tacticalTextActive) {
        if (&party != &playerParty) c.barks().tick(visualRandom());
        if (tile.spottedOnce && c.isSpotted() && !c.barks().empty()) {
            UISprite s;
            s.barks = &c.barks();
            s.x = num;
            s.y = num2;
            uiSprites_.push_back(std::move(s));
        }
    }
    // La luz de sus efectos (fuego, destellos: halo verde y luz en las casillas de alrededor en este dibujado) y
    // la que lleva (farol, antorcha o un estado que alumbra): MapIllustrator.drawLight, sumando, centrado.
    auto halo = [&](const std::string& model) {
        const Image* img = assets_.image("images/light/" + model);
        if (img) img->drawAdditive(canvas_, num + 8 - img->width() / 2, num2 + 8 - img->height() / 2);
    };
    if (c.effects().illuminatingArea()) {
        halo("Round2Green");
        map.applyEffectLight(c.tileX(), c.tileY(), VisualEffects::lightDistance(), c.effects().lightStrength());
    }
    if (c.lightStrength() > 0.0f) halo(c.lightImage());
}

void MapView::resetForNewMap() {
    // Cada mapa del original tiene su propio MapIllustrator: al entrar en otro no hay transición de niebla
    // desde el anterior (clearOverlays) y los techos empiezan de cero. Se cierra la cortina (Map.setCurtain).
    builtValid_ = false;
    fog_.finish();
    roofs_.reset();
    curtain_ = kMaxCurtain;
}

const char* MapView::sectionName(int section) {
    static const char* const kNames[SectionCount] = {"TERRENO", "ANIMADOS", "PROPS", "LUCES", "CAPAS", "CLIMA", "NIEBLA", "OSCURIDAD"};
    return section >= 0 && section < SectionCount ? kNames[section] : "?";
}

void MapView::takeProfile(double out[SectionCount]) {
    const int ticks = profileTicks_ > 0 ? profileTicks_ : 1;
    for (int i = 0; i < SectionCount; ++i) {
        out[i] = profile_[i] / ticks;
        profile_[i] = 0.0;
    }
    profileTicks_ = 0;
}

void MapView::present(Image& screen) const {
    // UIMap.updateTexture(12 - scrollX, -scrollY, …). Se copian filas enteras: los píxeles transparentes del
    // lienzo (fuera del mapa) son (0,0,0,0) y se ven negros porque la textura de pantalla no usa alfa.
    const int x0 = kMapXAnchor - scrollX_, y0 = -scrollY_;
    canvas_.copyOnto(screen, x0, y0);
    // Franjas que el lienzo no cubre según el desplazamiento (a izquierda/derecha y arriba), en negro.
    if (x0 > 0) screen.fillRect(0, 0, x0, screen.height(), kBlack);
    if (x0 + kCanvasWidth < screen.width()) screen.fillRect(x0 + kCanvasWidth, 0, screen.width() - (x0 + kCanvasWidth), screen.height(), kBlack);
    if (y0 + kCanvasHeight < screen.height()) screen.fillRect(0, y0 + kCanvasHeight, screen.width(), screen.height() - (y0 + kCanvasHeight), kBlack);
}

}  // namespace skald

