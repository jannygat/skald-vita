#include "game/FeatsScreen.h"

#include <algorithm>
#include <functional>

#include "game/Descriptions.h"
#include "game/Game.h"
#include "game/ItemIcons.h"
#include "game/PopUps.h"
#include "game/TextTools.h"

namespace skald {

namespace {

constexpr int kGridWidth = 25;   // GridElement.GRID_WIDTH
constexpr int kGridHeight = 34;  // GridElement.GRID_HEIGHT

Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// Piezas del árbol (FeatTreeCollection.GridElement, Node, GridArrow y FeatTree)

class GridElement : public ui::UIElement {
public:
    int gridX = 0, gridY = 0;
    virtual int pixelX() const { return gridX * kGridWidth; }
    virtual int pixelY() const { return gridY * kGridHeight; }
};

class FeatTreeView::Arrow : public GridElement {
public:
    Arrow(const Image* image, int x, int y) {
        foregroundTexture = image;
        gridX = x;
        gridY = y;
    }
    bool useableAsScrollableElement() const override { return false; }
    int pixelX() const override { return GridElement::pixelX() + 3; }
    int pixelY() const override { return GridElement::pixelY() + 22; }
};

class FeatTreeView::Node : public GridElement {
public:
    Node(FeatTreeView& view, const Feat& feat, const Image* icon) : view_(view), feat_(&feat) {
        foregroundTexture = icon;
        if (icon) setDimensions(0, 0, icon->width(), icon->height());
        backgroundTexturePressed = view.assets_.image("images/guiicons/featicons/featborderpressed");
        setAllowDoubleClick(false);
    }
    const Feat& feat() const { return *feat_; }
    std::vector<Node*> children;
    void addChild(Node* child) {
        children.push_back(child);
        child->gridX = gridX + static_cast<int>(children.size()) - 1;
        child->gridY = gridY + 1;
    }

    void draw(Image& target) override {
        Assets& assets = view_.assets_;
        if (view_.current_ == feat_) {
            backgroundTexture = assets.image("images/guiicons/featicons/featborderselected");
            backgroundTextureHover = nullptr;
        } else {
            backgroundTexture = assets.image("images/guiicons/featicons/featborder");
            backgroundTextureHover = assets.image("images/guiicons/featicons/featborderhighlight");
        }
        UIElement::draw(target);
        drawTierPips(target);
        if (!feat_->isLegal()) {  // drawPadlock
            if (const Image* lock = assets.image("images/guiicons/featicons/featlocked")) lock->drawOnto(target, x(), y() - 23);
        }
    }

    void updateMouseInteraction() override {
        UIElement::updateMouseInteraction();
        if (getLeftUp()) view_.pressedLeft_ = feat_;
        else if (getRightUp()) view_.pressedRight_ = feat_;
    }

private:
    void drawTierPips(Image& target) {
        // Una columna de puntos a la izquierda: llenos, empezados (escalón a medias) o vacíos; hasta 3 escalones.
        Assets& assets = view_.assets_;
        const Image* empty = assets.image("images/guiicons/feattree/pipempty");
        const Image* begun = assets.image("images/guiicons/feattree/pipbegun");
        const Image* full = assets.image("images/guiicons/feattree/pipfull");
        const int rank = feat_->totalRank();
        const std::vector<int> levels = feat_->tierLevels();
        int reached = 0, placed = 0;
        const int anchorX = x() - 1;
        int py = y() - 6;
        for (size_t i = 0; i < levels.size() && i < 3; ++i) {
            reached += levels[i];
            for (int j = 0; j < levels[i]; ++j) {
                const Image* pip = placed >= rank ? empty : rank < reached ? begun : full;
                if (pip) pip->drawOnto(target, anchorX, py);
                py -= 2;
                ++placed;
            }
            py -= 2;
        }
    }

    FeatTreeView& view_;
    const Feat* feat_;
};

class FeatTreeView::Tree : public ui::UICanvas {
public:
    Tree() {
        padding.left = 3;
        padding.right = 3;
        padding.top = 10;
        stretchHorizontal = true;
    }
    int controllerColumn = 0;

