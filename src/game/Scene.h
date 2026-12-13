#pragma once

#include <string>
#include <vector>

namespace skald {

// Nodo de escena ya preparado (SceneNode del original): su script de inicio ya se ha ejecutado y sus textos
// se han procesado una vez. Las salidas cuya condición ("key") no se cumple no aparecen.
struct SceneNode {
    struct Exit {
        std::string option;
        std::string target;           // nodo de destino o script (p. ej. "{clearScene}")
        std::string alternateTarget;  // destino si falla la prueba de atributo
        std::string exitTrigger;      // script al elegirla
        std::string attributeTitle;   // atributo de la prueba ("" si no hay)
        std::string attributeId;
        bool hasAttribute = false;
        int difficulty = 0;
        bool randomRoll = false;

        // Exit.isExitBranching: con prueba de atributo (dos destinos posibles).
        bool isBranching() const { return !target.empty() && !alternateTarget.empty() && hasAttribute; }
        // Exit.getOption: "ATRIBUTO vs N: texto" o "ATRIBUTO N+: texto" si hay prueba.
        std::string optionText() const;
    };

    std::string id = "simpleScene";
    std::string name;
    std::string description;  // ya procesada una vez (se vuelve a procesar al mostrarla, como el original)
    std::string imagePath;
    bool noImage = false;
    bool clearImage = false;
    bool setMainCharacter = false;
    bool clearIfDead = false;
    std::vector<Exit> exits;
};

// Scene del original: la escena montada, que va cambiando de nodo. Recuerda la última imagen y si hay que
// quitarla.
class Scene {
public:
    explicit Scene(SceneNode first);
    void setNode(SceneNode node);
    const SceneNode& node() const { return node_; }
    const std::string& imagePath() const { return imagePath_; }
    void toggleNoImage() {
        noImage_ = true;
        clearImage_ = true;
    }
    bool shouldImageBeCleared() const { return clearImage_; }
    bool showImage() const { return !noImage_; }
    bool setMainCharacter() const { return setMainCharacter_; }

private:
    SceneNode node_;
    std::string imagePath_;
    bool noImage_ = false;
    bool clearImage_ = false;
    bool setMainCharacter_ = false;
};

}  // namespace skald
