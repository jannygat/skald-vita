#include "game/InventoryScreen.h"

#include "game/TextStyle.h"

#include <algorithm>
#include <cmath>

#include "core/Log.h"
#include "game/Audio.h"
#include "game/Character.h"
#include "game/Game.h"
#include "game/Props.h"
#include "game/Store.h"
#include "game/TextTools.h"

namespace skald {

namespace {

constexpr const char* kBox = "images/guiicons/inventoryui/menubarbox";
constexpr const char* kBoxHover = "images/guiicons/inventoryui/menubarboxhover";
constexpr const char* kBoxClicked = "images/guiicons/inventoryui/menubarboxrightclick";

// TextureData.clearToColorIfNotBlack: los píxeles visibles que no son negros pasan a 'color'.
void tintIfNotBlack(Image& image, Color32 color) {
    Color32* p = image.data();
    for (int i = 0, n = image.width() * image.height(); i < n; ++i) {
        if (p[i].a != 0 && (p[i].r | p[i].g | p[i].b) != 0) p[i] = color;
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// InventoryBaseState + UIInventorySheetBase

InventoryBaseScreen::InventoryBaseScreen(Game& game, SheetTab id) : SheetScreen(game, id) {}

InventoryBaseScreen::~InventoryBaseScreen() = default;

namespace {
Color32 color(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}
}  // namespace

Color32 InventoryBaseScreen::color(const char* id, Color32 fallback) const {
    const ColorDef* c = game_.data_.color(id);
    return c ? c->color : fallback;
}

std::unique_ptr<ui::UITextBlock> InventoryBaseScreen::makeLabel(const std::string& text) {
    // TextLable: cian, con sombra y 5 px a la izquierda.
    auto block = std::make_unique<ui::UITextBlock>(game_.assets_, 0, 0, 0, 0, color("COL_Cyan", Color32{117, 206, 200, 255}),
                                                   game_.data_.font("FON_TinyFont"));
    block->stretchHorizontal = true;
    block->foregroundColors.shadowMain = color("COL_Black", kBlack);
    block->padding.left = 5;
    block->setContent(text);
    return block;
}

std::unique_ptr<ui::UICanvasHorizontal> InventoryBaseScreen::makeFilterRow() {
    // FilterButtons: 8 iconos marrones, el elegido con borde gris claro.
    auto filterRow = std::make_unique<ui::UICanvasHorizontal>(0, 0, 100, 14);
    filterRow->padding.bottom = 4;
    filterRow->padding.right = 0;
    filterRow->padding.left = 5;
    for (const InventoryFilter& f : inventoryFilters()) {
        auto button = std::make_unique<ui::UIElement>(0, 0, 18, 16);
        button->foregroundTexture = game_.assets_.image(std::string("images/guiicons/inventoryui/") + f.icon);
        button->foregroundColors.main = color("COL_BrownLight", Color32{144, 95, 37, 255});
        button->foregroundColors.hover = color("COL_Gray", Color32{123, 123, 123, 255});
        button->foregroundColors.leftClicked = color("COL_GrayDark", Color32{74, 74, 74, 255});
        filters_.push_back(filterRow->addNew(std::move(button)));
    }
    return filterRow;
}

std::unique_ptr<ui::UITextBlock> InventoryBaseScreen::makeGoldWeight(int width) {
    auto gold = std::make_unique<ui::UITextBlock>(game_.assets_, 0, 0, width, 0, color("COL_Yellow", Color32{237, 241, 113, 255}),
                                                  game_.data_.font("FON_TinyFont"));
    gold->padding.left = 5;
    return gold;
}

std::vector<ItemType> InventoryBaseScreen::typeFilter() const { return inventoryFilters()[static_cast<size_t>(filterIndex_)].types; }

Inventory* InventoryBaseScreen::mainInventory() { return game_.partyInventory(); }

void InventoryBaseScreen::selectCurrentItemFromMain() {
    // InventoryBaseState.selectCurrentItemFromMain: la ficha del objeto actual, comparada con lo que lleva puesto.
    Inventory* inv = mainInventory();
    mainText_ = inv ? inv->printComparativeItemStats(game_.party_.current()) : "";
}

void InventoryBaseScreen::selectCurrentItemFromSecondary() {
    Inventory* inv = secondaryInventory();
    mainText_ = inv ? inv->printComparativeItemStats(game_.party_.current()) : "";
}

void InventoryBaseScreen::updateFilters() {
    // FilterButtons.update: el filtro elegido con el borde claro.
    for (size_t i = 0; i < filters_.size(); ++i) {
        filters_[i]->updateMouseInteraction();
        if (filters_[i]->getLeftUp()) filterIndex_ = static_cast<int>(i);
    }
    for (size_t i = 0; i < filters_.size(); ++i) {
        filters_[i]->foregroundColors.outlineMain = static_cast<int>(i) == filterIndex_ ? color("COL_GrayLight", Color32{178, 178, 178, 255})
                                                                                        : color("COL_GrayDark", Color32{74, 74, 74, 255});
    }
}

void InventoryBaseScreen::updateGrids(Character* pc) {
    InventoryGrid::Clicks main, second;
    if (mainGrid_) main = mainGrid_->update(mainInventory(), typeFilter(), pc, controller(), imagesVersion_);
    if (secondaryGrid_) second = secondaryGrid_->update(secondaryInventory(), typeFilter(), pc, controller(), imagesVersion_);
    // InventoryBaseState.updateInteractItems
    if (main.left) {
        focusMain_ = true;
        selectCurrentItemFromMain();
    }
    if (main.doubleClicked) {
        focusMain_ = true;
        selectCurrentItemFromMain();
        interactWithCurrentItemFromMainInventory();
    } else if (main.right) {
        focusMain_ = true;
        selectCurrentItemFromMain();
        if (Item* current = mainInventory() ? mainInventory()->current() : nullptr) {
            game_.addTooltip(current->printComparativeStats(game_.party_.current()));  // ToolTipPrinter.setToolTipWithRules
        }
    } else if (second.left) {
        focusMain_ = false;
        selectCurrentItemFromSecondary();
    }
    if (second.doubleClicked) {
        focusMain_ = false;
        selectCurrentItemFromSecondary();
        interactWithCurrentItemFromSecondaryInventory();
    } else if (second.right) {
        focusMain_ = false;
        selectCurrentItemFromSecondary();
        Inventory* inv = secondaryInventory();
        if (Item* current = inv ? inv->current() : nullptr) game_.addTooltip(current->printComparativeStats(game_.party_.current()));
    }
}

void InventoryBaseScreen::updateGoldWeight() {
    if (Inventory* inv = mainInventory(); inv && goldWeight_) goldWeight_->setContent(inv->printGold() + "    " + game_.party_.printWeight());
}

void InventoryBaseScreen::handleFilterKeys(const InputState& input) {
    // InventoryBaseState.update: los filtros con la cruceta izquierda/derecha (o Ctrl).
    const int filterCount = static_cast<int>(inventoryFilters().size());
    if (input.isPressed(Action::FilterPrev)) filterIndex_ = (filterIndex_ + filterCount - 1) % filterCount;
    else if (input.isPressed(Action::FilterNext)) filterIndex_ = (filterIndex_ + 1) % filterCount;
}

void InventoryBaseScreen::updateCurrentCharacter() {
    if (game_.party_.current() == currentCharacter_) return;
    currentCharacter_ = game_.party_.current();
    if (focusMain_) selectCurrentItemFromMain();
    else selectCurrentItemFromSecondary();
}

void InventoryBaseScreen::navigate(int dRow, int dColumn) {
    // UIInventorySheetBase.controllerScrollSideways*: al salirse por un lado se pasa a la otra rejilla.
    if (!focusGrid_) focusGrid_ = mainGrid_.get();
    if (!focusGrid_) return;
    if (mainGrid_ && mainGrid_->hovered()) focusGrid_ = mainGrid_.get();
    else if (secondaryGrid_ && secondaryGrid_->hovered()) focusGrid_ = secondaryGrid_.get();
    int x = 0, y = 0;
    if (!focusGrid_->navigate(dRow, dColumn, x, y)) {
        InventoryGrid* other = nullptr;
        if (dColumn > 0 && focusGrid_ == mainGrid_.get()) other = secondaryGrid_.get();
        else if (dColumn < 0 && focusGrid_ == secondaryGrid_.get()) other = mainGrid_.get();
        if (other) {
            focusGrid_ = other;
            other->snapTo(0, dColumn > 0 ? 0 : other->width() - 1, x, y);
        }
    }
    game_.requestPointerWarp(x, y);
}

void InventoryBaseScreen::snapOnOpen() {
    if (controller() && !snapped_) {  // al abrir, el cursor se coloca en la primera casilla
        snapped_ = true;
        navigate(0, 0);
    }
}

// ---------------------------------------------------------------------------------------------
// InventoryGridState

InventoryScreen::InventoryScreen(Game& game) : InventoryBaseScreen(game, SheetTab::Inventory) {
    build();
    // InventoryGridState: el inventario se ordena al abrir; InventoryBaseState: se elige el objeto actual.
    if (Inventory* inv = game_.partyInventory()) {
        inv->sortList();
        inv->checkIntegrity();
    }
    currentCharacter_ = game_.party_.current();
    selectCurrentItemFromMain();
    setGuiData();
}

void InventoryScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    const Font& tiny = data.font("FON_TinyFont");
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetinventorybackground", game_.controllerTexts_);

    // UIInventorySheetBase: un lienzo horizontal (estirado) con una columna.
    auto content = std::make_unique<ui::UICanvasHorizontal>();
    content->stretchHorizontal = true;
    auto column = std::make_unique<ui::UICanvasVertical>();

    column->add(makeLabel("Items Worn"));
    // ItemsWornUI: el muñeco en su marco, lo puesto (6 x 2) y los valores de combate.
    auto wornRow = std::make_unique<ui::UICanvasHorizontal>();
    wornRow->stretchVertical = true;
    wornRow->padding.bottom = 3;
    auto image = std::make_unique<ui::UIElement>();
    image->stretchHorizontal = image->stretchVertical = true;
    modelElement_ = wornRow->addNew(std::move(image));
    {
        auto canvas = std::make_unique<ui::UICanvasVertical>();
        canvas->stretchHorizontal = canvas->stretchVertical = true;
        const Image* box = assets.image(kBox);
        for (int r = 0; r < 2; ++r) {
            auto row = std::make_unique<ui::UICanvasHorizontal>();
            row->stretchHorizontal = row->stretchVertical = true;
            for (int c = 0; c < 6; ++c) {
                auto element = std::make_unique<ui::UIElement>(0, 0, box ? box->width() - 1 : 19, box ? box->height() - 1 : 19);
                Cell cell;
                cell.element = element.get();
                worn_.push_back(std::move(cell));
                row->add(std::move(element));
            }
            canvas->add(std::move(row));
        }
        wornRow->add(std::move(canvas));
    }
    auto info = std::make_unique<ui::UITextBlock>(assets, 0, 0, 100, 0, color("COL_Yellow", Color32{237, 241, 113, 255}), tiny);
    info->padding.left = 4;
    info->padding.top = 2;
    info->setTabWidth(40);
    info->foregroundColors.shadowMain = textstyle::shadowColor(game_.data());  // SmallTextShadowColor
    infoBlock_ = wornRow->addNew(std::move(info));
    column->add(std::move(wornRow));

    column->add(makeLabel("Party Inventory"));
    // UIGridCharacterInventorySegment(11, 6): la rejilla y su barra.
    mainGrid_ = std::make_unique<InventoryGrid>(assets, data, 11, 6);
    auto segment = mainGrid_->build();
    segment->padding.bottom = 1;
    segment->padding.left = 0;
    column->add(std::move(segment));
    column->add(makeFilterRow());
    goldWeight_ = column->addNew(makeGoldWeight(300));

    content->add(std::move(column));
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
}

void InventoryScreen::interactWithCurrentItemFromMainInventory() {
    // InventoryGridState.interactWithCurrentItemFromMainInventory: usar (o equipar/quitar) el objeto actual.
    Inventory* inv = game_.partyInventory();
    Character* pc = game_.party_.current();
    Item* item = inv ? inv->current() : nullptr;
    if (!item || !pc) return;
    if (item->isUseable()) {
        const ActionResult result = pc->useCurrentItem();
        secondaryText_ = result.result + "\n\n" + result.verbose;  // getShortAndVerboseResultString
        selectCurrentItemFromMain();
        game_.gui_.addInfoBark(result.result, item->inventoryGridX(), item->inventoryGridY());
        game_.gui_.addInfoBark(result.verbose, item->inventoryGridX(), item->inventoryGridY());
    } else {
        secondaryText_ = "This item cannot be used like this.";
    }
}

void InventoryScreen::updateWornGrid(Character& pc, bool& wornClicked) {
    // ItemsWornUI.WornGridUI.setButtons: cada hueco con lo que lleva (o su icono vacío).
    struct Slot {
        Item* item;
        const char* backup;
    };
    const Slot slots[12] = {
        {pc.currentMeleeWeapon(), "worniconmelee"},     {pc.currentRangedWeapon(), "worniconranged"},
        {pc.currentArmor(), "worniconarmor"},           {pc.currentShieldRegardlessIfWorn(), "worniconshield"},
        {pc.currentAmmo(), "worniconammo"},             {pc.currentRing(), "worniconring"},
        {pc.currentHeadwear(), "worniconhead"},         {pc.currentClothing(), "worniconclothing"},
        {pc.currentGloves(), "worniconhands"},          {pc.currentFootwear(), "worniconfeet"},
        {pc.currentLight(), "worniconoffhand"},         {pc.currentNecklace(), "worniconnecklace"},
    };
    Assets& assets = game_.assets_;
    Inventory* inv = pc.inventory();
    const Color32 brown = color("COL_Brown", Color32{92, 71, 0, 255});
    for (size_t i = 0; i < worn_.size(); ++i) {
        Cell& c = worn_[i];
        c.element->updateMouseInteraction();
        Item* item = slots[i].item;
        Item* current = inv ? inv->current() : nullptr;
        const bool down = c.element->getLeftDown() || c.element->getRightDown();
        Image icon;
        // Las acciones del clic, antes de dibujar (cambian lo que se ve).
        if (item) {
            if (inv && c.element->getLeftUp() && current != item) {
                inv->setCurrent(item);
            } else if (inv && game_.controllerTexts_ && c.element->getLeftUp() && current == item) {
                pc.useCurrentItem();  // con mando, un segundo clic sobre lo elegido lo quita
            } else if (inv && c.element->getDoubleClicked() && current == item) {
                pc.useCurrentItem();
            } else if (c.element->getRightUp()) {
                game_.addTooltip(item->printComparativeStats(game_.party_.current()));  // ToolTipPrinter.setToolTipWithRules
            }
        }
        const bool isCurrent = item && item == (inv ? inv->current() : nullptr);
        const uint64_t key = reinterpret_cast<uintptr_t>(item) ^ (uint64_t(item ? item->count() : 0) << 40) ^
                             (uint64_t(isCurrent) << 56) ^ (uint64_t(c.element->getHover()) << 57) ^ (uint64_t(down) << 58) ^
                             (uint64_t(item && item->isNewAddition()) << 59) ^ (uint64_t(i) << 60) ^ 1;
        if (key != c.key) {
            c.key = key;
            ++imagesVersion_;
            const Image* box = assets.image(down ? kBoxClicked : c.element->getHover() ? kBoxHover : kBox);
            c.image = box ? *box : Image(20, 20);
            if (!item) {
                const Image* backup = assets.image(std::string("images/guiicons/inventoryui/") + slots[i].backup);
                icon = backup ? *backup : Image(16, 16);
                if (c.element->getHover()) tintIfNotBlack(icon, brown);
            } else {
                icon = itemGridIcon(assets, game_.data_, *item);
                if (isCurrent) {
                    if (const Image* outline = assets.image("images/guiicons/inventoryui/outlinebox")) outline->drawOnto(c.image, 1, 1);
                }
            }
            icon.drawOnto(c.image, 2, 2);
            c.element->backgroundTexture = &c.image;
        }
        if (c.element->getLeftUp()) {
            wornClicked = true;
            // ItemsWornUI.toggleWeapon: elegir un arma la hace la preferida.
            if (inv && inv->current()) {
                if (inv->current()->isType(ItemType::MeleeWeapon)) pc.toggleMeleeWeapon();
                else if (inv->current()->isType(ItemType::RangedWeapon)) pc.toggleRangedWeapon();
            }
        }
    }
}

void InventoryScreen::refreshGrids() {
    Character* pc = game_.party_.current();
    if (!pc) return;
    updateFilters();

    // ItemsWornUI.update: el muñeco (CharacterImage: el modelo con el arma en la mano dentro de su marco).
    const CharacterModel* modelData = pc->visual().model.get();
    const int version = modelData ? modelData->version() : -1;
    const Image* frame = game_.assets_.image("images/guiicons/inventoryui/modelframe");
    if (frame && (modelKey_ != static_cast<const void*>(pc) || modelVersion_ != version)) {
        modelKey_ = pc;
        modelVersion_ = version;
        ++imagesVersion_;
        modelImage_ = *frame;
        if (pc->visual().model) {
            if (const Image* model = pc->visual().model->frame(0, true, false, true)) {
                int anchorX = -4;
                const int anchorY = 4;
                if (model->width() < modelImage_.width()) anchorX = (modelImage_.width() - model->width()) / 2;
                model->drawOnto(modelImage_, anchorX, anchorY);
            }
        }
        modelElement_->backgroundTexture = &modelImage_;
    }
    bool wornClicked = false;
    updateWornGrid(*pc, wornClicked);
    if (wornClicked) selectCurrentItemFromMain();
    updateGrids(pc);
    updateGoldWeight();
}

void InventoryScreen::setGuiData() {
    // InventoryGridState.setGUIData
    Inventory* inv = game_.partyInventory();
    Character* pc = game_.party_.current();
    if (!inv || !pc) return;
    const std::string useVerb = inv->useVerb(*pc);
    infoBlock_->setContent(pc->printInventorySummary());
    // InfoBaseState.setGUIData: caja marrón, título del mapa y retratos.
    game_.gui_.setPrimaryHeader(game_.map_->meta() ? game_.map_->meta()->title : game_.map_->id());
    game_.gui_.setSecondaryDescription(game_.getBuffer());  // StateBase.setSecondaryDescription
    game_.updatePortraits();
    refreshGrids();
    // InventoryBaseState: el resultado de la última acción (un texto vacío no cambia la caja, como el original).
    if (!secondaryText_.empty()) game_.gui_.setSecondaryDescription(secondaryText_);
    setButtons({useVerb, "Drop / Pick Up"});
    if (!mainText_.empty()) frame_->setDescription(mainText_);
    frame_->setHeader(pc->name() + ": " + inv->name());
}

InventoryScreen::Result InventoryScreen::update(const InputState& input) {
    // InventoryGridState.update: la salida (Esc / ○), los botones, las pestañas y la cruceta (InfoBaseState).
    Result result;
    if (!updateBase(input, result)) return result;
    snapOnOpen();
    const int numeric = numeric_;
    // InventoryBaseState.update: otro personaje lleva el grupo, y los filtros con la cruceta (o Ctrl).
    updateCurrentCharacter();
    handleFilterKeys(input);
    // InventoryGridState: ✕ (o el botón) usa/equipa; "Drop / Pick Up" lleva a la pantalla del suelo.
    if (numeric == 1) interactWithCurrentItemFromMainInventory();
    else if (numeric == 2) return Result{Result::Kind::Container, SheetTab::None};
    setGuiData();
    return Result::stay();
}

// ---------------------------------------------------------------------------------------------
// ContainerState

ContainerScreen::ContainerScreen(Game& game) : InventoryBaseScreen(game, SheetTab::Container) {
    build();
    if (Inventory* inv = secondaryInventory()) inv->checkIntegrity();
    if (Inventory* inv = game_.partyInventory()) inv->checkIntegrity();
    currentCharacter_ = game_.party_.current();
    selectCurrentItemFromMain();
    setGuiData();
}

Inventory* ContainerScreen::secondaryInventory() { return game_.containerScreenInventory(); }

void ContainerScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetcontainerbackground", game_.controllerTexts_);
    // UIInventorySheetContainer.initialize: dos columnas de 5 x 8 (106 px la primera, 8 px de separación).
    auto content = std::make_unique<ui::UICanvasHorizontal>();
    content->stretchHorizontal = true;
    auto mainRow = std::make_unique<ui::UICanvasVertical>();
    auto rows = std::make_unique<ui::UICanvasHorizontal>();
    rows->setHeight(164);
    auto first = std::make_unique<ui::UICanvasVertical>();
    first->padding.left = 0;
    first->add(makeLabel("Party Inventory"));
    mainGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 8);
    first->add(mainGrid_->build());
    first->setWidth(106);
    first->padding.right = 0;
    rows->add(std::move(first));
    auto second = std::make_unique<ui::UICanvasVertical>();
    second->padding.left = 8;
    second->add(makeLabel("Container"));
    secondaryGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 8);
    auto segment = secondaryGrid_->build();
    segment->padding.bottom = 0;
    second->add(std::move(segment));
    rows->add(std::move(second));
    mainRow->add(std::move(rows));
    mainRow->add(makeFilterRow());
    auto gold = makeGoldWeight(0);
    gold->stretchHorizontal = true;
    gold->padding.top = 6;
    goldWeight_ = mainRow->addNew(std::move(gold));
    content->add(std::move(mainRow));
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
}