    void alignElements() override {
        for (auto& e : elements()) {
            auto* g = static_cast<GridElement*>(e.get());
            g->setX(x() + padding.left + g->pixelX());
            g->setY(y() - (padding.top + g->pixelY()));
        }
    }
    int width() const override {
        int columns = 0;
        for (const auto& e : elements()) columns = std::max(columns, static_cast<const GridElement*>(e.get())->gridX + 1);
        return columns * kGridWidth + horizontalPadding();
    }
    int maxColumn() const {
        int column = 0;
        for (const auto& e : elements()) column = std::max(column, static_cast<const GridElement*>(e.get())->gridX);
        return column;
    }
    void updateMouseInteraction() override {
        for (auto& e : elements()) e->updateMouseInteraction();
    }
};

// ---------------------------------------------------------------------------------------------
// FeatTreeView

FeatTreeView::FeatTreeView(Assets& assets, const GameData& data) : assets_(assets), data_(data) {}

const Image* FeatTreeView::featIcon(const Feat& feat) {
    // Feat.getGridIcon: el icono de su tipo con las iniciales del nombre y la marca de su nivel.
    for (auto& entry : icons_) {
        if (entry.first == feat.def) return &entry.second;
    }
    const std::string& type = feat.def->type;
    const char* file = "featclassgeneral";
    if (type == "Combat") file = "featcombat";
    else if (type == "Magic") file = "featmagic";
    else if (type == "ClassSpecific") file = "featclassspecific";
    else if (type == "Misc" || type == "Race" || type == "Background") file = "featmisc";
    const Image* base = assets_.image(std::string("images/guiicons/featicons/") + file);
    Image icon = base ? *base : Image(20, 20);
    // gridIconBaseColor
    Color32 textColor = colorOf(data_, "COL_GrayLight", Color32{178, 178, 178, 255});
    Color32 highlight = colorOf(data_, "COL_White", kWhite);
    if (type == "ClassSpecific") {
        textColor = colorOf(data_, "COL_RedLight", Color32{187, 119, 109, 255});
        highlight = colorOf(data_, "COL_GrayLight", Color32{178, 178, 178, 255});
    } else if (type == "Magic") {
        textColor = colorOf(data_, "COL_Cyan", Color32{117, 206, 200, 255});
    }
    buildGridIcon(assets_, data_.font("FON_TinyFont"), icon, 4, feat.def->title, textColor, highlight);
    const int tier = feat.def->tier;
    if (tier > 0 && tier <= 4) {
        if (const Image* pip = assets_.image("images/guiicons/feattree/tierpip" + std::to_string(tier))) pip->drawOnto(icon, icon.width() - 10, 0);
    }
    icons_.emplace_back(feat.def, std::move(icon));
    return &icons_.back().second;
}

void FeatTreeView::setData(Character& character) {
    pressedLeft_ = pressedRight_ = nullptr;
    current_ = nullptr;
    clearElements();
    trees_.clear();
    nodes_.clear();
    icons_.clear();
    icons_.reserve(character.feats().size());  // los nodos guardan punteros a los iconos
    controllerTree_ = 0;
    // FeatTreeCollection(featContainer): un árbol por dote raíz, uno al lado del otro.
    auto collection = std::make_unique<ui::UICanvasHorizontal>(0, 0, 0, 180);
    collection->stretchHorizontal = true;
    std::vector<Character::Feat>& feats = character.feats();
    for (const Feat& root : feats) {
        if (!root.def->prereqFeat.empty()) continue;
        auto tree = std::make_unique<Tree>();
        std::vector<std::unique_ptr<GridElement>> arrows;
        std::vector<const FeatDef*> added;
        // findAndAppendChildren: en profundidad, cada hija debajo de su madre.
        std::function<void(Node*)> appendChildren = [&](Node* parent) {
            for (const Feat& child : feats) {
                if (child.def->prereqFeat != parent->feat().def->id) continue;
                if (std::find(added.begin(), added.end(), child.def) != added.end()) continue;
                added.push_back(child.def);
                auto node = std::make_unique<Node>(*this, child, featIcon(child));
                Node* raw = node.get();
                parent->addChild(raw);
                tree->add(std::move(node));
                nodes_.push_back(raw);
                appendChildren(raw);
            }
        };
        auto rootNode = std::make_unique<Node>(*this, root, featIcon(root));
        Node* rawRoot = rootNode.get();
        added.push_back(root.def);
        tree->add(std::move(rootNode));
        nodes_.push_back(rawRoot);
        appendChildren(rawRoot);
        // addArrows: una flecha por cada dote con hijas (con tantas puntas como hijas), al final.
        std::vector<std::unique_ptr<ui::UIElement>> pending;
        for (auto& e : tree->elements()) {
            auto* node = static_cast<Node*>(e.get());
            if (node->children.empty()) continue;
            const int count = std::min(static_cast<int>(node->children.size()), 6);
            pending.push_back(std::make_unique<Arrow>(assets_.image("images/guiicons/feattree/arrow" + std::to_string(count)),
                                                      node->gridX, node->gridY));
        }
        for (auto& arrow : pending) tree->add(std::move(arrow));
        trees_.push_back(tree.get());
        collection->add(std::move(tree));
    }
    collection_ = addNew(std::move(collection));
    // El texto de los puntos: letra mediana blanca, centrada.
    auto points = std::make_unique<ui::UITextBlock>(assets_, 0, 0, 0, 30, kWhite, data_.font("FON_MediumFont"));
    points->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    points_ = addNew(std::move(points));
    alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    ++imagesVersion_;
    alignElements();
}

void FeatTreeView::update(Character& character, const std::function<void(const std::string&)>& popup) {
    pressedLeft_ = pressedRight_ = nullptr;
    for (Tree* tree : trees_) tree->updateMouseInteraction();
    // updatePressedLeftFeat
    if (pressedLeft_) {
        Feat& feat = const_cast<Feat&>(*pressedLeft_);
        if (current_ != pressedLeft_) {
            current_ = pressedLeft_;
        } else if (character.developmentPoints() > 0) {
            const int added = character.addPossibleRank(feat);
            if (added != 0) character.addDevelopmentPoints(-added);
            else popup(character.featLegalityMessage(feat));
        } else {
            popup("You don't have any ranks to distribute. Level up to gain ranks!");
        }
    }
    // updatePressedRightFeat
    if (pressedRight_) {
        if (current_ != pressedRight_) current_ = pressedRight_;
        else character.addDevelopmentPoints(character.subtractPossibleRank(const_cast<Feat&>(*pressedRight_)));
    }
    // Lo que cambia el dibujo de los nodos sin cambiar sus imágenes: rangos, candados y la dote elegida.
    uint64_t key = reinterpret_cast<uintptr_t>(current_);
    for (const Node* node : nodes_) {
        const Feat& f = node->feat();
        key = key * 1099511628211ull ^ (uint64_t(f.totalRank()) << 2 | uint64_t(f.isLegal()));
    }
    if (key != drawnKey_) {
        drawnKey_ = key;
        ++imagesVersion_;
    }
}

void FeatTreeView::setPointsText(const std::string& text) {
    points_->setWidth(width());
    points_->setContent(text);
    points_->setLetterShadowColor(kBlack);
    alignElements();
}

void FeatTreeView::collectScrollable(std::vector<ui::UIElement*>& out) const {
    if (trees_.empty()) return;
    const Tree* tree = trees_[static_cast<size_t>(controllerTree_)];
    for (const auto& e : tree->elements()) {
        const auto* g = static_cast<const GridElement*>(e.get());
        if (g->useableAsScrollableElement() && g->gridX == tree->controllerColumn) out.push_back(e.get());
    }
}

void FeatTreeView::controllerSideways(int direction) {
    // FeatTreeCollection.controllerScrollSideways*: de columna en columna y, al acabarse, al árbol siguiente.
    if (trees_.empty()) return;
    Tree* tree = trees_[static_cast<size_t>(controllerTree_)];
    const int count = static_cast<int>(trees_.size());
    if (direction > 0) {
        if (tree->controllerColumn < tree->maxColumn()) ++tree->controllerColumn;
        else if (++controllerTree_ >= count) controllerTree_ = 0;
    } else {
        if (tree->controllerColumn > 0) --tree->controllerColumn;
        else if (--controllerTree_ < 0) controllerTree_ = count - 1;
    }
}

// ---------------------------------------------------------------------------------------------
// FeatsScreen

FeatsScreen::FeatsScreen(Game& game) : SheetScreen(game, SheetTab::Feats) {
    character_ = currentPC();
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetbigleftcolumn", controller());
    frame_->setABXY();
    auto tree = std::make_unique<FeatTreeView>(game.assets(), game.data());
    if (character_) tree->setData(*character_);
    tree->setWidth(frame_->leftColumn().baseWidth());
    tree->alignElements();
    tree_ = frame_->leftColumn().addNew(std::move(tree));
    frame_->root().alignElements();
    snapOffsetX_ = 8;  // GUIControlFeatBuy.setMouseToSelectedOption
    snapOffsetY_ = -8;
    if (character_) character_->updateFeatLegality();
    mainText_ = "These are the Feats derived from your class. Place development points in them (gained as you level up) to "
                "gain benefits and new Abilities.";
    setGuiData();
    if (character_ && character_->canLevelUp()) addLevelUpPopup();
}

void FeatsScreen::addLevelUpPopup() { addPopUp(std::make_unique<PopUpLevelUp>(game_.assets(), game_.data(), *character_)); }

void addSpellSelectorPopUps(Game& game, Character& character) {
    // NewSpellsToLearnContainer.finalize: por escuela (en el orden en que llegaron), los niveles de mayor a menor;
    // como se ve la última ventana añadida, se eligen primero los del nivel más bajo.
    std::vector<Character::SpellsToLearn> list = character.takeSpellsToLearn();
    std::vector<std::string> schools;
    for (const auto& entry : list) {
        if (std::find(schools.begin(), schools.end(), entry.school) == schools.end()) schools.push_back(entry.school);
    }
    PopUpSpellSelector::Hooks hooks;
    Game* g = &game;
    hooks.examine = [g](const std::string& text) { g->addTooltip(text); };
    hooks.popUpOK = [g](const std::string& text) { g->addPopUpOK(text); };
    hooks.warpPointer = [g](int x, int y) { g->requestPointerWarp(x, y); };
    for (const std::string& school : schools) {
        std::vector<Character::SpellsToLearn> tiers;
        for (const auto& entry : list) {
            if (entry.school == school) tiers.push_back(entry);
        }
        std::stable_sort(tiers.begin(), tiers.end(), [](const auto& a, const auto& b) { return a.tier < b.tier; });
        for (auto it = tiers.rbegin(); it != tiers.rend(); ++it) {
            game.addPopUp(std::make_unique<PopUpSpellSelector>(game.assets(), game.data(), character, it->school, it->tier, it->number,
                                                               game.controllerTexts(), hooks));
        }
    }
}

void FeatsScreen::reset() {
    if (character_) character_->addDevelopmentPoints(character_->resetFeatRanks());
}

void FeatsScreen::addExitPopup() {
    game_.addPopUpOK(std::string("You cannot Exit this screen while you have unsaved Development Points placed in Feats.\n\nClick ") +
                     tags::kCyan + "SAVE AND EXIT" + tags::kClose + " or " + tags::kCyan + "RESET" + tags::kClose);
}

void FeatsScreen::controllerSideways(int direction) {
    tree_->controllerSideways(direction);
    selection_.clear();  // UIFeatTree.controllerScrollSideways*: clearCurrentSelectedButton
}

SheetScreen::Result FeatsScreen::update(const InputState& input) {
    if (!character_) return Result::close();
    // FeatBuyState.testExit: Esc (o ○) deshace los rangos sin confirmar y sale.
    if (input.isPressed(Action::Cancel)) {
        if (hasUnsavedChanges()) reset();
        return Result::close();
    }
    if (terminate_) return Result::close();
    character_->updateFeatLegality();
    if (currentPC() != character_) {
        reset();
        character_ = currentPC();
        describedFeat_ = nullptr;
        tree_->setData(*character_);
        if (character_->canLevelUp()) addLevelUpPopup();
        setGuiData();
    }
    tree_->update(*character_, [this](const std::string& text) { game_.addPopUpOK(text); });
    if (const Character::Feat* feat = tree_->currentFeat()) {
        // (La descripción solo cambia con la dote y sus rangos: no hace falta rehacerla en cada tick.)
        if (feat != describedFeat_ || feat->totalRank() != describedRank_) {
            describedFeat_ = feat;
            describedRank_ = feat->totalRank();
            describedText_ = featFullDescription(game_, *feat);
        }
        mainText_ = describedText_;
    }

    Result result;
    if (!updateBase(input, result)) return result;
    if (numeric_ == 0) {
        // "Save and Exit" (o "..."): se confirman los rangos; si hay hechizos que elegir, se eligen antes de salir.
        character_->finalizeFeatPurchases();
        if (!character_->spellsToLearn().empty()) {
            addSpellSelectorPopUps(game_, *character_);  // NewSpellsToLearnControl.finalize
            terminate_ = true;
        } else {
            return Result::close();
        }
    } else if (numeric_ == 1) {
        reset();  // "Abort" / "Exit"
        return Result::close();
    } else if (numeric_ == 2) {
        reset();  // "Reset"
    } else if (tabPressed_ >= 0 && hasUnsavedChanges()) {
        addExitPopup();
    }
    setGuiData();
    imagesVersion_ = tree_->imagesVersion();
    return Result::stay();
}

void FeatsScreen::setGuiData() {
    setBaseGuiData();
    if (hasUnsavedChanges()) setButtons({"Abort", "Reset"}, "Save and Exit");
    else setButtons({"Exit", "..."}, "...");
    if (!character_) return;
    tree_->setPointsText(character_->printDevelopmentPoints());
    frame_->setHeader(character_->name() + ": " + character_->className() + " Feats");
    frame_->setDescription(mainText_);
}

std::string featFullDescription(Game& game, const Character::Feat& feat) {
    // Feat.getDescription (con su cabecera) y FeatTier.getDescription.
    const GameData& data = game.data();
    std::string s = game.processScript(feat.def->description);
    if (!s.empty()) s += "\n\n";
    s += text::nameValuePair("Ranks:", std::to_string(feat.totalRank()) + "/" + std::to_string(feat.maxRank()));
    if (feat.def->tiers.size() > 3) {
        s += "\n\nThis is a Feat for a Non-Player Character.";
    } else {
        for (const FeatTierDef& tier : feat.def->tiers) {
            std::string t = std::to_string(tier.rank) + " RANKS\n";
            for (const std::string& id : tier.abilities) {
                if (const AbilityDef* a = data.ability(id)) t += "~ " + (a->title.empty() ? a->id : a->title) + "\n";
            }
            if (!tier.spellSchool.empty()) {
                const std::string school = describe::attributeName(data, tier.spellSchool);
                if (tier.spellsAdded == 1) t += "~ Learn 1 new spell from the " + school + ":";
                else if (tier.spellsAdded > 1) t += "~ Learn " + std::to_string(tier.spellsAdded) + " new spells from the " + school + ":";
                // DataControl.printSpellsByTier
                std::vector<std::string> byTier[4];
                for (const AbilityDef* spell : data.spellsOfSchool(tier.spellSchool)) {
                    if (spell->tier >= 1 && spell->tier - 1 < 4) byTier[spell->tier - 1].push_back(spell->title);
                }
                std::string list;
                for (int i = 0; i < 4; ++i) {
                    list += std::string(tags::kWhite) + "TIER " + std::to_string(i + 1) + tags::kClose + "\n";
                    for (const std::string& title : byTier[i]) list += title + "\n";
                    list += "\n";
                }
                t += "\n\n" + list;
            }
            if (feat.totalRank() >= tier.rank) t = std::string(tags::kGreenLight) + t + tags::kClose;
            s += "\n\n" + t;
        }
    }
    return DataList::fullDescription(feat.def->title, s);
}

}  // namespace skald
