#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "core/Random.h"
#include "game/AnimationStrip.h"
#include "game/Barks.h"
#include "game/CharacterModel.h"
#include "game/Map.h"
#include "game/MapEffects.h"
#include "game/Party.h"

namespace skald {

// Lo que el dibujo del mapa necesita saber del combate (los argumentos de Map.getIllustratedOutputMap).
struct CombatView {
    bool active = false;                       // DataControl.isCombatActive
    const Character* current = nullptr;        // el personaje del turno (o el PJ que se coloca)
    bool combatHighlights = false;
    bool highlightAll = false;                 // highlightAllCharacters (colocación)
    const Character* initiativeHover = nullptr;  // UIInitiativeList.getCurrentCharacter
    bool tacticalTextActive = false;           // HoverElementControl.hasTacticalText (no se ven los textos flotantes)
    bool anyKeyDown = false;                   // SkaldIO.anyKeyDown (sin contorno bajo el ratón)
};

// Texto táctico que un personaje pide al dibujarse ("Critical Hit!"), en coordenadas de pantalla del original.
struct TacticalHover {
    std::string text;
    int x = 0, y = 0;
};

// Cámara y dibujado del mapa (MapIllustrator + ScrollControl + parte de MapTileGrid).
class MapView {
public:
    static constexpr int kTile = 16;
    static constexpr int kViewWidth = 23;  // ScreenDimensions.ILLUSTRATED_MAP_WIDTH
    static constexpr int kViewHeight = 17;
    static constexpr int kHalfWidth = kViewWidth / 2;
    static constexpr int kHalfHeight = kViewHeight / 2;
    static constexpr int kRim = 2;
    static constexpr int kColumns = kViewWidth + kRim;
    static constexpr int kRows = kViewHeight + kRim;
    static constexpr int kCanvasWidth = kColumns * kTile;  // 400
    static constexpr int kCanvasHeight = kRows * kTile;    // 304
    static constexpr int kMapXAnchor = 12;                 // GUIControl.MAP_X_ANCHOR

    explicit MapView(Assets& assets);
    // Colores de los contornos (C64Color) y demás datos.
    void setData(const GameData* data) { data_ = data; }
    void setEffectColors(const EffectColors* colors) { effectColors_ = colors; }

    // Centra la cámara en el grupo y detiene el desplazamiento (MapTileGrid.centerViewPort).
    void center(int x, int y);
    // MapTileGrid.setViewportPosition: mueve la vista (con desplazamiento suave, como un paso).
    void setViewportPosition(int x, int y) { setViewport(x, y); }
    void setCombatView(const CombatView& view) { combat_ = view; }
    // StateBase.drawHighlights: al explorar, con la tecla de resaltar (o el clic derecho) mantenida.
    void setOverlandHighlights(bool value) { overlandHighlights_ = value; }
    // MapIllustrator.drawTacticalSymbols: la tecla de resaltar mantenida y si es el turno del jugador.
    void setTacticalInputs(bool highlightKey, bool planningPlayer) {
        tacticalKey_ = highlightKey;
        tacticalPlanningPlayer_ = planningPlayer;
    }
    // Los textos tácticos que han pedido los personajes en el último tick (se vacía al tomarlos).
    std::vector<TacticalHover> takeTacticalTexts() {
        std::vector<TacticalHover> out;
        out.swap(tacticalTexts_);
        return out;
    }
    // Llamar después de mover el grupo (MapTileGrid.setPosition con la zona muerta de la cámara).
    void onPartyMoved(int dx, int dy, int newX, int newY);
    // Recalcula visión, luz, techos y niebla (Map.updateDrawLogic). Tras entrar en un mapa y tras cada paso.
    void refresh(Map& map, const Party& party);
    // Obliga a reconstruir todo en el próximo refresh.
    void invalidate() { builtValid_ = false; }
    // Al entrar en otro mapa: reconstruir todo, sin fundidos desde el mapa anterior, y cerrar la cortina.
    void resetForNewMap();
    // GenericEffectsControl: cortina (al entrar en un mapa o con el script {curtain}) y temblor ({shakeScreen|N}).
    void setCurtain() { curtain_ = kMaxCurtain; }
    void setScreenShake(int ticks) { screenShake_ = ticks; }
    // MapIllustrator.clearOverlays: la niebla salta a su estado final, sin transición.
    void clearOverlays() { fog_.finish(); }
    bool isScrollReady() const { return scrollX_ == 16 && scrollY_ == 16; }
    void stopScroll() { scrollX_ = scrollY_ = 16; }
    // Map.isMapReady: sin desplazamiento y con la cortina casi abierta.
    bool isMapReady() const { return isScrollReady() && curtain_ < 0.6f; }