void ContainerScreen::interactWithCurrentItemFromMainInventory() {
    // ContainerState: dropItem (uno al contenedor) y se pasa a ver el contenedor.
    game_.dropItem(false);
    selectCurrentItemFromSecondary();
}

void ContainerScreen::interactWithCurrentItemFromSecondaryInventory() {
    game_.takeItemFromTargetTile(false);  // getItemInTargetTile
    selectCurrentItemFromMain();
}

void ContainerScreen::setGuiData() {
    // ContainerState.setGUIData (InventoryBaseState.setGUIData con "Get All / Transfer Stack / Transfer Item").
    Character* pc = game_.party_.current();
    if (!pc || !mainInventory()) return;
    game_.gui_.setPrimaryHeader(game_.map_->meta() ? game_.map_->meta()->title : game_.map_->id());
    game_.gui_.setSecondaryDescription(game_.getBuffer());
    game_.updatePortraits();
    updateFilters();
    updateGrids(pc);
    updateGoldWeight();
    if (!secondaryText_.empty()) game_.gui_.setSecondaryDescription(secondaryText_);
    setButtons({"Get All", "Transfer Stack", "Transfer Item"});
    if (!mainText_.empty()) frame_->setDescription(mainText_);
    const MapProp* prop = game_.map_->propAt(game_.targetX_, game_.targetY_);
    frame_->setHeader(prop && game_.containerInventory_ ? props::name(*prop) : "Ground");
}

