#include "game/InventoryGrid.h"

#include <algorithm>
#include <cmath>

#include "game/Character.h"
#include "game/ItemIcons.h"
#include "game/Items.h"

namespace skald {

namespace {
constexpr const char* kBox = "images/guiicons/inventoryui/menubarbox";
constexpr const char* kBoxHover = "images/guiicons/inventoryui/menubarboxhover";
constexpr const char* kBoxClicked = "images/guiicons/inventoryui/menubarboxrightclick";
}  // namespace

const std::vector<InventoryFilter>& inventoryFilters() {
    static const std::vector<InventoryFilter> list = {
        {"filterall", {}},
        {"filterweapon", {ItemType::MeleeWeapon, ItemType::RangedWeapon, ItemType::Ammo}},
        {"filterarmor", {ItemType::Armor, ItemType::Clothing, ItemType::Shield}},
        {"filteraccessories", {ItemType::Headwear, ItemType::Glove, ItemType::Footwear, ItemType::Jewelry, ItemType::Ring, ItemType::Necklace}},
        {"filterconsumable", {ItemType::Consumable, ItemType::Tome}},
        {"filterfood", {ItemType::Food}},
        {"filteradventuring", {ItemType::Misc, ItemType::Reagent, ItemType::Adventuring, ItemType::Light, ItemType::Key, ItemType::Book}},
        {"filtermisc", {ItemType::Trinket, ItemType::Gems}},
    };
    return list;
}

InventoryGrid::InventoryGrid(Assets& assets, const GameData& data, int width, int height)
    : assets_(assets), data_(data), width_(width), height_(height) {}

std::unique_ptr<ui::UICanvasHorizontal> InventoryGrid::build() {
    // UIGridInventory (UIGridBase): filas de UIGridButton del tamaño del recuadro.
    auto canvas = std::make_unique<ui::UICanvasVertical>();
    canvas->stretchHorizontal = canvas->stretchVertical = true;
    const Image* box = assets_.image(kBox);
    for (int r = 0; r < height_; ++r) {
        auto row = std::make_unique<ui::UICanvasHorizontal>();
        row->stretchHorizontal = row->stretchVertical = true;
        for (int c = 0; c < width_; ++c) {
            auto element = std::make_unique<ui::UIElement>(0, 0, box ? box->width() - 1 : 19, box ? box->height() - 1 : 19);
            Cell cell;
            cell.element = element.get();
            cells_.push_back(std::move(cell));
            row->add(std::move(element));
        }
        canvas->add(std::move(row));
    }
    auto segment = std::make_unique<ui::UICanvasHorizontal>();
    segment->stretchHorizontal = segment->stretchVertical = true;
    segment->padding.bottom = 3;
    segment->padding.right = 2;
    canvas_ = segment->addNew(std::move(canvas));
    scrollbar_ = segment->addNew(std::make_unique<ui::UIScrollbar>(13, height_ * 19 - 1, canvas_));
    return segment;
}

InventoryGrid::Clicks InventoryGrid::update(Inventory* inv, const std::vector<ItemType>& types, Character* pc, bool controller,
                                            uint64_t& imagesVersion) {
    Clicks clicks;
    if (!inv) return clicks;
    // UIGridCharacterInventorySegment.update: la lista filtrada, desplazada por filas según la barra.
    scrollbar_->updateMouseInteraction();
    std::vector<Item*> list = inv->listByType(types, false);
    float rows = 1.0f;
    if (!list.empty()) rows = static_cast<float>(static_cast<int>(list.size()) / width_);  // división entera
    scrollbar_->setIncrement(static_cast<int>(std::nearbyint(rows)));
    const int rowOffset = static_cast<int>(std::nearbyint(rows * scrollbar_->degree()));
    const int offset = std::min(width_ * rowOffset, static_cast<int>(list.size()));
    list.erase(list.begin(), list.begin() + offset);

    int left = -1, right = -1, doubleClicked = -1;
    for (size_t i = 0; i < cells_.size(); ++i) {
        ui::UIElement* e = cells_[i].element;
        e->updateMouseInteraction();
        if (e->getDoubleClicked()) doubleClicked = static_cast<int>(i);
        if (e->getLeftUp()) left = static_cast<int>(i);
        else if (e->getRightUp()) right = static_cast<int>(i);
    }
    const int count = static_cast<int>(list.size());
    if (left >= 0 && left < count) {
        clicks.left = list[static_cast<size_t>(left)];
        if (controller && inv->current() == clicks.left) clicks.doubleClicked = clicks.left;  // con mando: segundo clic
        inv->setCurrent(clicks.left);
    } else if (right >= 0 && right < count) {
        inv->setCurrent(list[static_cast<size_t>(right)]);
        clicks.right = list[static_cast<size_t>(right)];
    } else if (doubleClicked >= 0 && doubleClicked < count) {
        clicks.doubleClicked = list[static_cast<size_t>(doubleClicked)];
        inv->setCurrent(clicks.doubleClicked);
    }

    // UIGridRow.setButtons: recuadro, aviso de "no se puede equipar", contorno del actual e icono.
    Item* current = inv->current();
    for (size_t i = 0; i < cells_.size(); ++i) {
        Cell& c = cells_[i];
        Item* item = i < list.size() ? list[i] : nullptr;
        if (item) item->setInventoryPosition(c.element->x(), c.element->y());
        const bool down = c.element->getLeftDown() || c.element->getRightDown();
        const bool illegal = item && pc && !pc->isItemLegalToEquip(*item, false).success;
        const uint64_t key = reinterpret_cast<uintptr_t>(item) ^ (uint64_t(item ? item->count() : 0) << 40) ^
                             (uint64_t(item && item == current) << 56) ^ (uint64_t(c.element->getHover()) << 57) ^
                             (uint64_t(down) << 58) ^ (uint64_t(item && item->isNewAddition()) << 59) ^ (uint64_t(illegal) << 60) ^
                             (uint64_t(reinterpret_cast<uintptr_t>(pc)) << 3) ^ 2;
        if (key == c.key) continue;
        c.key = key;
        ++imagesVersion;
        GridCellStyle style{kBox, kBoxHover, kBoxClicked};
        c.image = itemGridCell(assets_, data_, style, item, item && item == current, illegal, c.element->getHover(), down);
        c.element->backgroundTexture = &c.image;
    }
    return clicks;
}

bool InventoryGrid::hovered() const {
    for (const Cell& c : cells_) {
        if (c.element->getHover()) return true;
    }
    return false;
}

bool InventoryGrid::navigate(int dRow, int dColumn, int& warpX, int& warpY) {
    // GUIControl.setMouseToClosestOption*/controllerScrollSideways* con la rejilla: el cursor salta de casilla en
    // casilla (la fila sale de la casilla que está bajo el puntero, como en el original).
    for (size_t i = 0; i < cells_.size(); ++i) {
        if (cells_[i].element->getHover()) {
            navRow_ = static_cast<int>(i) / width_;
            navColumn_ = static_cast<int>(i) % width_;
        }
    }
    bool inside = true;
    if (dRow < 0) {
        if (navRow_ > 0) --navRow_;
        else scrollbar_->scrollDownByIncrement();  // arriba del todo: sube la lista
    } else if (dRow > 0) {
        if (navRow_ < height_ - 1) ++navRow_;
        else scrollbar_->scrollUpByIncrement();
    }
    if (dColumn != 0) {
        const int column = navColumn_ + dColumn;
        if (column < 0 || column >= width_) inside = false;
        navColumn_ = std::clamp(column, 0, width_ - 1);
    }
    const ui::UIElement* target = cells_[static_cast<size_t>(navRow_ * width_ + navColumn_)].element;
    warpX = target->x() + 8;  // GUIControlInventoryBase: (8, -8)
    warpY = target->y() - 8;
    return inside;
}

void InventoryGrid::snapTo(int row, int column, int& warpX, int& warpY) {
    navRow_ = std::clamp(row, 0, height_ - 1);
    navColumn_ = std::clamp(column, 0, width_ - 1);
    const ui::UIElement* target = cells_[static_cast<size_t>(navRow_ * width_ + navColumn_)].element;
    warpX = target->x() + 8;
    warpY = target->y() - 8;
}

}  // namespace skald