    // Un tick de 60 Hz: avanza animaciones, desplazamiento y fundidos y compone el lienzo del mapa
    // (MapIllustrator.applyMapOverlay). El original también dibujaba dentro de su FixedUpdate.
    // 'playerParty' es el grupo del jugador (sus personajes ya han movido su física en este tick);
    // 'ensureModel' crea el modelo de un personaje que aún no lo tiene.
    void tick(Map& map, Party& playerParty, bool overlandMap, const std::function<void(Character&)>& ensureModel);
    // Copia el lienzo ya compuesto en la pantalla de 480x270.
    void present(Image& screen) const;

    int viewportX() const { return viewportX_; }
    int scrollX() const { return scrollX_; }
    int scrollY() const { return scrollY_; }
    // MapIllustrator.CURRENT_FRAME: fotograma (0-3) de la animación general a 4 por segundo.
    int animationFrame() const { return animation_.frame(); }
    int viewportY() const { return viewportY_; }

    // Perfil de tiempos por sección de tick() (para optimizar en la Vita).
    enum Section { Terrain, Animated, Props, Lights, Overlays, Climate, Fog, Darkness, SectionCount };
    static const char* sectionName(int section);
    // Media en ms por tick de cada sección desde la última llamada; reinicia los contadores.
    void takeProfile(double out[SectionCount]);

    // La casilla de la esquina inferior izquierda del lienzo.
    int firstTileX() const { return viewportX_ - (kHalfWidth + 1); }
    int firstTileY() const { return viewportY_ - (kHalfHeight + 1); }

private:
    void setViewport(int x, int y);
    void drawTileLayers(Image& target, const MapCell& cell, size_t first, size_t last, int px, int py);
    void drawProps(Map& map);
    void updatePropParticles(MapProp& prop, int xOffset, int yOffset);
    void markForeground(int x, int y, int w, int h);
    // MapIllustrator.drawParty: un grupo de una casilla (sombra, modelo, contorno, icono de no visto, textos).
    void drawParty(Map& map, Party& party, int tileX, int tileY, Party& playerParty, bool overlandMap,
                   const std::function<void(Character&)>& ensureModel);
    // Character.getOutlineColor
    Color32 outlineColor(const Character& c, bool flash) const;
    Color32 paletteColor(const char* id, Color32 fallback) const;
    // drawCharacterPath: los puntos del camino del personaje del turno (verdes; rojos los que no le dan los pasos).
    void drawCharacterPath(Character& c, int xOffset, int yOffset);
    void computeFogKeys(const Map& map, std::vector<uint8_t>& keys) const;
    void drawFog(const Map& map, Image& target, const std::vector<uint8_t>& keys);
    void buildTerrain(const Map& map);  // MapIllustrator.makeTerrainMap
    // Igual que buildTerrain cuando la cámara se ha movido una casilla: desplaza lo que ya había y dibuja
    // solo las casillas que entran (cada casilla solo pinta dentro de sus 16x16, así que da lo mismo).
    void scrollTerrain(const Map& map, int dx, int dy);
    void drawTerrainTile(const Map& map, int i, int j);

