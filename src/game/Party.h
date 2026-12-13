#pragma once

#include <memory>
#include <string>
#include <vector>

#include "game/Character.h"
#include "game/TextTools.h"

namespace skald {

// Party del original: una lista de personajes que ocupa una casilla. El grupo del jugador es una; cada PNJ del
// mapa va en otra (MapTile.addCharacter), y en combate cada personaje del grupo pasa a tener la suya.
// No es dueño de sus personajes: todos están en el registro del juego (GameData.characterList).
// La posición y la física son de los personajes (SkaldPhysicalObjectList): la del grupo es la del actual.
class Party {
public:
    static constexpr int kMaxMembers = 6;  // maxSizeForPlayerParty

    std::vector<Character*> members;
    const VehicleDef* vehicle = nullptr;  // Party.vehicle: el barco en el que va (canTraverseWater)
    std::unique_ptr<Inventory> inventory;  // el de todos (Party.mergeInventory); solo el grupo del jugador
    int currentIndex = 0;                  // personaje que lleva el grupo (el que se dibuja y actúa)

    bool isEmpty() const { return members.empty(); }
    Character* current() { return members.empty() ? nullptr : members[static_cast<size_t>(currentIndex)]; }
    const Character* current() const { return members.empty() ? nullptr : members[static_cast<size_t>(currentIndex)]; }
    Character* mainCharacter() {
        for (Character* m : members) {
            if (m->isMainCharacter()) return m;
        }
        return nullptr;
    }
    bool contains(const std::string& id) const {
        for (const Character* m : members) {
            if (m->id() == id) return true;
        }
        return false;
    }
    bool canFitMoreMembers() const { return static_cast<int>(members.size()) < kMaxMembers; }

    // SkaldWorldObjectList.add: el personaje pasa a la casilla del grupo.
    void add(Character* c) {
        if (!c) return;
        c->setTilePosition(tileX(), tileY(), mapId());
        members.push_back(c);
    }
    void addAndSetAsMainParty(Character* c) {
        if (!c) return;
        c->setMainParty(this);
        add(c);
    }
    void addAndSetAsTileParty(Character* c) {
        if (!c) return;
        c->setTileParty(this);
        add(c);
    }
    void addWithoutSettingPosition(Character* c) { members.push_back(c); }

    // Party.getCarringCapacity: 30 + lo que puede llevar cada uno.
    int carryingCapacity() const {
        int total = 30;
        for (const Character* m : members) total += m->carryingCapacity();
        return total;
    }
    bool isEncumbered() const { return inventory && inventory->weight() > static_cast<float>(carryingCapacity()); }
    // Party.printWeight: "Weight: 12.5/80 lb" (en rojo y con "(Encum.)" si se lleva demasiado).
    std::string printWeight() const;

    // Party.mergeInventory: un inventario nuevo con lo de todos; cada uno pasa a usarlo.
    void mergeInventory(ItemFactory& factory) {
        std::unique_ptr<Inventory> merged = factory.makeInventory();
        for (Character* m : members) {
            if (m->inventory()) merged->transferInventory(*m->inventory());
            m->setInventory(merged.get());
        }
        inventory = std::move(merged);
    }

    // --- Estado común (lo del personaje actual, o de alguno) ---
    bool isPC() const {
        for (const Character* m : members) {
            if (m->isPC()) return true;
        }
        return false;
    }
    bool isHostile() const { return !members.empty() && current()->isHostile(); }
    bool isAlert() const { return !members.empty() && current()->isAlert(); }
    bool isPartyDead() const {
        if (members.empty()) return false;
        for (const Character* m : members) {
            if (!m->isDead()) return false;
        }
        return true;
    }
    // Party.isSpotted: si alguno se ha visto, se ven todos.
    bool isSpotted() {
        for (Character* m : members) {
            if (m->isSpotted()) {
                setSpotted();
                return true;
            }
        }
        return false;
    }
    void setSpotted() {
        for (Character* m : members) m->setSpotted();
    }
    void setGradualAlert() {
        for (Character* m : members) m->setGradualAlert();
    }
    void setAlert() {
        // (si es hostil y aún no estaba alerta, el original lo hace "sudar": efecto visual pendiente)
        for (Character* m : members) m->setAlert();
    }
    void setHostile(bool state) {
        for (Character* m : members) m->setHostile(state);
    }
    void levelScale() {
        for (Character* m : members) m->levelScale();
    }
    void fireApproachTrigger() {
        for (Character* m : members) m->fireApproachTrigger();
    }
    void updateMoveMode() {
        for (Character* m : members) m->updateMoveMode();
    }
    Character::MoveMode moveMode() const { return members.empty() ? Character::MoveMode::None : current()->moveMode(); }
    void setMoveMode(Character::MoveMode mode) {
        for (Character* m : members) m->setMoveMode(mode);
    }
    bool shouldTurnToFacePC() const { return !members.empty() && current()->shouldTurnToFacePC(); }
    bool isInteractable() const { return !members.empty() && current()->isInteractable(); }
    bool hasTalkTrigger() const { return !members.empty() && current()->hasTalkTrigger(); }
    void processTalkTrigger() {
        if (!members.empty()) current()->processTalkTrigger();
    }
    // Party.processContactTrigger: se ve al tocarlo.
    void processContactTrigger() {
        if (members.empty()) return;
        setSpotted();
        current()->processContactTrigger();
    }
    bool willTrade() const { return !members.empty() && current()->willTrade(); }
    bool canBeAttacked() const { return !members.empty() && current()->canAttack(); }
    std::string name() const { return members.empty() ? std::string("Party") : current()->name(); }
    void clearBeingObserved() {
        for (Character* m : members) m->clearBeingObserved();
    }
    void setBeingObserved() {
        for (Character* m : members) m->setBeingObserved();
    }
    // Party.getTileWidthAndHeight: el tamaño del personaje actual (los grandes ocupan 2x2).
    int tileWidth() const { return members.empty() ? 1 : current()->tileWidth(); }
    int tileHeight() const { return members.empty() ? 1 : current()->tileHeight(); }

