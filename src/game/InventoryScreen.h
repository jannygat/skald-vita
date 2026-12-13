#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Input.h"
#include "game/InventoryGrid.h"
#include "game/ItemIcons.h"
#include "game/Items.h"
#include "game/SheetScreen.h"
#include "game/TextSlider.h"
#include "ui/Controls.h"

namespace skald {

class Game;
struct MapProp;
class Character;

// InventoryBaseState + UIInventorySheetBase: lo común de las fichas con inventarios (la del personaje, el
// contenedor, la tienda y el campamento): una o dos rejillas (la del grupo y la "secundaria"), los filtros, el oro
// y el peso, y el objeto elegido (con su ficha a la derecha). Clic = elegir; doble clic (o, con mando, un segundo
// clic sobre el elegido) = la acción del inventario; clic derecho = su descripción.
class InventoryBaseScreen : public SheetScreen {
public:
    InventoryBaseScreen(Game& game, SheetTab id);
    ~InventoryBaseScreen() override;

protected:
    // Construcción: etiqueta cian (TextLable), fila de filtros (FilterButtons) y oro + peso.
    std::unique_ptr<ui::UITextBlock> makeLabel(const std::string& text);
    std::unique_ptr<ui::UICanvasHorizontal> makeFilterRow();
    std::unique_ptr<ui::UITextBlock> makeGoldWeight(int width);
    Color32 color(const char* id, Color32 fallback) const;

    // Cada tick (UIInventorySheetBase.update + InventoryBaseState.updateInteractItems).
    void updateFilters();
    void updateGrids(Character* pc);
    void updateGoldWeight();
    void handleFilterKeys(const InputState& input);
    void updateCurrentCharacter();  // InventoryBaseState.updatedCurrentCharacter

    virtual std::vector<ItemType> typeFilter() const;
    virtual Inventory* mainInventory();
    virtual Inventory* secondaryInventory() { return nullptr; }
    virtual void selectCurrentItemFromMain();
    virtual void selectCurrentItemFromSecondary();
    virtual void interactWithCurrentItemFromMainInventory() = 0;
    virtual void interactWithCurrentItemFromSecondaryInventory() = 0;

    void navigate(int dRow, int dColumn) override;
    bool usesFilterKeys() const override { return true; }
    void snapOnOpen();  // con mando, al abrir, el cursor sobre la primera casilla

    std::unique_ptr<InventoryGrid> mainGrid_, secondaryGrid_;
    InventoryGrid* focusGrid_ = nullptr;  // la rejilla que recorre la cruceta
    std::vector<ui::UIElement*> filters_;
    int filterIndex_ = 0;
    ui::UITextBlock* goldWeight_ = nullptr;
    std::string mainText_;       // mainTextBuffer: ficha del objeto elegido
    std::string secondaryText_;  // secondaryTextBuffer: resultado de la última acción (caja marrón)
    Character* currentCharacter_ = nullptr;
    bool focusMain_ = true;      // currentFocusIsMainInventory
    bool snapped_ = false;
};

// InventoryGridState (UIInventorySheetCharacter): la ficha de inventario del personaje que lleva el grupo. A la
// izquierda, lo que lleva puesto (con su muñeco y sus valores de combate), el inventario del grupo en una rejilla de
// 11 x 6, los filtros y el oro y el peso; a la derecha, la ficha del objeto elegido y "Exit / Equip (o Use…) /
// Drop - Pick Up". Con mando: la cruceta lleva el cursor, L hace clic, ✕ usa/equipa, ○ sale, □ lleva al suelo.
class InventoryScreen : public InventoryBaseScreen {
public:
    explicit InventoryScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    void interactWithCurrentItemFromMainInventory() override;
    void interactWithCurrentItemFromSecondaryInventory() override {}

private:
    struct Cell {
        ui::UIElement* element = nullptr;
        Image image;      // recuadro + icono
        uint64_t key = 0; // lo que se dibujó (se recompone solo si cambia)
    };
    void build();
    void setGuiData();
    void refreshGrids();
    void updateWornGrid(Character& pc, bool& wornClicked);

    ui::UITextBlock* infoBlock_ = nullptr;
    ui::UIElement* modelElement_ = nullptr;
    Image modelImage_;
    const void* modelKey_ = nullptr;
    int modelVersion_ = -1;
    std::vector<Cell> worn_;  // 6 x 2
};

// ContainerState (UIInventorySheetContainer): el inventario del grupo y el de un contenedor (o el suelo) en dos
// rejillas de 5 x 8. Doble clic (o "Transfer Item") pasa un objeto de un lado a otro; "Transfer Stack" el montón
// entero; "Get All" lo coge todo y sale.
class ContainerScreen : public InventoryBaseScreen {
public:
    explicit ContainerScreen(Game& game);
    Result update(const InputState& input) override;
    SheetTab tabId() const override { return SheetTab::Inventory; }

protected:
    Inventory* secondaryInventory() override;
    void interactWithCurrentItemFromMainInventory() override;
    void interactWithCurrentItemFromSecondaryInventory() override;

private:
    void build();
    void setGuiData();
};

// TradeState (UIInventorySheetMerchant): el inventario del grupo (5 x 8) y el de la tienda (5 x 7) con los botones de
// sus servicios debajo (Heal, Rest…). Con lo del grupo elegido: "Sell" (o doble clic) y "Sell Stack"; con lo de la
// tienda: "Buy" (o doble clic) y "Steal". La caja marrón muestra el oro, los multiplicadores y la sospecha.
class TradeScreen : public InventoryBaseScreen {
public:
    explicit TradeScreen(Game& game);
    Result update(const InputState& input) override;
    SheetTab tabId() const override { return SheetTab::Inventory; }

protected:
    Inventory* secondaryInventory() override;
    void selectCurrentItemFromMain() override;
    void selectCurrentItemFromSecondary() override;
    void interactWithCurrentItemFromMainInventory() override;
    void interactWithCurrentItemFromSecondaryInventory() override;

private:
    void build();
    void setGuiData();
    void printResult(Item* item, const ActionResult& result);  // printResultBark
    int updateServiceButtons();                                 // el servicio pulsado (-1 si ninguno)