ContainerScreen::Result ContainerScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    snapOnOpen();
    updateCurrentCharacter();
    handleFilterKeys(input);
    const int numeric = numeric_;
    if (numeric == 1) {  // "Get All"
        game_.getAllItemsInTargetTile();
        return Result::close();
    }
    if (numeric == 2) {  // "Transfer Stack"
        if (focusMain_) game_.dropItem(true);
        else game_.takeItemFromTargetTile(true);
    } else if (numeric == 3) {  // "Transfer Item"
        if (focusMain_) interactWithCurrentItemFromMainInventory();
        else interactWithCurrentItemFromSecondaryInventory();
    }
    setGuiData();
    return Result::stay();
}

// ---------------------------------------------------------------------------------------------
// TradeState

TradeScreen::TradeScreen(Game& game) : InventoryBaseScreen(game, SheetTab::Trade) {
    build();
    if (Inventory* inv = secondaryInventory()) inv->checkIntegrity();
    if (Inventory* inv = game_.partyInventory()) inv->checkIntegrity();
    currentCharacter_ = game_.party_.current();
    selectCurrentItemFromMain();
    setGuiData();
}

Inventory* TradeScreen::secondaryInventory() { return game_.currentStore_ ? &game_.currentStore_->inventory() : nullptr; }

void TradeScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetcontainerbackground", game_.controllerTexts_);
    // UIInventorySheetContainer.initialize con la segunda columna de UIInventorySheetMerchant.
    auto content = std::make_unique<ui::UICanvasHorizontal>();
    content->stretchHorizontal = true;
    auto mainRow = std::make_unique<ui::UICanvasVertical>();
    auto rows = std::make_unique<ui::UICanvasHorizontal>();
    rows->setHeight(164);
    auto first = std::make_unique<ui::UICanvasVertical>();
    first->padding.left = 0;
    first->add(makeLabel("Party Inventory"));
    mainGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 8);
    first->add(mainGrid_->build());
    first->setWidth(106);
    first->padding.right = 0;
    rows->add(std::move(first));
    auto second = std::make_unique<ui::UICanvasVertical>();
    second->padding.left = 8;
    second->add(makeLabel("Merchant"));
    secondaryGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 7);
    auto segment = secondaryGrid_->build();
    segment->padding.bottom = 5;
    second->add(std::move(segment));
    // ServiceButtons (UIButtonControlHorizontal(0, 0, 100, 20)): textos amarillos centrados arriba.
    auto services = std::make_unique<ui::UICanvasHorizontal>(0, 0, 100, 20);
    services->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    services_ = second->addNew(std::move(services));
    rows->add(std::move(second));
    mainRow->add(std::move(rows));
    mainRow->add(makeFilterRow());
    auto gold = makeGoldWeight(0);
    gold->stretchHorizontal = true;
    gold->padding.top = 6;
    goldWeight_ = mainRow->addNew(std::move(gold));
    content->add(std::move(mainRow));
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
}

int TradeScreen::updateServiceButtons() {
    // ServiceButtons.update(services): un botón por servicio (se crean según hagan falta).
    Store* store = game_.currentStore_;
    const std::vector<std::string> list = store ? store->serviceList() : std::vector<std::string>{};
    bool added = false;
    while (serviceButtons_.size() < list.size()) {
        auto button = std::make_unique<ui::UITextBlock>(game_.assets_, 0, 0, 0, 20, color("COL_Yellow", Color32{237, 241, 113, 255}),
                                                        game_.data_.font("FON_MediumFont"));
        button->stretchHorizontal = true;
        button->foregroundColors.hover = color("COL_White", kWhite);
        button->foregroundColors.leftClicked = color("COL_GrayLight", Color32{178, 178, 178, 255});
        button->foregroundColors.shadowMain = color("COL_Black", kBlack);
        button->padding.left = 2;
        button->padding.right = 2;
        serviceButtons_.push_back(services_->addNew(std::move(button)));
        added = true;
    }
    int pressed = -1;
    for (size_t i = 0; i < serviceButtons_.size(); ++i) {
        ui::UITextBlock* button = serviceButtons_[i];
        button->setContent(i < list.size() ? list[i] : " ");
        button->updateMouseInteraction();
        if (button->getLeftUp() && i < list.size()) pressed = static_cast<int>(i);
    }
    if (added) frame_->root().alignElements();
    return pressed;
}

void TradeScreen::selectCurrentItemFromMain() {
    // TradeState: la ficha comparada y lo que pagaría el vendedor.
    Inventory* inv = mainInventory();
    mainText_ = (inv ? inv->printComparativeItemStats(game_.party_.current()) : "") + "\n\n" +
                (game_.currentStore_ ? game_.currentStore_->salesOffer() : "");
}