    // --- Conversación (Party.mountInteractParty): el PNJ con el que se está hablando ---
    void mountInteractParty(Party* p) { interactParty_ = p; }
    bool isInteractPartyMounted() const { return interactParty_ != nullptr; }
    Party* interactParty() const { return interactParty_; }
    void clearInteractParty() { interactParty_ = nullptr; }

    // --- Posición (SkaldWorldObjectList / SkaldPhysicalObjectList) ---
    enum Facing { North = 0, East = 1, South = 2, West = 3 };  // valores de Party.setFacing

    int tileX() const { return members.empty() ? tileX_ : current()->tileX(); }
    int tileY() const { return members.empty() ? tileY_ : current()->tileY(); }
    const std::string& mapId() const { return members.empty() ? mapId_ : current()->mapId(); }
    void setTilePosition(int x, int y, const std::string& mapId) {
        tileX_ = x;
        tileY_ = y;
        mapId_ = mapId;
        for (Character* m : members) m->setTilePosition(x, y, mapId);
    }
    void clearTilePosition() {
        for (Character* m : members) m->clearTilePosition();
    }
    // Pone a todos en (x, y) del mapa en el que están y salta allí.
    void placeAt(int x, int y) {
        setTilePosition(x, y, mapId());
        snapToGrid();
    }
    int pixelX() const { return members.empty() ? 0 : current()->pixelX(); }
    int pixelY() const { return members.empty() ? 0 : current()->pixelY(); }
    void snapToGrid() {
        for (Character* m : members) m->snapToGrid();
    }
    void updatePhysics() {
        for (Character* m : members) m->updatePhysics();
    }
    // Party.getBounceOffset: en barco no rebota.
    int bounceOffset() const { return members.empty() || vehicle ? 0 : current()->bounceOffset(); }
    bool movementComplete() const { return members.empty() || current()->basePhysicMovementComplete(); }
    // Party.setNavigationCourse / navigationCourseHasNodes / popNavigationNode / clearNavigationCourse: el original
    // da a todos el mismo NavigationCourse; aquí cada uno lleva su copia y se mantienen iguales.
    void setNavigationCourse(const std::vector<std::pair<int, int>>& course) {
        for (Character* m : members) m->navigationCourse() = course;
    }
    bool navigationCourseHasNodes() const { return !members.empty() && current()->navigationCourseHasNodes(); }
    std::pair<int, int> popNavigationNode() {
        if (members.empty()) return {0, 0};
        const std::pair<int, int> node = current()->popNavigationNode();
        for (Character* m : members) {
            if (m != current()) m->navigationCourse() = current()->navigationCourse();
        }
        return node;
    }
    void clearNavigationCourse() {
        for (Character* m : members) m->clearNavigationCourse();
    }
    int facing() const { return members.empty() ? 0 : current()->facing(); }
    bool facesRight() const { return members.empty() || current()->facesRight(); }
    void setFacing(int facing) {
        for (Character* m : members) m->setFacing(facing);
    }
    // Party.turnToPoint: mira a la derecha o a la izquierda según la columna.
    void turnToPoint(int x) { setFacing(tileX() <= x ? 1 : 3); }
    // Party.facePoint
    void facePoint(int x, int y) {
        const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        setFacing((tileX() - ax < tileY() - ay) ? (x > 0 ? 1 : 3) : (y <= 0 ? 2 : 0));
    }
    void setTargetHeight(int height) {
        for (Character* m : members) m->setTargetHeight(height);
    }
    void setConcealmentOffset(int offset) {
        for (Character* m : members) m->setConcealmentOffset(offset);
    }
    void setWading(bool wading) {
        for (Character* m : members) m->setWading(wading);
    }

private:
    Party* interactParty_ = nullptr;
    int tileX_ = 0, tileY_ = 0;  // la de la lista si está vacía
    std::string mapId_;
};

inline std::string Party::printWeight() const {
    std::string s = std::string(tags::kGrayLight) + "Weight: " + tags::kClose;
    const std::string amount = text::fixed(inventory ? inventory->weight() : 0.0f, 1) + "/" + std::to_string(carryingCapacity());
    if (isEncumbered()) return s + tags::kRedLight + amount + " lb" + tags::kClose + " (Encum.)";
    return s + amount + " lb";
}

}  // namespace skald
