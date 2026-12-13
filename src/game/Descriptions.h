#pragma once

#include <string>

#include "game/GameData.h"

namespace skald {

// Textos de descripción que el original genera a partir de los datos (getDescription de cada clase).
namespace describe {

// GameData.getAttributeName / getAttributeSuffix: el título (o el id si no tiene) y el sufijo ("%").
std::string attributeName(const GameData& data, const std::string& id);
std::string attributeSuffix(const GameData& data, const std::string& id);
// GameData.getFeatName
std::string featName(const GameData& data, const std::string& id);

// Ability.getDescription: el texto de los datos; las pasivas, además, lo que suben y bajan.
std::string ability(const GameData& data, const AbilityDef& ability);
// BaseCharacterComponent.printComponentType: "Passive Ability", "Maneuver"…
const char* abilityType(const AbilityDef& ability);

// CharacterFeature.getDescription para razas; CharacterBackground (con sus habilidades) y CharacterClass
// (arquetipo, atributo principal, puntos, vida y magia por nivel, armas y armaduras permitidas).
std::string race(const FeatureDef& race);
std::string background(const GameData& data, const FeatureDef& background);
std::string characterClass(const GameData& data, const FeatureDef& characterClass);
// Condition.getFullDescription: "[Positive/Negative Condition]", etiquetas, atributos, duración y el texto (este
// solo si hay algo antes: rareza conservada).
std::string condition(const GameData& data, const ConditionDef& condition);

}  // namespace describe

}  // namespace skald