void TradeScreen::selectCurrentItemFromSecondary() { mainText_ = game_.currentStore_ ? game_.currentStore_->currentItemDesc() : ""; }

void TradeScreen::printResult(Item* item, const ActionResult& result) {
    // printResultBark: el texto flotante sobre el objeto y el resultado en la ficha.
    if (!item) return;
    if (result.performed) game_.gui_.addInfoBark(result.result, item->inventoryGridX(), item->inventoryGridY());
    mainText_ = "\n\n\n" + result.verbose;
}

void TradeScreen::interactWithCurrentItemFromMainInventory() {
    Store* store = game_.currentStore_;
    Inventory* inv = mainInventory();
    if (!store || !inv) return;
    Item* item = inv->current();
    printResult(item, store->sellItem());
}

void TradeScreen::interactWithCurrentItemFromSecondaryInventory() {
    Store* store = game_.currentStore_;
    if (!store) return;
    Item* item = store->inventory().current();
    printResult(item, store->buyItem());
}

void TradeScreen::setGuiData() {
    // TradeState.setGUIData
    Character* pc = game_.party_.current();
    Store* store = game_.currentStore_;
    if (!pc || !mainInventory()) return;
    game_.gui_.setPrimaryHeader(game_.map_->meta() ? game_.map_->meta()->title : game_.map_->id());
    game_.updatePortraits();
    updateFilters();
    updateGrids(pc);
    updateGoldWeight();
    if (focusMain_) setButtons({"Sell", "Sell Stack"});
    else setButtons({"Buy", "Steal"});
    if (!mainText_.empty()) frame_->setDescription(mainText_);
    if (store) {
        frame_->setHeader(store->name());
        game_.gui_.setSecondaryDescription(store->printInfoString());
    } else {
        frame_->setHeader("Trading");
    }
}

TradeScreen::Result TradeScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    // TradeState.testExit: sin tienda, se sale; si el vendedor ya no se fía, lo dice y se sale.
    Store* store = game_.currentStore_;
    if (!store) return Result::close();
    if (store->isStealLocked()) {
        game_.addPopUpStealLocked();
        return Result::close();
    }
    snapOnOpen();
    updateCurrentCharacter();
    handleFilterKeys(input);
    const int service = updateServiceButtons();
    if (service >= 0) game_.applyStoreService(service);
    const int numeric = numeric_;
    if (numeric == 1) {
        if (focusMain_) interactWithCurrentItemFromMainInventory();
        else interactWithCurrentItemFromSecondaryInventory();
    } else if (numeric == 2) {
        if (focusMain_) {
            Inventory* inv = mainInventory();
            Item* item = inv ? inv->current() : nullptr;
            printResult(item, store->sellStack());
        } else {
            game_.addPopUpStealing();
        }
    }
    if (game_.currentStore_) setGuiData();
    return Result::stay();
}

// ---------------------------------------------------------------------------------------------
// CampActivityState

CampScreen::CampScreen(Game& game) : InventoryBaseScreen(game, SheetTab::Camp) {
    cookingPot_ = game_.itemFactory_.makeInventory();
    build();
    if (Inventory* inv = game_.partyInventory()) inv->checkIntegrity();
    currentCharacter_ = game_.party_.current();
    // CampActivityState(): música, tutorial la primera vez y el texto de bienvenida.
    audio::playMusic("Campfire");
    if (!game_.variables_.count("PORT_HasRested")) {  // TechnicalDataRecord.hasRested
        game_.variables_["PORT_HasRested"] = "True";
        game_.addTutorialPopUp("TUT_Resting1");
    }
    const DifficultyDef* d = game_.difficulty();
    if (d && d->ignoreFood) {
        mainText_ = "Select activities for your party-members to perform whilst resting.\n\nFood is disabled for this difficuly level.\n\n"
                    "Click \"Begin Rest\" when you are ready. Resting will pass 8 hours.";
    } else {
        mainText_ = "Select activities for your party-members to perform whilst resting.\n\nAdd Food for the party to eat. You must add " +
                    std::string(tags::kCyan) + std::to_string(game_.foodRequirement()) +
                    "</color> points of food if they are to recover fully.\n\nClick \"Begin Rest\" when you are ready. Resting will pass 8 hours.";
    }
    setGuiData();
}

CampScreen::~CampScreen() = default;

void CampScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetcraftingbackground", game_.controllerTexts_);
    // UIInventorySheetCampingFood: dos columnas (actividades, 108 px; comida).
    auto content = std::make_unique<ui::UICanvasHorizontal>();
    content->stretchHorizontal = true;
    auto mainRow = std::make_unique<ui::UICanvasVertical>();
    mainRow->setWidth(108);
    mainRow->padding.top = 2;
    mainRow->padding.left = 5;
    auto activitiesLabel = makeLabel("Activities");
    activitiesLabel->padding.left = 0;
    activitiesLabel->padding.bottom = 4;
    mainRow->add(std::move(activitiesLabel));
    // UITextSliderControl (118 px, centrado arriba): una flecha a cada lado de la actividad de cada personaje.
    auto sliders = std::make_unique<ui::UICanvasVertical>();
    sliders->setWidth(118);
    sliders->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    sliders->padding.top = 0;
    for (Character* c : game_.party_.members) {
        auto slider = std::make_unique<TextSlider>(assets, data, c->name(), Game::campActivityNames(), sliders->baseWidth(), "",
                                                   c->preferredCampActivity());
        activities_.push_back({sliders->addNew(std::move(slider)), c});
    }
    mainRow->add(std::move(sliders));
    content->add(std::move(mainRow));

    auto second = std::make_unique<ui::UICanvasVertical>();
    second->padding.left = 1;
    auto meal = makeLabel("Tonight's Meal");
    meal->padding.top = 1;
    meal->padding.bottom = 1;
    mealLabel_ = second->addNew(std::move(meal));
    secondaryGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 2);
    auto pot = secondaryGrid_->build();  // (dentro de CookingUI, sin margen abajo)
    pot->padding.bottom = 0;
    second->add(std::move(pot));
    // UITechnicalButtonsHorizontal(0, 0, ancho, 16, 1): "Clear".
    auto buttons = std::make_unique<ui::UICanvasHorizontal>(0, 0, 0, 16);
    buttons->stretchHorizontal = true;
    const Image* bg = assets.image("images/guiicons/technicalbuttonsmall");  // UITechnicalButtonsHorizontal
    auto clear = std::make_unique<ui::UITextBlock>(assets, 0, 0, 0, 0, color("COL_Cyan", Color32{117, 206, 200, 255}), data.font("FON_TinyFont"));
    clear->foregroundColors.hover = color("COL_Yellow", Color32{237, 241, 113, 255});
    clear->foregroundColors.shadowMain = color("COL_Black", kBlack);
    clear->backgroundTexture = bg;
    clear->setWidth(bg ? bg->width() : 63);
    clear->setHeight(bg ? bg->height() : 16);
    clear->padding.top = 3;
    clear->alignments.horizontal = ui::HAlign::Center;
    clear->setContent("Clear");
    clearButton_ = buttons->addNew(std::move(clear));
    second->add(std::move(buttons));
    auto food = makeLabel("Party's Food");
    food->padding.top = 5;
    second->add(std::move(food));
    mainGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 6);
    second->add(mainGrid_->build());
    content->add(std::move(second));
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
}

