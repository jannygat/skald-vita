#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/Image.h"
#include "game/Character.h"
#include "game/SheetScreen.h"

namespace skald {

// UIFeatTree: un árbol por cada dote raíz de la clase (las hijas, una fila más abajo y una columna más a la
// derecha por hermana, unidas con flechas), y debajo los puntos que quedan por repartir.
//  - Clic en una dote = elegirla; clic en la ya elegida = ponerle un rango (gasta un punto) o, si no se puede,
//    una ventana que explica por qué; clic derecho en la elegida = quitarle un rango sin confirmar.
//  - Mando: la cruceta arriba/abajo recorre la columna actual del árbol actual; izquierda/derecha cambia de
//    columna y, al acabarse, de árbol.
class FeatTreeView : public ui::UICanvasVertical {
public:
    using Feat = Character::Feat;
    FeatTreeView(Assets& assets, const GameData& data);

    // setData: rehace los árboles con las dotes del personaje (y olvida la elegida).
    void setData(Character& character);
    // update: el ratón sobre las dotes y lo que hacen los clics. 'popup' abre una ventana con un aviso.
    void update(Character& character, const std::function<void(const std::string&)>& popup);
    const Feat* currentFeat() const { return current_; }
    void setPointsText(const std::string& text);
    void collectScrollable(std::vector<ui::UIElement*>& out) const;  // la columna actual del árbol actual
    void controllerSideways(int direction);
    // Las imágenes de las dotes cambian (rangos, candados) sin cambiar de dirección: esto sube cuando cambian.
    uint64_t imagesVersion() const { return imagesVersion_; }

private:
    class Node;
    class Arrow;
    class Tree;
    const Image* featIcon(const Feat& feat);

    Assets& assets_;
    const GameData& data_;
    ui::UICanvasHorizontal* collection_ = nullptr;  // FeatTreeCollection
    ui::UITextBlock* points_ = nullptr;
    std::vector<Tree*> trees_;
    std::vector<Node*> nodes_;
    int controllerTree_ = 0;
    const Feat* current_ = nullptr;
    const Feat* pressedLeft_ = nullptr;
    const Feat* pressedRight_ = nullptr;
    std::vector<std::pair<const FeatDef*, Image>> icons_;  // Feat.getGridIcon (uno por dote)
    uint64_t imagesVersion_ = 0;
    uint64_t drawnKey_ = 0;
};

// Feat.getFullDescriptionAndHeader (con FeatTier.getDescription y la lista de hechizos de su escuela).
std::string featFullDescription(Game& game, const Character::Feat& feat);
// NewSpellsToLearnControl.finalize: una ventana de elegir hechizos por escuela y nivel (los de nivel más bajo
// se eligen primero).
void addSpellSelectorPopUps(Game& game, Character& character);

// FeatBuyState: la pestaña de dotes. Los botones van como ✕ ○ □ (ABXY): con rangos sin confirmar,
// "Save and Exit / Abort / Reset"; si no, "... / Exit / ...". Al entrar, si el personaje puede subir de nivel,
// sube (ventana "X reaches Level N").
class FeatsScreen : public SheetScreen {
public:
    explicit FeatsScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void collectControllerElements(std::vector<ui::UIElement*>& out) override { tree_->collectScrollable(out); }
    void controllerSideways(int direction) override;
    bool stateChangeAllowed() const override { return !hasUnsavedChanges(); }
    bool quickButtonsAllowed() const override { return !hasUnsavedChanges(); }

public:
    bool characterSwapAllowed() override {
        if (!hasUnsavedChanges()) return true;
        addExitPopup();
        return false;
    }

protected:

private:
    void setGuiData();
    void reset();  // FeatBuyState.reset: los rangos sin confirmar vuelven a ser puntos
    bool hasUnsavedChanges() const { return character_ && character_->hasPossibleFeatRanks(); }
    void addExitPopup();
    void addLevelUpPopup();


    FeatTreeView* tree_ = nullptr;
    Character* character_ = nullptr;
    std::string mainText_;
    bool terminate_ = false;
    const Character::Feat* describedFeat_ = nullptr;
    int describedRank_ = -1;
    std::string describedText_;
};

}  // namespace skald
