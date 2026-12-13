#pragma once

#include "game/Map.h"

namespace skald {

class Game;

// Comportamiento de los props al interactuar con ellos. En el original es una jerarquía de clases
// (Prop → PropActivatable → PropLockable → PropDoor / PropWarp / PropCont, más PropPickup, PropLightSource…);
// aquí el tipo es el nombre de su lista en los datos (PropData::type) y cada función reparte según él.
namespace props {

// Prop.isInteractive: en la práctica vale isPlayerInteractive (los activables usan su campo playerInteractive).
bool isInteractive(const MapProp& prop);
// Nombre para "You see: …" (getName).
const std::string& name(const MapProp& prop);
// Prop.shouldBeHighlighted (PropDoor: solo cerrada): visible, con modelo y "highlight" en sus datos.
bool shouldBeHighlighted(const MapProp& prop);
// Prop.interactWithProp con las versiones de cada tipo (abrir una puerta, subir unas escaleras…).
void interact(Game& game, MapProp& prop);
void activate(Game& game, MapProp& prop);
void deactivate(Game& game, MapProp& prop);
void toggle(Game& game, MapProp& prop);
// PropLockable.unlock: quita la cerradura ("Unlocked").
void unlock(Game& game, MapProp& prop);

}  // namespace props
}  // namespace skald