void CampScreen::interactWithCurrentItemFromMainInventory() {
    Inventory* inv = mainInventory();
    if (!inv || !inv->current()) return;
    cookingPot_->addItem(inv->removeCurrentItem());
    audio::playDefaultInventorySound();
    selectCurrentItemFromSecondary();
}

void CampScreen::interactWithCurrentItemFromSecondaryInventory() {
    Inventory* inv = mainInventory();
    if (!inv || !cookingPot_->current()) return;
    inv->addItem(cookingPot_->removeCurrentItem());
    audio::playDefaultInventorySound();
    selectCurrentItemFromMain();
}

void CampScreen::clearCookpot() {
    audio::playDefaultInventorySound();
    if (Inventory* inv = mainInventory()) inv->transferInventory(*cookingPot_);
}

void CampScreen::setGuiData() {
    Character* pc = game_.party_.current();
    if (!pc) return;
    game_.gui_.setPrimaryHeader(game_.map_->meta() ? game_.map_->meta()->title : game_.map_->id());
    game_.updatePortraits();
    if (terminating_) {
        frame_->setButtons({});
        return;
    }
    // Las actividades (UITextSliderControl.update): flechas y la descripción de la que está bajo el puntero.
    hoverDescription_.clear();
    for (auto& [slider, character] : activities_) {
        if (slider->update()) character->setPreferredCampActivity(slider->pointer());
        slider->updateMouseInteraction();
        if (slider->getHover()) hoverDescription_ = game_.campActivityDescription(character->preferredCampActivity(), *character);
    }
    updateGrids(pc);
    setButtons({"Begin Rest", "Manage Party"});
    const std::string& text = hoverDescription_.empty() ? mainText_ : hoverDescription_;  // getMainTextBuffer
    if (!text.empty()) frame_->setDescription(text);
    frame_->setHeader(game_.campingDescription());
    game_.gui_.setSecondaryDescription(game_.getDescription());
    int food = 0;
    for (const auto& item : cookingPot_->items()) {
        if (item->isType(ItemType::Food)) food += (item->def() ? item->def()->foodValue : 1) * item->count();
    }
    const DifficultyDef* d = game_.difficulty();
    mealLabel_->setContent("Food: " + std::to_string(food) + "/" + std::to_string(game_.foodRequirement()) + (d && d->ignoreFood ? " [Disabled]" : ""));
}

CampScreen::Result CampScreen::update(const InputState& input) {
    if (exit_) {
        clearCookpot();
        return Result::close();
    }
    if (terminating_) {
        setGuiData();
        return Result::stay();
    }
    Result result;
    if (!updateBase(input, result)) {
        if (result.kind == Result::Kind::Close) clearCookpot();  // clearAndGoToOverland
        return result;
    }
    snapOnOpen();
    clearButton_->updateMouseInteraction();
    if (clearButton_->getLeftUp()) clearCookpot();
    const int numeric = numeric_;
    if (numeric == 1) {
        // beginRest y la ventana del descanso; al acabar, se recoge el campamento.
        std::vector<std::string> summary = game_.beginRest(*cookingPot_);
        terminating_ = true;
        game_.gui_.setSheet(nullptr);  // clearSheetComplexAndButtons: detrás de la ventana ya no hay ficha
        game_.addPopUp(std::make_unique<PopUpRest>(game_.assets_, game_.data_, game_.campingImage(), std::move(summary), [this] { exit_ = true; }));
    } else if (numeric == 2) {
        if (game_.campingOrder_ == Game::CampingOrder::Inn || game_.campingOrder_ == Game::CampingOrder::Bed) {
            clearCookpot();
            return Result::to(SheetTab::PartyManagement);
        } else {
            game_.addPopUpOK("You can only manage your party if resting in a comfortable camp or lodgings.\n\nFind bed or an inn!");
        }
    }
    setGuiData();
    return Result::stay();
}

// ---------------------------------------------------------------------------------------------
// CraftingState

CraftingScreen::CraftingScreen(Game& game) : InventoryBaseScreen(game, SheetTab::Crafting) {
    workbench_ = game_.workBench_;
    game_.craftingType_ = workbench_ ? workbench_->data->craftingType : "";
    if (game_.craftingType_.empty()) logError("Type not set for crafting control!");
    game_.setFirstKnownRecipe();
    workbenchInventory_ = game_.map_->tileInventory(game_.targetX_, game_.targetY_);  // getTargetTileInventory
    mainText_ = "Double click ingredients to add them to the workbench.\n\nPress \"Craft\" to create a new item.\n\nClick recipes in the "
                "left column to view ingredients.";
    game_.workBench_ = nullptr;  // clearWorkbench
    build();
    currentCharacter_ = game_.party_.current();
    if (!game_.variables_.count("PORT_HasCrafted")) {  // TechnicalDataRecord.hasCrafted
        game_.variables_["PORT_HasCrafted"] = "True";
        game_.addTutorialPopUp("TUT_Crafting1");
    }
    setGuiData();
}

std::vector<ItemType> CraftingScreen::typeFilter() const {
    // PropWorkBench.getType: cocina = comida; alquimista = reactivos y consumibles.
    std::string type = workbench_ ? workbench_->data->craftingType : "";
    for (char& c : type) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (type == "ALCHEMIST") return {ItemType::Reagent, ItemType::Consumable};
    return {ItemType::Food};
}

void CraftingScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetcraftingbackground", game_.controllerTexts_);
    auto content = std::make_unique<ui::UICanvasHorizontal>();
    content->stretchHorizontal = true;
    // mainRow (108 px): "Recipes" y la lista (ListButtonControl 100 x 188, 20 botones).
    auto mainRow = std::make_unique<ui::UICanvasVertical>();
    mainRow->setWidth(108);
    mainRow->padding.top = 2;
    mainRow->padding.left = 5;
    auto recipesLabel = makeLabel("Recipes");
    recipesLabel->padding.left = 0;
    recipesLabel->padding.bottom = 4;
    mainRow->add(std::move(recipesLabel));
    auto list = std::make_unique<ui::ListButtons>(assets, data.font("FON_TinyFont"), 100, 188);
    recipes_ = mainRow->addNew(std::move(list));
    recipes_->setButtons(std::vector<std::string>(20, " "));
    content->add(std::move(mainRow));
    // secondRow: "Workstation", el objeto elegido + la mesa (3 x 2), Craft / Clear, "Party Inventory" y el grupo (5 x 6).
    auto second = std::make_unique<ui::UICanvasVertical>();
    second->padding.left = 1;
    auto workstation = makeLabel("Workstation");
    workstation->padding.top = 1;
    workstation->padding.bottom = 1;
    second->add(std::move(workstation));
    auto ingredients = std::make_unique<ui::UICanvasHorizontal>();  // IngredientsUI: CharacterImage + rejilla
    ingredients->stretchHorizontal = ingredients->stretchVertical = true;
    ingredients->padding.bottom = 2;
    auto image = std::make_unique<ui::UIElement>();
    image->stretchHorizontal = image->stretchVertical = true;
    itemImage_ = ingredients->addNew(std::move(image));
    secondaryGrid_ = std::make_unique<InventoryGrid>(assets, data, 3, 2);
    ingredients->add(secondaryGrid_->build());
    second->add(std::move(ingredients));
    // UITechnicalButtonsHorizontal(0, 0, ancho, 16, 2): "Craft", "Clear".
    auto buttons = std::make_unique<ui::UICanvasHorizontal>(0, 0, 0, 16);
    buttons->stretchHorizontal = true;
    const Image* bg = assets.image("images/guiicons/technicalbuttonsmall");  // UITechnicalButtonsHorizontal
    for (const char* label : {"Craft", "Clear"}) {
        auto b = std::make_unique<ui::UITextBlock>(assets, 0, 0, 0, 0, color("COL_Cyan", Color32{117, 206, 200, 255}), data.font("FON_TinyFont"));
        b->foregroundColors.hover = color("COL_Yellow", Color32{237, 241, 113, 255});
        b->foregroundColors.shadowMain = color("COL_Black", kBlack);
        b->backgroundTexture = bg;
        b->setWidth(bg ? bg->width() : 63);
        b->setHeight(bg ? bg->height() : 16);
        b->padding.top = 3;
        b->alignments.horizontal = ui::HAlign::Center;
        b->setContent(label);
        buttons_.push_back(buttons->addNew(std::move(b)));
    }
    second->add(std::move(buttons));
    auto partyLabel = makeLabel("Party Inventory");
    partyLabel->padding.top = 5;
    second->add(std::move(partyLabel));
    mainGrid_ = std::make_unique<InventoryGrid>(assets, data, 5, 6);
    second->add(mainGrid_->build());
    content->add(std::move(second));
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
}

void CraftingScreen::interactWithCurrentItemFromMainInventory() {
    // CraftingState: el montón entero pasa a la mesa.
    Inventory* inv = mainInventory();
    if (!inv || !inv->current() || !workbenchInventory_) return;
    workbenchInventory_->addItem(inv->removeCurrentItemStack());
    audio::playDefaultInventorySound();
    selectCurrentItemFromSecondary();
}

void CraftingScreen::interactWithCurrentItemFromSecondaryInventory() {
    Inventory* inv = mainInventory();
    if (!inv || !workbenchInventory_ || !workbenchInventory_->current()) return;
    inv->addItem(workbenchInventory_->removeCurrentItemStack());
    audio::playDefaultInventorySound();
    selectCurrentItemFromMain();
}

void CraftingScreen::clearWorkbench() {
    if (Inventory* inv = mainInventory(); inv && workbenchInventory_) inv->transferInventory(*workbenchInventory_);
}

void CraftingScreen::addRecipeToWorkbench() {
    // CraftingState.addRecipeToWorkbench
    clearWorkbench();
    if (game_.availableRecipes().empty()) {
        game_.addPopUpOK("You currently don't have any recepies to add to the crafting table. Try experimenting with ingredients or look "
                         "for recipes in the world.");
    } else if (!game_.isAKnownRecipeAvailable()) {
        game_.addPopUpOK("Select a recipe from the list to the left. Available recipes are shown in green.");
    } else if (game_.recipeCouldBeCrafted(*game_.recipes_[static_cast<size_t>(game_.currentRecipe_)].def, *workbenchInventory_)) {
        audio::playDefaultInventorySound();
        game_.transferRecipeToWorkbench(*workbenchInventory_);
    }
}

void CraftingScreen::craft() {
    // CraftingState.craft
    if (!workbenchInventory_ || workbenchInventory_->empty()) {
        secondaryText_ = "No crafting ingredients added!";
        game_.addPopUpOK("To craft items, you must add ingredients to the crafting grid.\n\nDo this by double-clicking on ingredients from your "
                         "inventory.\n\nClicking a recipe to view ingredients required. Green recipes are available.");
        return;
    }
    std::vector<std::unique_ptr<Item>> list = game_.craft(*workbenchInventory_);
    Inventory* inv = mainInventory();
    if (list.empty() || !inv) {
        game_.addPopUpOK("This is not a valid recipe!");
        secondaryText_ = "This is not a valid recipe!";
        return;
    }
    const std::string name = list.front()->name();
    const size_t count = list.size();
    for (auto& item : list) {
        resultString_ = count == 1 ? "Crafted " + std::to_string(item->count()) + " " + item->name() : "Crafted several items!";
        inv->addItem(std::move(item));
    }
    secondaryText_ = "You created: " + std::to_string(count) + " " + tags::kWhite + name + tags::kClose;
    selectCurrentItemFromMain();
    audio::playDefaultInventorySound();
}

void CraftingScreen::updateItemImage() {
    // IngredientsUI.update -> CharacterImage.setImage: el marco "ModelFrame" con el modelo del objeto elegido.
    Inventory* inv = focusMain_ ? mainInventory() : workbenchInventory_;
    const Item* item = inv ? inv->current() : nullptr;
    const void* key = item;
    if (key == itemImageKey_ && itemImage_->backgroundTexture) return;
    itemImageKey_ = key;
    const Image* frame = game_.assets_.image("images/guiicons/inventoryui/modelframe");
    if (!frame) return;
    itemImageData_ = *frame;
    if (item && item->def()) {
        const ItemDef* d = item->def();
        std::string path = d->modelPath;
        if (path.empty() && !d->parent.empty()) {
            if (const ItemDef* p = game_.data_.item(d->parent)) path = p->modelPath;
        }
        if (path.empty()) path = d->imagePath;
        const std::string full = "images/models/items/" + path;
        const Image* model = game_.assets_.image(full, false) ? game_.assets_.subImage(full, 0) : nullptr;  // (sin modelo: nada)
        if (model) {
            int ax = -4;
            const int ay = 4;
            if (model->width() < itemImageData_.width()) ax = (itemImageData_.width() - model->width()) / 2;
            model->drawOnto(itemImageData_, ax, ay);
        }
    }
    itemImage_->backgroundTexture = &itemImageData_;
    ++imagesVersion_;
}

void CraftingScreen::setGuiData() {
    // CraftingState.setGUIData
    Character* pc = game_.party_.current();
    if (!pc) return;
    game_.gui_.setPrimaryHeader(game_.map_->meta() ? game_.map_->meta()->title : game_.map_->id());
    game_.updatePortraits();
    updateGrids(pc);
    updateItemImage();
    setButtons({});
    if (!mainText_.empty()) frame_->setDescription(mainText_);
    std::string name = pc->name();
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    const int crafting = pc->currentValue("ATT_Crafting");
    // (getNameColored().ToUpper() y "Crafting:" con su valor; tapa el secondaryTextBuffer de la base, como el original)
    game_.gui_.setSecondaryDescription(std::string(tags::kCyan) + name + tags::kClose + "\n" +
                                       text::nameValuePair("Crafting: ", text::plusMinus(crafting)));
    if (workbenchInventory_) recipes_->setButtons(game_.recipeList(*workbenchInventory_), true);
    if (workbench_) frame_->setHeader("Crafting: " + props::name(*workbench_));
}