    Assets& assets_;
    int viewportX_ = 0;
    int viewportY_ = 0;
    int scrollX_ = 16;  // 16 = en reposo; 0 o 32 al empezar a desplazarse
    int scrollY_ = 16;
    Image canvas_;                // illustratedMapAnimated
    Image terrain_;               // illustratedMapTerrain (se rehace solo al cambiar la vista)
    Image terrainOverlay_;        // illustratedMapTerrainOverlay
    OpaqueSpans terrainOverlaySpans_;
    Image animatedForeground_;    // illustratedMapAnimatedForeground
    bool foregroundUsed_ = false;
    int fgX0_ = 0, fgY0_ = 0, fgX1_ = 0, fgY1_ = 0;  // rectángulo usado en animatedForeground_
    Image foreground_;            // illustratedMapTerrainForeground (techos del mapa superior)
    AnimationStrip animation_{4.0f, true};
    AnimationStrip waterAnimation_{6.0f, true};
    CellularOverlay fog_;
    ForegroundFader roofs_;
    bool builtValid_ = false;  // terreno/techos construidos para builtViewport*
    bool terrainShiftable_ = true;  // todas las capas de 16x16 (si no, no se puede desplazar el terreno)
    int builtViewportX_ = 0, builtViewportY_ = 0;
    bool fogDrawOverlay_ = true;  // drawOverlay con el que se dibujó la última niebla "nueva"
    std::vector<uint8_t> fogKeys_;        // pieza de niebla de cada casilla de la vista (cálculo en curso)
    std::vector<uint8_t> targetFogKeys_;  // piezas de la última niebla "nueva"
    std::vector<uint8_t> oldFogKeys_;     // piezas de la niebla "vieja" de la transición en curso
    std::vector<uint8_t> blackTiles_;     // casillas que la niebla deja enteras en negro (para la oscuridad)
    static constexpr float kMaxCurtain = 1.2f;
    float curtain_ = 0.0f;        // GenericEffectsControl.curtain: 1,2 al entrar en un mapa, baja 0,02 por tick
    int screenShake_ = 0;         // ticks de temblor que quedan
    Image shakeBuffer_;
    double profile_[SectionCount] = {};
    int profileTicks_ = 0;
    const Image* fogTiles_[16] = {};   // images/tiles/fogofwar, subimágenes 0..15
    const Image* edgeFog_[16] = {};    // images/tiles/edgefog
    const Image* shadow_ = nullptr;       // images/models/shadowsmall
    const GameData* data_ = nullptr;
    const EffectColors* effectColors_ = nullptr;
    // UISprites: lo que va encima de la niebla y la oscuridad (contornos, iconos y textos flotantes), en orden.
    struct UISprite {
        const Image* image = nullptr;
        Image owned;
        const Barks* barks = nullptr;
        int x = 0, y = 0;
    };
    std::vector<UISprite> uiSprites_;
    bool overlandHighlights_ = false;  // StateBase.drawHighlights (tecla de resaltar o clic derecho mantenido)
    bool tacticalKey_ = false, tacticalPlanningPlayer_ = false;
    bool drawTacticalSymbols() const;
    // Character.tacticalCharacterIndicator: el original recolorea la MISMA imagen (la del búfer) para cada personaje,
    // así que en pantalla todos salen con el color del último que se dibuja (rareza conservada).
    Image tacticalIcon_;
    // ImageOutlineDrawer: los contornos de los props resaltados (por imagen y color).
    std::map<std::pair<const Image*, uint32_t>, Image> propOutlines_;
    const Image* propOutline(const Image& image, Color32 color);
    // Prop.getModelTexture con colorSwap: la imagen con los colores de su paquete de aspecto (si tiene).
    const Image* propImage(MapProp& prop, const Image* image);
    std::vector<UISprite> uiSpritesTop_;  // UISpritesTopLayer: la sombra de la casilla bajo el ratón
    CombatView combat_;
    Map* mapForPath_ = nullptr;  // el mapa que se está dibujando (para los puntos del camino)
    std::vector<TacticalHover> tacticalTexts_;
    std::vector<std::pair<int, int>> fxParties_;  // casillas cuyos personajes actualizan sus partículas (drawPartyFX)
    std::vector<std::pair<int, int>> charactersInView_, corpsesInView_;  // casillas, en el orden del original
    Image conceal_;  // copia del modelo para quitarle la parte oculta (hierba alta, agua)
    Image vehicleModel_;  // el barco del grupo con su margen (Party.getModelTexture)
    const Image* vehicleFrame(const VehicleDef& v, int frame);
    std::string stealthText_;  // "N% Stealth" ya compuesto
    Color32 stealthColor_{};
    Image stealthImage_;
};

}  // namespace skald
