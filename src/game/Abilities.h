#pragma once

#include <string>

#include "core/Assets.h"
#include "core/Image.h"
#include "game/GameData.h"
#include "game/Items.h"

namespace skald {

class Character;

// Lo que el original calcula en las clases Ability* (AbilityPassive, AbilityActive, AbilityUseable,
// AbilitySpell, AbilityCombatManeuver, AbilityTriggered) y en Effect.EffectDescription, a partir de los datos.
namespace abilities {

// BaseCharacterComponent.getName: el título o, si no tiene, el id.
std::string name(const AbilityDef& ability);
// BaseCharacterComponent.getGridIcon: su imagen (images/guiicons/abilityicons/…) o "Ability1" con las
// iniciales del nombre en los colores de su tipo (o de su escuela, los hechizos).
Image gridIcon(Assets& assets, const GameData& data, const AbilityDef& ability);
// getFullDescription: "[Tipo]", coste, tiempo, objetivos y área, y la descripción o los efectos.
std::string fullDescription(const GameData& data, const AbilityDef& ability);
// BaseCharacterComponent.getFullDescriptionAndHeader: "<Header>NOMBRE</Header>\n" + lo anterior.
std::string fullDescriptionAndHeader(const GameData& data, const AbilityDef& ability);
// AbilityActive.canUserUseAbility (y AbilitySpell: el nivel de la escuela): si el personaje puede usarla
// ahora (armas, coste…; los estados y el combate llegarán con sus fases). Las pasivas siempre.
ActionResult canUse(const GameData& data, const Character& user, const AbilityDef& ability);
// Effect.EffectDescription.printDescription: lo que hacen los efectos de la lista, juntos.
std::string printEffects(const GameData& data, const std::vector<std::string>& effectIds);
// AbilitySpell.getCascadeDC: 10 + nivel x 2 + su modificador.
int cascadeDC(const AbilityDef& spell);

}  // namespace abilities

}  // namespace skald
