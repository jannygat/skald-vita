#include "game/OverlandState.h"

#include "game/Game.h"
#include "game/Settings.h"

namespace skald {

bool OverlandState::isReady() const {
    // OverlandState.isStateReady: mapa listo (sin desplazamiento y con la cortina abierta), grupo quieto y
    // reloj a cero.
    return game_.mapView().isMapReady() && game_.party().movementComplete() && clock_ == 0;
    // (basePhysicMovementComplete del personaje actual)
}

void OverlandState::setMouseInput() {
    // OverlandState.setMouseInput: la casilla bajo el puntero; clic derecho = su descripción; clic izquierdo = ir
    // hasta ella (A* por todo el mapa) o, si ya se va hacia algún sitio, pararse.
    Game& g = game_;
    if (g.overlandSpellGrid_) return;  // areAnyAbilitySelectorsActive (la rejilla atiende sus clics)
    g.setCombatMouse();  // UIMap.getRelativeMousePosition + Map.setMouseTile
    // (Añadido nuestro) Solo cuentan las pulsaciones en la ventana del mapa: el mapa del original recibe el ratón en
    // toda su altura, también bajo la fila de botones, y pulsar uno de ellos fijaba además un camino.
    const PointerState& p = g.pointer_;
    const bool onMap = p.visible && p.x >= 9 && p.x <= 379 && p.y >= 9 && p.y <= 261 && !g.gui_.pointerOverOverlandControls();
    if (!onMap) return;
    const bool overTooltip = g.tooltip_.mouseOver();
    if (p.pressed[1] && !overTooltip) {
        g.mouseTileDescriptionToolTip();
        g.party_.clearNavigationCourse();
    }
    if (p.pressed[0] && !overTooltip) {
        if (g.party_.navigationCourseHasNodes()) {
            g.party_.clearNavigationCourse();
            edgeExit_.clear();
        } else {
            g.map_->findPathToMouseTile(g.party_);
            edgeExit_ = g.map_->testMouseExitId(g.mouseRelX_, g.mouseRelY_, g.mapView_.viewportX(), g.mapView_.viewportY());
        }
    }
}

void OverlandState::move(int dx, int dy) {
    // clearTooltipsAndSelectorGrids; con un camino en marcha, la tecla solo lo para.
    game_.tooltip_.clear();
    game_.clearOverlandSpellGrid();
    game_.gui_.markDirty();
    if (game_.party_.navigationCourseHasNodes()) game_.party_.clearNavigationCourse();
    else game_.moveOverland(dx, dy);
    clock_ = kStepTicks;
}

void OverlandState::resolveAutoMove() {
    Party& party = game_.party_;
    if (!party.navigationCourseHasNodes()) return;
    const std::pair<int, int> node = party.popNavigationNode();
    game_.moveOverland(node.first - party.tileX(), node.second - party.tileY(), false);
    clock_ = kStepTicks;
    // Si aparecen enemigos que no se veían, se para.
    if (game_.map_ && game_.map_->areOpponentsNearBy() && !spottedOpponents_) party.clearNavigationCourse();
}

void OverlandState::update(const InputState& input) {
    if (clock_ > 0) --clock_;
    // Mientras el líder hace una animación (p. ej. de un script), no se hace nada más.
    if (Character* pc = game_.currentPC(); pc && pc->hasDynamicAnimation()) return;
    setMouseInput();
    // Un enemigo cercano está alerta: combate.
    if (game_.shouldILaunchCombatPublic()) {
        game_.launchCombat();
        return;
    }
    spottedOpponents_ = game_.map_ && game_.map_->areOpponentsNearBy();
    // El botón de acción se atiende antes de mirar si el estado está listo, como en el original.
    if (input.isPressed(Action::Confirm)) game_.verbTrigger();
    if (!isReady()) return;
    if (!edgeExit_.empty() && game_.map_->isPartyOnEdgeTile()) {  // mountMapEdgePrompt
        const std::string exit = edgeExit_;
        edgeExit_.clear();
        game_.mountMap(exit);
        return;
    }
    // SkaldIO.anyKeyDown: con alguna tecla pulsada no se sigue el camino. Mismo orden de prioridad que el
    // original: arriba, izquierda, abajo, derecha. +Y es arriba.
    bool anyHeld = false;
    for (int a = 0; a < static_cast<int>(Action::Count); ++a) anyHeld = anyHeld || input.held[a];
    if (!anyHeld) {
        resolveAutoMove();
        return;
    }
    if (input.isHeld(Action::Up)) move(0, 1);
    else if (input.isHeld(Action::Left)) move(-1, 0);
    else if (input.isHeld(Action::Down)) move(0, -1);
    else if (input.isHeld(Action::Right)) move(1, 0);
}

}  // namespace skald