    ui::UICanvasHorizontal* services_ = nullptr;
    std::vector<ui::UITextBlock*> serviceButtons_;
};

// CampActivityState (UIInventorySheetCampingFood): el campamento. A la izquierda, la actividad de cada personaje
// (Train, Forage, Fletch, Entertain, con flechas); a la derecha, la comida de esta noche (5 x 2, "Clear" la
// devuelve) y la del grupo (5 x 6). Doble clic pasa comida de un lado a otro. "Begin Rest" descansa 8 horas (del
// todo si se come lo necesario; si no, en parte) y "Manage Party" solo en una cama o una posada.
class CampScreen : public InventoryBaseScreen {
public:
    explicit CampScreen(Game& game);
    ~CampScreen() override;
    Result update(const InputState& input) override;

protected:
    std::vector<ItemType> typeFilter() const override { return {ItemType::Food}; }
    Inventory* secondaryInventory() override { return cookingPot_.get(); }
    void interactWithCurrentItemFromMainInventory() override;
    void interactWithCurrentItemFromSecondaryInventory() override;
    bool usesTabCarousel() const override { return false; }
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }

private:
    void build();
    void setGuiData();
    void clearCookpot();

    std::unique_ptr<Inventory> cookingPot_;
    std::vector<std::pair<TextSlider*, Character*>> activities_;
    ui::UITextBlock* mealLabel_ = nullptr;
    ui::UITextBlock* clearButton_ = nullptr;
    std::string hoverDescription_;
    bool terminating_ = false;
    bool exit_ = false;
};

// CraftingState (UIInventorySheetCrafting): una mesa de trabajo. A la izquierda, las recetas conocidas de su tipo
// (en verde las que se podrían hacer; un clic pone sus ingredientes en la mesa); a la derecha, el objeto elegido, la
// mesa (3 x 2), "Craft" y "Clear" y el inventario del grupo (5 x 6) con los filtros de la mesa. Doble clic pasa un
// montón de un lado a otro. Con mando: ✕ Craft, □ Clear (AXBY sin números), ○ sale (lo de la mesa vuelve al grupo).
class CraftingScreen : public InventoryBaseScreen {
public:
    explicit CraftingScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    std::vector<ItemType> typeFilter() const override;
    Inventory* secondaryInventory() override { return workbenchInventory_; }
    void interactWithCurrentItemFromMainInventory() override;
    void interactWithCurrentItemFromSecondaryInventory() override;
    bool usesTabCarousel() const override { return false; }
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }

private:
    void build();
    void setGuiData();
    void clearWorkbench();
    void addRecipeToWorkbench();
    void craft();
    void updateItemImage();

    MapProp* workbench_ = nullptr;
    Inventory* workbenchInventory_ = nullptr;
    std::string resultString_;  // CraftingState.resultString: el texto flotante de lo fabricado
    ui::ListButtons* recipes_ = nullptr;
    ui::UIElement* itemImage_ = nullptr;
    Image itemImageData_;
    const void* itemImageKey_ = nullptr;
    std::vector<ui::UITextBlock*> buttons_;  // Craft, Clear
};

// PartyManagementState (UIPartyManagement): "Main Party" (6 huecos) y "Camp Followers" (12). Un clic en un
// retrato lo pasa al otro lado (el protagonista no se puede quitar); clic derecho, su descripción. "Exit" (o ○)
// vuelve al campamento. Con mando, la cruceta lleva el cursor de retrato en retrato.
class PartyManagementScreen : public SheetScreen {
public:
    explicit PartyManagementScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    bool usesTabCarousel() const override { return false; }
    bool quickButtonsAllowed() const override { return false; }
    bool characterSwapAllowed() override { return false; }
    void navigate(int dRow, int dColumn) override;

private:
    struct Slot {
        ui::UIElement* element = nullptr;
        Image image;
        const Character* shown = nullptr;
        bool hover = false;
    };
    void build();
    Character* updateSlots(std::vector<Slot>& slots, const std::vector<Character*>& characters);
    std::vector<Slot> party_, bench_;
    int navIndex_ = 0;  // 0-5 grupo, 6-17 campamento
};

}  // namespace skald
