#pragma once

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/Assets.h"
#include "game/Weather.h"
#include "game/LightLevel.h"
#include "game/VisualEffects.h"
#include "game/AnimationStrip.h"
#include "game/Calendar.h"
#include "game/GameData.h"
#include "game/Items.h"

namespace skald {

class SaveData;

class Character;
class Party;
class Random;

// Una capa de imagen de una casilla (MapTile.TextureBuffer.ImageLayer).
struct TileLayer {
    const TerrainTile* terrain = nullptr;  // nunca nulo
    int subImage = 0;
    const Image* image = nullptr;  // subimagen ya recortada; nulo si no se dibuja (técnico/info/sin hoja)
};

// Estado estático de una casilla, construido como en MapTile(…, terrainDataGround, terrainDataWall).
struct MapCell {
    std::vector<TileLayer> layers;  // primero las capas de suelo ("Ground"), luego el resto, en orden
    int groundLayers = 1;           // numberOfGroundLayers (mínimo 1, como en el original)
    bool voidTile = true;           // sin ningún terreno
    bool impassable = false;
    bool overlay = false;  // las capas que no son de suelo se dibujan por encima de los personajes
    bool drawBehind = false;
    bool animateAsWater = false;
    bool noVisibility = false;
    bool forceOutside = false;
    bool npcBlocked = false;   // MapTile.NPCBlocked
    bool concealment = false;  // MapTile.concealment (hierba alta; si además es agua animada, se vadea)
    bool water = false;     // sin barco no se puede entrar
    const TerrainTile* info = nullptr;  // casilla de información (título y descripción del lugar)
    const TerrainTile* nameTile = nullptr;  // la última casilla de información con título (MapTile.getName)
    // MapTile.setTerrain: de las casillas de información, cada dato por separado (gana la última capa que lo
    // tenga): el id (MapTile.getId), el % de encuentro y los mapas de combate.
    const TerrainTile* idTile = nullptr;
    int encounterChance = 0;
    const std::vector<std::string>* encounterMaps = nullptr;
    int light = 0;
    int prop = -1;          // índice en Map::props() o -1
    int guestProp = -1;     // MapTile.guestPropContainer: prop de varias casillas que también ocupa esta, o -1
    std::string animation;  // última animación aplicada (agua, oleaje…)
    const Image* animationFrames[4] = {};  // fotogramas 0..3 de esa animación, resueltos al cargar
};

// Un prop colocado en el mapa. Los datos fijos están en 'data'; el resto es su estado, que cambia al jugar
// (Prop.dynamicData). La interacción está en game/Props.cpp.
struct MapProp {
    const PropData* data = nullptr;
    int x = 0;
    int y = 0;
    const Image* image = nullptr;          // modelo actual (images/props/…): cambia al abrir una puerta o un cofre
    std::string modelPath;                 // instanceData.modelPath (el de 'image')
    std::vector<const Image*> animationFrames;  // si data->animation no está vacía (los que usan sus tiras)
    const Image* lightImage = nullptr;     // halo de luz (images/light/…), si emite luz
    AnimationStrip animation{6.0f, true};  // la de base: su animationStrip o ANI_PropBase (0..3 a 6 fps, al azar)
    // BaseAnimationContainer.dynamicAnimationContainer (setPropAnimation): sustituye a la de base hasta que acaba
    // y entonces sigue su exitTarget (si no tiene, vuelve la de base).
    std::optional<AnimationStrip> dynamicAnimation;
    std::string dynamicAnimationId;  // (para guardarla)
    int shownFrame = 0;              // el último fotograma pedido (Prop.getFrame)
    std::shared_ptr<VisualEffects> effects;  // SkaldPhysicalObject.visualEffects (se crea al usarse)

    // Estado dinámico (empieza con los valores de 'data').
    bool active = true;
    bool locked = false;
    bool impassable = false;
    bool noVisibility = false;
    bool hidden = false;
    bool removed = false;  // Prop.shouldBeRemovedFromGame (p. ej. un objeto recogido)
    std::string trap;
    bool dug = false;      // dynamicData.dug (ya se ha cavado)
    int hitPoints = 5;     // dynamicData.hitPoints (Prop.getMaxHP: siempre 5): al llegar a 0, la cerradura cede
    // Prop.ColorContainer (se guarda): piel, pelo, principal, secundario y terciario elegidos de su paquete de aspecto
    // la primera vez que se dibuja; vacío = aún no elegidos. Y las imágenes ya con esos colores (TextureTools.propBuffer).
    std::vector<std::string> swapColors;
    std::map<const Image*, Image> swappedImages;