CraftingScreen::Result CraftingScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) {
        if (result.kind == Result::Kind::Close) clearWorkbench();  // clearAndGoToOverland
        return result;
    }
    snapOnOpen();
    if (!resultString_.empty()) {  // lo fabricado en el update anterior: nuevo, ordenado y su texto flotante
        if (Inventory* inv = mainInventory(); inv && inv->current()) {
            Item* item = inv->current();
            item->markAsNewAddition();
            inv->sortList();
            game_.gui_.addInfoBark(resultString_, item->inventoryGridX(), item->inventoryGridY());
        }
        resultString_.clear();
    }
    // La lista de recetas: un clic elige la receta y pone sus ingredientes en la mesa.
    const ui::ButtonPresses presses = recipes_->update();
    if (presses.left >= 0) {
        const std::vector<int> available = game_.availableRecipes();
        if (presses.left < static_cast<int>(available.size())) game_.currentRecipe_ = available[static_cast<size_t>(presses.left)];
        addRecipeToWorkbench();
        if (workbenchInventory_) mainText_ = game_.recipeDescription(*workbenchInventory_);
    }
    // Craft / Clear (con mando AXBY sin números: ✕ y □).
    int pressed = -1;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        buttons_[i]->updateMouseInteraction();
        if (buttons_[i]->getLeftUp()) pressed = static_cast<int>(i);
    }
    if (controller()) {
        if (input.isPressed(Action::Confirm)) pressed = 0;
        else if (input.isPressed(Action::Inventory)) pressed = 1;
    }
    if (pressed == 0) craft();
    else if (pressed == 1) clearWorkbench();
    setGuiData();
    return Result::stay();
}

// ---------------------------------------------------------------------------------------------
// PartyManagementState

PartyManagementScreen::PartyManagementScreen(Game& game) : SheetScreen(game, SheetTab::PartyManagement) {
    build();
    audio::playMusic("Campfire");
    game_.gui_.setSecondaryDescription("Click a party member to move them between your camp and your active party.");
}

void PartyManagementScreen::build() {
    Assets& assets = game_.assets_;
    const GameData& data = game_.data_;
    frame_ = std::make_unique<SheetFrame>(assets, data, "sheetpartymanagement", game_.controllerTexts_, SheetFrame::Layout::Wide);
    // UIPartyManagement(350): dos cabeceras blancas y los bloques de retratos (filas de 6, centradas).
    auto content = std::make_unique<ui::UICanvasVertical>(0, 0, 350, 0);
    content->alignments.horizontal = ui::HAlign::Center;
    auto header = [&](const std::string& text) {  // MediumHeader
        auto block = std::make_unique<ui::UITextBlock>(assets, 0, 0, 300, 10, color(data, "COL_White", kWhite), data.font("FON_MediumFont"));
        block->alignments.horizontal = ui::HAlign::Center;
        block->foregroundColors.shadowMain = color(data, "COL_Black", kBlack);
        block->padding.top = 8;
        block->padding.bottom = 2;
        block->setContent(text);
        return block;
    };
    const Image* background = assets.image("images/portraits/selectorbackground");
    auto rows = [&](std::vector<Slot>& slots, int count) {  // UIPortraitBlock: filas de UIPortrait (41 x 40)
        for (int r = 0; r < count; ++r) {
            auto row = std::make_unique<ui::UICanvasHorizontal>();
            row->stretchVertical = true;
            row->alignments.horizontal = ui::HAlign::Center;
            for (int i = 0; i < 6; ++i) {
                auto portrait = std::make_unique<ui::UIElement>(0, 0, 41, 40);
                portrait->padding.right = 5;
                portrait->padding.top = 5;
                portrait->backgroundTexture = background;
                Slot slot;
                slot.element = row->addNew(std::move(portrait));
                slots.push_back(std::move(slot));
            }
            content->add(std::move(row));
        }
    };
    content->add(header("Main Party"));
    rows(party_, 1);
    content->add(header("Camp Followers"));
    rows(bench_, 2);
    frame_->leftColumn().add(std::move(content));
    frame_->root().alignElements();
    frame_->setHeader("Party Management");
    frame_->setButtons({"Exit"});
    frame_->setTabs({}, -1);
}

Character* PartyManagementScreen::updateSlots(std::vector<Slot>& slots, const std::vector<Character*>& characters) {
    // UIPortrait.update: su retrato (o el fondo vacío), el marco al pasar el ratón y, con un clic, el personaje.
    Character* clicked = nullptr;
    const Image* frame = game_.assets_.image("images/portraits/selectorfull");
    const Image* background = game_.assets_.image("images/portraits/selectorbackground");
    for (size_t i = 0; i < slots.size(); ++i) {
        Slot& slot = slots[i];
        Character* c = i < characters.size() ? characters[i] : nullptr;
        slot.element->updateMouseInteraction();
        const bool hover = slot.element->getHover();
        if (c != slot.shown || hover != slot.hover) {
            slot.shown = c;
            slot.hover = hover;
            ++imagesVersion_;
            if (c) {
                const PortraitInfo info = game_.portraitInfo(*c);
                slot.image = game_.gui_.portraitImage(info.portraitPath, info.icon, info.subImage, &info.extraIcons);
                slot.element->backgroundTexture = &slot.image;
            } else {
                slot.element->backgroundTexture = background;
            }
            slot.element->foregroundTexture = hover ? frame : nullptr;
        }
        if (c && slot.element->getRightUp()) game_.addTooltip(c->inspectDescription());
        if (c && slot.element->getLeftUp()) clicked = c;
    }
    return clicked;
}

void PartyManagementScreen::navigate(int dRow, int dColumn) {
    // (Mando) La cruceta salta de retrato en retrato: fila del grupo arriba y dos del campamento debajo.
    int row = navIndex_ / 6, column = navIndex_ % 6;
    row = std::clamp(row + dRow, 0, 2);
    column = std::clamp(column + dColumn, 0, 5);
    navIndex_ = row * 6 + column;
    const ui::UIElement* target = navIndex_ < 6 ? party_[static_cast<size_t>(navIndex_)].element : bench_[static_cast<size_t>(navIndex_ - 6)].element;
    game_.requestPointerWarp(target->x() + 20, target->y() - 20);
}

PartyManagementScreen::Result PartyManagementScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;  // (Exit u ○: Game vuelve al campamento)
    Character* fromParty = updateSlots(party_, game_.party_.members);
    Character* fromBench = updateSlots(bench_, game_.sideBench_);
    if (fromParty) game_.sendCharacterToBench(fromParty);
    else if (fromBench) game_.getCharacterFromBench(fromBench);
    game_.updatePortraits();
    return Result::stay();
}

}  // namespace skald
