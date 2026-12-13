#include "game/Scene.h"

namespace skald {

namespace {
std::string upper(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    }
    return s;
}
}  // namespace

std::string SceneNode::Exit::optionText() const {
    std::string text;
    if (isBranching()) {
        text = upper(attributeTitle) + " ";
        if (randomRoll) text += "vs " + std::to_string(difficulty);
        else text += std::to_string(difficulty - 7) + "+";
        text += ": ";
    }
    return text + option;
}

Scene::Scene(SceneNode first) {
    setNode(std::move(first));
    setMainCharacter_ = node_.setMainCharacter;
    noImage_ = node_.noImage;
}

void Scene::setNode(SceneNode node) {
    node_ = std::move(node);
    if (!node_.imagePath.empty()) imagePath_ = node_.imagePath;
    if (!clearImage_) clearImage_ = node_.clearImage;
    if (!setMainCharacter_) setMainCharacter_ = node_.setMainCharacter;
}

}  // namespace skald