    // Prop.getLight / PropLightSource.getLight
    int lightRadius() const {
        if (removed) return 0;
        return (data->type == "lightSources" && !active) ? 0 : data->light;
    }
    // Prop.getLightStrength
    float lightStrength() const { return lightRadius() == 0 ? 0.0f : data->lightStrength; }
    // Prop.shouldBeAnimated / PropActivatable.shouldBeAnimated (los activables solo se animan activos).
    bool animated() const { return !data->animation.empty() && (!data->activatable || active); }
    const Image* currentImage() const {
        if (!animated()) return image;
        return shownFrame >= 0 && shownFrame < static_cast<int>(animationFrames.size()) ? animationFrames[static_cast<size_t>(shownFrame)]
                                                                                       : nullptr;
    }
    // Prop.getFrame: avanza la animación dinámica (o la de base) y apunta el fotograma.
    void tickAnimation(const GameData& data);
};

// Estado dinámico de una casilla.
struct TileState {
    bool spotted = false;      // visible ahora (sin niebla)
    bool spottedOnce = false;  // vista alguna vez
    bool visited = false;      // el grupo ha estado aquí (MapTile.setVisited)
    LightLevel light;
};

class Map {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    Map();
    ~Map();
    Map(const Map&) = delete;
    Map& operator=(const Map&) = delete;
    // Solo este mapa: el mapa superior lo enlaza World (setAbove), que es quien guarda todos los mapas.
    bool load(Assets& assets, const GameData& data, const std::string& id);

    const std::string& id() const { return id_; }
    int width() const { return width_; }
    int height() const { return height_; }
    const MapMeta* meta() const { return meta_; }

