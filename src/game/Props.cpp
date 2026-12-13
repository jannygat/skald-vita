#include "game/Props.h"

#include "game/Audio.h"

#include "core/Log.h"
#include "game/Game.h"

namespace skald {
namespace props {

namespace {

bool isType(const MapProp& p, const char* type) { return p.data->type == type; }

// Prop.setModelPath. Un modelo vacío no se dibuja (Prop.shouldNotBeDrawn, si tampoco tiene animación).
void setModel(Game& game, MapProp& p, const std::string& model) {
    p.modelPath = model;
    p.image = model.empty() ? nullptr : game.assets().image("images/props/" + model);
}

// Prop.processVerbTrigger: el script general y el del estado actual (solo los activables tienen scripts de verbo).
void processVerbTrigger(Game& game, MapProp& p) {
    if (!p.data->activatable) return;
    game.processScript(p.data->verbTrigger, &p);
    game.processScript(p.active ? p.data->activeVerbTrigger : p.data->deactivatedVerbTrigger, &p);
}

bool canActivate(const MapProp& p) {  // Prop.canActivate / PropActivatable.canActivate
    if (!p.data->activatable) return true;
    return !p.active && p.data->canActivate;
}

bool canDeactivate(const MapProp& p) {
    if (!p.data->activatable) return true;
    return p.active && p.data->canDeactivate;
}

// Prop.activate / Prop.deactivate (la base: cambia el estado y lanza el script de activación).
void baseActivate(Game& game, MapProp& p) {
    if (p.active || !canActivate(p)) return;
    p.active = true;
    if (p.data->activatable) game.processScript(p.data->activationTrigger, &p);
}

void baseDeactivate(Game& game, MapProp& p) {
    if (!p.active || !canDeactivate(p)) return;
    p.active = false;
    if (p.data->activatable) game.processScript(p.data->deactivationTrigger, &p);
}

// PropActivatable.activate / deactivate: sonido e imagen.
void activatableActivate(Game& game, MapProp& p) {
    if (!canActivate(p)) return;
    audio::playSound(p.data->activateSound);
    if (!p.data->modelPath.empty()) setModel(game, p, p.data->modelPath);  // setActivateImage
    baseActivate(game, p);
}

void activatableDeactivate(Game& game, MapProp& p) {
    if (!canDeactivate(p)) return;
    audio::playSound(p.data->deactivateSound);
    if (!p.data->deactivatedImage.empty()) setModel(game, p, p.data->deactivatedImage);  // setDeactivateImage
    baseDeactivate(game, p);
}

// PropLockable.tryLock: true si algo impide abrir (una trampa, o una cerradura sin llave).
bool tryLock(Game& game, MapProp& p) {
    // makeFactionHostile: abrir algo ajeno enfada a su facción si alguno de ella, alerta y cerca, lo ve.
    if (p.data->illegal && !p.data->faction.empty()) game.makeFactionHostileIfSpotted(p.data->faction);
    if (!p.trap.empty()) {
        game.addVocalBark("A trap!");
        game.triggerTrap(p);  // 5 de daño al que lleva el grupo y temblor de pantalla
        return true;
    }
    if (!p.locked) return false;
    if (!p.data->key.empty() && game.hasItem(p.data->key)) {  // testKey
        unlock(game, p);
        return false;
    }
    if (p.data->forceable || p.data->pickable) {  // launchLockDialogue -> PopUpControl.addPopUpLock
        game.addPopUpLock(p);
        return true;
    }
    game.addVocalBark("Locked!");
    return true;
}

// PropActivatable.interactWithProp: scripts y, si autoToggle, alternar.
void activatableInteract(Game& game, MapProp& p) {
    if (p.hidden) return;
    processVerbTrigger(game, p);
    if (p.data->autoToggle) toggle(game, p);
}

// PropLockable.interactWithProp: scripts y, si autoToggle, desactivar (abrir); nunca vuelve a cerrar.
void lockableInteract(Game& game, MapProp& p) {
    if (p.hidden) return;
    processVerbTrigger(game, p);
    if (p.data->autoToggle) deactivate(game, p);
}

}  // namespace

void unlock(Game& game, MapProp& p) {
    p.locked = false;
    game.addVocalBark("Unlocked");
    audio::playUnlockSound();
}

bool isInteractive(const MapProp& p) { return p.data->activatable ? p.data->playerInteractive : true; }

const std::string& name(const MapProp& p) { return p.data->title; }

bool shouldBeHighlighted(const MapProp& p) {
    if (p.hidden || p.data->modelPath.empty()) return false;
    if (isType(p, "doors") && !p.active) return false;  // PropDoor: abierta, no
    return p.data->highlight;
}

void activate(Game& game, MapProp& p) {
    if (isType(p, "doors")) {  // PropDoor.activate: cerrar
        if (!canActivate(p)) return;
        p.impassable = true;
        p.noVisibility = true;
    }
    if (p.data->activatable) activatableActivate(game, p);
    else baseActivate(game, p);
}

void deactivate(Game& game, MapProp& p) {
    if (isType(p, "doors")) {  // PropDoor.deactivate: abrir si no hay trampa ni cerradura
        if (!canDeactivate(p) || tryLock(game, p)) return;
        p.impassable = false;
        p.noVisibility = false;
    } else if (isType(p, "containers")) {  // PropCont.deactivate
        if (tryLock(game, p)) return;
    } else if (isType(p, "pickups")) {  // PropPickup.deactivate: se recoge y desaparece
        game.pickUp(p);
        return;
    }
    if (p.data->activatable) activatableDeactivate(game, p);
    else baseDeactivate(game, p);
}

void toggle(Game& game, MapProp& p) {
    if (p.active) deactivate(game, p);
    else activate(game, p);
}

void interact(Game& game, MapProp& p) {
    if (isType(p, "warps")) {  // PropWarp.interactWithProp
        if (p.hidden) return;
        if (p.data->ascend) game.ascend();
        else if (p.data->descend) game.descend();
        else if (p.data->toOverland) game.mountMap(game.map().meta() ? game.map().meta()->containerMapId : "");
        lockableInteract(game, p);  // el prop sigue existiendo: los mapas se conservan al cambiar
    } else if (isType(p, "doors") || isType(p, "containers")) {
        lockableInteract(game, p);
    } else if (isType(p, "pickups")) {  // PropPickup.interactWithProp
        if (p.hidden) return;
        deactivate(game, p);
        processVerbTrigger(game, p);
    } else if (isType(p, "inspectables")) {  // PropInspectable.interactWithProp
        if (p.hidden) return;
        deactivate(game, p);
        if (!p.data->description.empty()) game.mountSimpleScene(p.data->title, p.data->description);
        processVerbTrigger(game, p);
    } else if (isType(p, "beds")) {  // PropBed.interactWithProp
        if (p.hidden) return;
        game.makeCampWithBed();
        processVerbTrigger(game, p);
    } else if (isType(p, "workBenches")) {  // PropWorkBench.interactWithProp
        game.mountWorkBench(p);
        activate(game, p);
        activatableInteract(game, p);
    } else if (isType(p, "testProps")) {  // PropTest.interactWithProp
        if (p.data->testRandom) game.addPropTestPopUp(p);
        activatableInteract(game, p);
    } else if (p.data->activatable) {  // fuentes de luz, objetos interactivos, trampas
        activatableInteract(game, p);
    } else if (!p.hidden) {  // Prop.interactWithProp (decorados, disparadores…): sin scripts de verbo
        processVerbTrigger(game, p);
    }
}

}  // namespace props
}  // namespace skald
