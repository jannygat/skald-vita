#pragma once

#include <string>
#include <vector>

namespace skald {

struct MapProp;
class Character;

// Objeto que lanza un script (el "caller" del original): si el juego no tiene el método, se busca en él.
// Por ahora solo props; las escenas y los personajes llegarán con sus sistemas.
struct ScriptCaller {
    MapProp* prop = nullptr;
    Character* character = nullptr;  // p. ej. el script de una habilidad al añadirla
};

// Lo que el intérprete necesita del juego (DataControl en el original, que se llama por reflexión).
class ScriptHost {
public:
    virtual ~ScriptHost() = default;
    // Ejecuta el método 'name'. 'hasArgs' = false si el script no tenía '|' (el original pasa null).
    // Devuelve false si el método no existe (ni en el juego ni en el caller); 'result' es su valor como texto
    // ("True"/"False" para los booleanos, como ToString() de C#).
    virtual bool callScriptMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs,
                                  ScriptCaller* caller, std::string& result) = 0;
    // DataControl.getVariable: "$NOMBRE" en los textos.
    virtual std::string scriptVariable(const std::string& name) = 0;
};

// TextParser + LogicParser del original: "{metodo|a;b}" llama a métodos del juego, "#IF(…)#THEN(…)#ELSE(…)#END"
// elige un texto, "$VAR" se sustituye por una variable. Se conservan sus rarezas (por ejemplo, quita los
// paréntesis de los textos y solo permite un #IF sin anidar por tramo).
namespace script {

std::string processString(ScriptHost& host, const std::string& input, ScriptCaller* caller = nullptr);
// Partes sueltas (las usan otras piezas del original).
std::string parseVariables(ScriptHost& host, const std::string& input);
std::string resolveCurlyBraces(ScriptHost& host, const std::string& input, ScriptCaller* caller);
bool isTrue(const std::string& term);

}  // namespace script
}  // namespace skald