    bool isValid(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    bool isVoid(int x, int y) const { return !isValid(x, y) || cell(x, y).voidTile; }  // MapTileGrid.isVoidTile
    const MapCell& cell(int x, int y) const { return cells_[y * width_ + x]; }
    TileState& state(int x, int y) { return states_[y * width_ + x]; }
    const TileState& state(int x, int y) const { return states_[y * width_ + x]; }

    // (En una deque: añadir props mientras se ejecuta el script de uno no invalida las referencias.)
    std::deque<MapProp>& props() { return props_; }
    const std::deque<MapProp>& props() const { return props_; }
    // GameData.getPropsByMap + isId: los que siguen en el mapa con ese id (sin distinguir mayúsculas).
    std::vector<MapProp*> propsById(const std::string& id);
    // MapTileGrid.setProp + MapTile.setProp: crea un prop en (x, y); si la casilla tenía otro, lo borra
    // (MapTile.deleteProp); el equipo de un contenedor va a su casilla y ocupa sus casillas de invitado.
    MapProp* placeProp(const PropData* data, int x, int y, Assets& assets);
    // MapTile.deleteProp: quita el prop de la casilla (y, si la casilla es invitada de otro, también ese).
    void deletePropAt(int x, int y);
    MapProp* propByIdFirst(const std::string& id);  // GameData.getFirstPropByIdOnMap
    MapProp* propAt(int x, int y);  // el de la casilla o el prop de varias casillas que la ocupa
    const MapProp* propAt(int x, int y) const;
    // Quita el prop del juego (setToBeRemoved): deja de dibujarse, de bloquear y de alumbrar.
    void removeProp(MapProp& prop);
    // MapTile.vehicle: un barco atracado en la casilla (se coge al pisarla).
    const VehicleDef* vehicleAt(int x, int y) const;
    void setVehicle(int x, int y, const VehicleDef* vehicle);
    const VehicleDef* takeVehicle(int x, int y);  // MapTile.transferVehicle
    // MapTileGrid.clearInstancesAndDelete (mapas con deleteAllOnLeave): todos los props y los objetos de las
    // casillas dejan de existir (los PNJ los quita el juego).
    void deleteAllInstances();

    // MapTile.isPassable: con terreno, sin capas impassable y sin prop que bloquee.
    bool isPassable(int x, int y) const;
    // MapTile.getSeeThrough
    bool isSeeThrough(int x, int y) const;
    bool isWater(int x, int y) const { return isValid(x, y) && cell(x, y).water; }
    // MapTileGrid.getClosestOpenTile: la casilla transitable más cercana (búsqueda por vecinos). false si no hay.
    bool closestOpenTile(int x, int y, int& outX, int& outY) const;
    // Map.testExitByEdge: mapa al que se sale por el borde (o el mapa contenedor); vacío si ninguno.
    std::string exitByEdge(int x, int y) const;

    // Posición del grupo en este mapa (MapTileGrid.setTilePosition). Se conserva al irse: al volver, el
    // grupo aparece donde estaba. Empieza en startX/startY.
    int partyX() const { return partyX_; }
    int partyY() const { return partyY_; }
    void setPartyPosition(int x, int y) { partyX_ = x; partyY_ = y; }
    // --- Objetos (MapTile.getInventory): suelo y contenedores, un inventario por casilla ---------
    struct ItemLoadout {
        int x = 0, y = 0;
        std::string id;  // equipo (LOA_*) que se pone en esa casilla al cargar el mapa
    };
    const std::vector<ItemLoadout>& itemLoadouts() const { return itemLoadouts_; }
    void setItemFactory(ItemFactory* factory) { items_ = factory; }
    // Lo crea si no existe (nulo fuera del mapa). Un contenedor de varias casillas usa la de su prop.
    Inventory* tileInventory(int x, int y);
    // Sin crearlo: nulo si la casilla no tiene objetos todavía.
    Inventory* existingTileInventory(int x, int y) const;

    // --- Personajes en las casillas (MapTile.party / deadParty) --------------------------------
    // Personajes que el mapa pone al cargarse (characters del JSON): World los crea la primera vez.
    struct CharacterSpawn {
        int x = 0, y = 0;
        std::string id;
    };
    const std::vector<CharacterSpawn>& characterSpawns() const { return characterSpawns_; }
    // MapTile.getParty: el grupo de la casilla. Si todos sus personajes han muerto pasa a ser el de los muertos;
    // si su personaje ya no está en esta casilla, se quita ("marooned").
    Party* party(int x, int y);
    Party* partyRaw(int x, int y) const { return isValid(x, y) ? parties_[static_cast<size_t>(y * width_ + x)] : nullptr; }
    Party* deadParty(int x, int y) const { return isValid(x, y) ? deadParties_[static_cast<size_t>(y * width_ + x)] : nullptr; }
    // MapTile.setParty: el grupo pasa a esta casilla (y sus personajes, a esta posición).
    void setParty(int x, int y, Party* party);
    void clearParty(int x, int y);
    void deleteParty(int x, int y);      // además, sus personajes se quedan sin posición
    void deleteDeadParty(int x, int y);
    // MapTile.addCharacter: a la lista de la casilla (crea una si no hay).
    void addCharacter(int x, int y, Character* c);
    Character* characterAt(int x, int y);      // MapTile.getCharacter
    // MapTile.playMoveSound: los pasos según el suelo (vadeando, hierba alta, escondido o normal).
    void playMoveSound(int x, int y);
    Character* liveCharacterAt(int x, int y);  // MapTile.getLiveCharacter
    bool isTileOpen(int x, int y) { return liveCharacterAt(x, y) == nullptr; }
    bool isTileOpenAndPassable(int x, int y) { return isPassable(x, y) && isTileOpen(x, y); }
    // MapTile.isTilePassableToNPC: transitable, sin agua, sin otro grupo y sin "NPCBlocked".
    bool isTilePassableToNPC(const Party* p, int x, int y) const;
    // Map.isLocationUseableForParty: todas las casillas que ocupa (los grandes, 2x2).
    bool isLocationUseableForParty(const Party* p, int x, int y) const;
    // MapTileGrid.clearInstances: al salir del mapa se quitan los personajes de las casillas (siguen en el
    // registro con su posición y vuelven al entrar: Map.populateMap).
    void clearCharacterInstances();
    // MapTileGrid.getClosestConnnectedOpenTile: la casilla libre (sin personaje vivo, transitable y sin agua) más
    // cercana por casillas conectadas, dentro de 'legal' si no está vacía. false si no hay.
    bool closestConnectedOpenTile(int x, int y, const std::vector<int>& legal, int& outX, int& outY);
    // MapTileGrid.attemptToPlaceCharacterCloseToPoint
    bool placeCharacterCloseToPoint(int x, int y, Character* c, const std::vector<int>& legal = {});

    // --- PNJ cerca del grupo (Map.moveNPC, getAllVisibleNPCs…) -----------------------------------
    // El grupo del jugador, el azar del juego y la vista (MapTileGrid.viewport), para la lógica de los PNJ.
    void setPlayerParty(Party* party, Random* random) {
        playerParty_ = party;
        random_ = random;
    }
    void setViewport(int x, int y) {
        viewportX_ = x;
        viewportY_ = y;
    }
    // MapTileGrid.isPointInView
    bool isPointInView(int x, int y, int padding) const;
    // MapTileGrid.getVisibleTiles: las casillas de la vista (índices), por columnas.
    std::vector<int> visibleTiles() const;
    // Map.alertNearbyEnemies: los enemigos cercanos se ponen alerta (y pueden empezar un combate).
    void alertNearbyEnemies();
    // MapTileGrid.getAccessibleTilesFromPoint: relleno desde (x, y) por casillas transitables sin agua dentro de la
    // vista; devuelve los índices (y * ancho + x) en el orden en que se visitan.
    std::vector<int> accessibleTilesFromPoint(int x, int y, int padding) const;
    // Map.getAccessibleTilesFromParty: además marca esas casillas (tagAsCombatAccessible) y desmarca las de antes.
    std::vector<int> accessibleTilesFromParty() const;
    // MapTile.canDrawTacticalGrid: sin agua, transitable y marcada como accesible.
    bool canDrawTacticalGrid(int x, int y) const;
    // Map.moveNPC: los PNJ de la vista se mueven según su modo (al dar un paso o esperar).
    void moveNPC();
    // Map.getAllVisibleNPCs: enemigos y amigos cercanos, los que pueden dar la alarma y las pruebas de sigilo.
    void getAllVisibleNPCs(bool updateAlertTriggers);
    // Map.revealNearbyNPCs: se ven los PNJ alcanzables (y su alrededor).
    void revealNearbyNPCs();
    void clearNPCLists();
    bool areOpponentsAlert() const;  // Map.areOpponentsAlert: algún enemigo cercano está alerta -> combate
    bool areOpponentsNearBy() const { return !nearByEnemies_.empty(); }
    const std::vector<Party*>& nearByEnemies() const { return nearByEnemies_; }
    const std::vector<Party*>& nearByFriendlies() const { return nearByFriendlies_; }
    bool isPlayerPartyInNeighborhood(int x, int y) const;
    // Un PNJ que va a por el grupo lo ha alcanzado: su casilla pasa a ser la objetivo (MapTileGrid.setTargetTile).
    bool takeContactTarget(int& x, int& y) {
        if (!contactTargetPending_) return false;
        contactTargetPending_ = false;
        x = contactTargetX_;
        y = contactTargetY_;
        return true;
    }
    // Map.isCharacterNearby: un PNJ vivo con ese id entre los cercanos.
    bool isCharacterNearby(const std::string& id) const;
    // MapTileGrid.revealPoint: casillas vistas en un cuadrado de lado 2r+1.
    void revealPoint(int x, int y, int radius);
    // MapTileGrid.testLineOfSight
    bool testLineOfSight(int sourceX, int sourceY, int targetX, int targetY) const;
    // MapTile.getStealthBonus: luz (resta) y hierba alta (suma 3).
    int stealthBonus(int x, int y) const;
    // Personaje que lleva el grupo intenta pasar inadvertido ante un observador (Character.attemptToSneak).
    void attemptToSneak(Character& sneaker, Character& observer);
    // Map.getPixelOffsetForNearbyCharacters: en combate, los personajes se apartan 2 px de lo que no es libre.
    void pixelOffsetForNearbyCharacters(int x, int y, int& dx, int& dy);

    // MapTile.getDescription sin prop: la descripción de la casilla de información.
    std::string tileDescription(int x, int y) const;
    // MapTile.getName: el título de su casilla de información (sin procesar), o "".
    std::string tileName(int x, int y) const { return isValid(x, y) && cell(x, y).nameTile ? cell(x, y).nameTile->title : ""; }
    // Tiempo atmosférico (WeatherEffectsControl de su MapIllustrator): la lluvia dura 'rounds' ticks (solo
    // cuentan mientras se ve el mapa) y la niebla sigue hasta que se quita. El dibujo lo hace MapView.
    void setRain(int rounds);
    void setFog(int rounds);
    void clearFog();
    void clearRain();
    std::string weatherDescription() const;
    Weather& weather(const EffectColors& colors);  // la crea la primera vez
    bool hasWeather() const { return weather_ != nullptr; }
    // Calendario para la luz ambiente (día/noche). Lo pone World.
    void setCalendar(const Calendar* calendar) { calendar_ = calendar; }
    float ambientLightLevel() const;
    // firstTimeEnterTrigger solo se lanza la primera vez (Map.fireEnterTriggers lo vacía).
    bool firstTimeEnterPending() const { return firstTimeEnterPending_; }
    void clearFirstTimeEnter() { firstTimeEnterPending_ = false; }
    bool firstTimeLeavePending() const { return firstTimeLeavePending_; }
    void clearFirstTimeLeave() { firstTimeLeavePending_ = false; }

    // --- Mapa superior (techos del mismo lugar, p. ej. MAP_FirgolAbove) -------------------------
    // Map.getMapAboveForDrawing: el mismo objeto que se usa al subir a ese mapa (lo guarda World).
    void setAbove(Map* above) { above_ = above; }
    Map* above() { return above_; }
    const Map* above() const { return above_; }
    bool drawOverlay() const { return drawOverlay_; }  // false = el grupo está bajo techo
    bool isCoveredByOverlay(int x, int y) const { return above_ && !above_->isVoid(x, y); }

    // --- Combate (MapCombat.cpp: Map / MapTileGrid / NavigationTools) ----------------------------
    // Los grupos del combate en curso (para saber si se dibujan los techos: Map.setDrawOverlay). Nulos fuera de él.
    void setCombatParties(const Party* players, const Party* opponents) {
        combatPlayers_ = players;
        combatOpponents_ = opponents;
    }
    // Map.isTilePassableInCombat: transitable, sin agua y dentro de la vista.
    bool isTilePassableInCombat(int x, int y) const;
    Party* closestEnemy() const;  // Map.getClosestEnemy (de los enemigos cercanos)
    // Map.deployParty: cada personaje del grupo pasa a su propia casilla, en formación, mirando al enemigo.
    void deployParty();
    // MapTileGrid.fetchCharacterJustOutsideCombat: los enemigos que se quedan justo fuera de la vista entran en ella.
    void fetchCharactersJustOutsideCombat();
    // Casillas donde se puede colocar al grupo antes de empezar (Map.setPreCombatPlacementTiles).
    void setPreCombatPlacementTiles(const std::vector<int>& legal);
    void clearPreCombatPlacementTiles() {
        placementTiles_.clear();
        hasPlacementTiles_ = false;
    }
    bool hasPreCombatPlacementTiles() const { return hasPlacementTiles_; }
    bool isPreCombatPlacementTile(int x, int y) const;
    // Map.gatherParty: el grupo vuelve a ser uno, en su casilla (la de antes del combate).
    void gatherParty();
    // MapTileGrid.findCombatPath -> NavigationTools.setPath: A* por las casillas de la vista (si no hay camino,
    // el personaje conserva el que tenía).
    void findCombatPath(Character& c, int targetX, int targetY);
    // NavigationTools.findPath sobre la vista: las casillas del camino sin la de partida (vacío si no hay).
    bool findPathInView(int startX, int startY, int targetX, int targetY, bool returnApproximate, std::vector<std::pair<int, int>>& out);
    // NavigationTools.findPath por todo el mapa (el camino del grupo con el ratón al explorar), sin la casilla de
    // partida. traverseWater: con barco; traverseLand: el destino no es agua (o tiene un barco).
    bool findPath(int startX, int startY, int targetX, int targetY, bool traverseWater, bool traverseLand,
                  std::vector<std::pair<int, int>>& out);
    // MapTileGrid.findPathToMouseTile: el camino del grupo hasta la casilla del ratón (si no hay, hasta la raíz del
    // prop de varias casillas que la ocupa); la casilla queda como examinada.
    bool findPathToMouseTile(Party& party);
    // MapTile.getPropRootTile: la casilla de origen del prop (invitado o propio) de la casilla.
    bool propRootTile(int x, int y, int& rootX, int& rootY) const;
    // Map.isPartyOnEdgeTile
    bool isPartyOnEdgeTile() const { return partyX_ == 0 || partyX_ == width_ - 1 || partyY_ == 0 || partyY_ == height_ - 1; }
    // Map.testMouseExitId: con el ratón en el borde del mapa (posición relativa a la vista), el mapa al que se sale.
    std::string testMouseExitId(float rx, float ry, int viewportX, int viewportY) const;
    // MapTileGrid.examineTile (la casilla a la que va el camino del ratón).
    void setExamineTile(int x, int y) {
        examineX_ = x;
        examineY_ = y;
    }
    int examineX() const { return examineX_; }
    int examineY() const { return examineY_; }
    Character* bestCombatTarget(Character& c, const std::vector<Character*>& opponents);  // getBestCombatTarget
    // MapTileGrid.stepTowardsTarget (con la rareza del original en la distancia inicial).
    std::pair<int, int> stepTowardsTarget(int x1, int y1, int x2, int y2);
    void updateFlanking(Character& c);     // getFlanking
    void updateNearbyAllyCount(Character& c);
    void updateInMelee(Character& c);
    std::vector<int> tilesToFleeTo(Character& c);  // getTilesToFleeTo
    // MapTileGrid.getManhattanNeighbours: arriba, abajo, derecha, izquierda (índices de casilla).
    std::vector<int> manhattanNeighbours(int x, int y) const;
    // Casilla bajo el ratón (MapTileGrid.setMouseTile) y la casilla vecina hacia la que se iría (nextMoveTile).
    void setMouseTile(int x, int y) {
        mouseX_ = x;
        mouseY_ = y;
    }
    void clearMouseTile() { mouseX_ = mouseY_ = -1; }
    bool hasMouseTile() const { return mouseX_ >= 0; }
    int mouseX() const { return mouseX_; }
    int mouseY() const { return mouseY_; }
    void setClosestTileToMouseTile(Character* current);
    bool hasNextMoveTile() const { return nextMoveX_ >= 0; }

    // --- Visión, luz y niebla (Map.updateDrawLogic) ---------------------------------------------
    // Map.setDrawOverlay: ¿se dibujan los techos? (no, si el grupo está bajo uno). Va antes que updateDrawLogic.
    void updateDrawOverlay(int partyX, int partyY);
    // Borra y recalcula la niebla y la luz alrededor del grupo. Llamar al entrar en el mapa y tras cada paso.
    void updateDrawLogic(int partyX, int partyY, int viewportX, int viewportY);
    // Avanza el fundido de luz de una casilla visible (Map.updateTileLightValue). Una vez por tick.
    void updateTileLightValue(int x, int y);
    // MapTile.setLightLevel: sube la luz y, si la casilla ya está iluminada y se ve, su grupo queda visto y un prop
    // oculto puede descubrirse (Percepción del que lleva el grupo contra su spotDC: "I spotted something!").
    void setTileLightLevel(int x, int y, float value);
    // Cuántos props se han descubierto desde la última vez (también en el mapa superior): el juego pone el texto.
    int takeSpottedProps();
    // Map.getLightLevelForTile (tiene en cuenta el techo si se está dibujando).
    float lightLevelForTile(int x, int y) const;
    // MapTileGrid.findFogSubImage: subimagen de borde de niebla según los vecinos vistos (6 = ninguno).
    int findFogSubImage(int x, int y) const;
    // Índices de props que emiten luz cerca del grupo (para dibujar sus halos).
    const std::vector<int>& lightProps() const { return lightProps_; }
    // MapTile.mapObject: objetos temporales de una casilla (de momento, MapObjectFire: un fogonazo con su luz).
    struct TileObject {
        int x = 0, y = 0;
        VisualEffects effects;
    };
    void setTileFire(int x, int y, const EffectColors& colors);
    std::vector<std::unique_ptr<TileObject>>& tileObjects() { return tileObjects_; }
    void applyEffectLight(int tileX, int tileY, int distance, float strength);  // Map.applyEffectLight

private:
    void clearFogAndLight(int x, int y, int viewportX, int viewportY);
    void updateViewshed(int x, int y);
    void viewshedFromPoint(int x, int y, float distance);
    // MapTile.setSpotted: la casilla se ve; si hay un PNJ a oscuras, prueba de Percepción para descubrirlo.
    void setTileSpotted(int x, int y);
    void moveNPCPatrolEW(Party& party, int x, int y);
    void moveNPCPatrolNS(Party& party, int x, int y);
    void moveNPCTowardsFacing(Party& party, int x, int y);
    void moveTowardsPC(Party& party, int x, int y);
    void moveRandom(Party& party, int x, int y);
    void moveParty(Party& party, int fromX, int fromY, int toX, int toY);
    bool hasLineOfSightToParty(const Party& observer) const;
    void updateLightmap(float baseLightLevel, int x, int y);
    void applyLight(int sourceX, int sourceY, int radius, float strength);
    void lightmapSecondPass(int x, int y);
    float neighbourLightValue(int x, int y) const;
    std::vector<int> connectedIndoorTiles(int x, int y, int viewportX, int viewportY) const;
    int lightRadiusAt(int x, int y) const;
    float lightStrengthAt(int x, int y) const;
    const Map* topmostNonVoidMap(int x, int y) const;

    std::string id_;
    const MapMeta* meta_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    std::vector<MapCell> cells_;  // índice y*width + x, y hacia arriba
    std::vector<TileState> states_;
    void setGuestProps();
    std::deque<MapProp> props_;
    MapProp makeProp(const PropData* data, int x, int y, Assets& assets) const;
public:
    // Prop.setDynamicAnimation: si la animación existe, la pone (y lee los fotogramas que usará, también los de
    // las que la siguen). Devuelve false si no existe.
    static bool setPropDynamicAnimation(MapProp& prop, const std::string& animationId, const GameData& data, Assets& assets);

private:
    void setGuestsOf(int index);
    std::vector<int> lightProps_;
    Map* above_ = nullptr;  // no es dueño: lo guarda World
    bool drawOverlay_ = true;
    int partyX_ = 0, partyY_ = 0;
    bool firstTimeEnterPending_ = true;
    bool firstTimeLeavePending_ = true;
    int rain_ = 0, fog_ = 0;  // (lo pedido antes de crear el Weather; luego manda el Weather)
    std::unique_ptr<Weather> weather_;
    const Calendar* calendar_ = nullptr;
    std::vector<ItemLoadout> itemLoadouts_;
    std::vector<CharacterSpawn> characterSpawns_;
    std::vector<std::unique_ptr<TileObject>> tileObjects_;
    std::vector<Party*> parties_, deadParties_;          // por casilla (no es dueño del grupo del jugador)
    std::vector<std::unique_ptr<Party>> ownedParties_;   // los grupos que crea addCharacter
    std::vector<Party*> nearByEnemies_, nearByFriendlies_, potentiallyAlertEnemies_;
    Party* playerParty_ = nullptr;
    Random* random_ = nullptr;
    int viewportX_ = 0, viewportY_ = 0;
    int contactTargetX_ = 0, contactTargetY_ = 0;
    bool contactTargetPending_ = false;
    ItemFactory* items_ = nullptr;
    std::unordered_map<int, std::unique_ptr<Inventory>> inventories_;  // por índice de casilla
    std::unordered_map<int, const VehicleDef*> vehicles_;              // barcos atracados, por índice de casilla
    // Combate
    const Party* combatPlayers_ = nullptr;
    const Party* combatOpponents_ = nullptr;
    std::vector<int> placementTiles_;
    bool hasPlacementTiles_ = false;
    int mouseX_ = -1, mouseY_ = -1, nextMoveX_ = -1, nextMoveY_ = -1;
    int examineX_ = -1, examineY_ = -1;
    int spottedProps_ = 0;
    mutable std::vector<int> combatAccessible_;           // cachedAccessibleTiles
    mutable std::vector<uint8_t> combatAccessibleFlags_;  // MapTile.combatAccessible
};

}  // namespace skald
