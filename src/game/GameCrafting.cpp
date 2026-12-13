// Artesanía (CraftingControl + PropWorkBench): las recetas (de cocina y de alquimia), cuáles se conocen, la lista de
// una mesa de trabajo y fabricar con lo que se pone en ella. La ficha está en InventoryScreen (CraftingScreen).

#include "core/Log.h"
#include <algorithm>

#include "game/DataList.h"
#include "game/Dice.h"
#include "game/Game.h"
#include "game/TextTools.h"

namespace skald {

void Game::resetRecipes() {
    // CraftingControl(): todas las recetas; se conocen las que están siempre disponibles.
    recipes_.clear();
    for (const RecipeDef& r : data_.recipes()) recipes_.push_back({&r, r.alwaysAvailable});
    currentRecipe_ = -1;
}

Game::RecipeState* Game::findRecipe(const std::string& id) {
    for (RecipeState& r : recipes_) {
        if (r.def->id == id) return &r;
    }
    return nullptr;
}

std::string Game::recipeName(const RecipeDef& r) const {
    // Recipe.getName: su título, el del objeto que da o "A Recipe".
    if (!r.title.empty()) return r.title;
    if (!r.yields.empty()) {
        if (const ItemDef* item = data_.item(r.yields.front())) return item->title;
    }
    return "A Recipe";
}

void Game::learnRecipe(const std::string& id) {
    // CraftingControl.learnRecipe -> Recipe.makeKnown: el aviso "New Recipe".
    RecipeState* r = findRecipe(id);
    if (!r) {
        logError("Receta desconocida: %s", id.c_str());
        return;
    }
    if (r->known) return;
    r->known = true;
    gui_.addHoverText("New Recipe", recipeName(*r->def));
}

std::vector<int> Game::availableRecipes() const {
    // getAvailableRecipes: las conocidas del tipo de la mesa.
    std::vector<int> list;
    for (size_t i = 0; i < recipes_.size(); ++i) {
        const RecipeState& r = recipes_[i];
        if (!r.known) continue;
        const auto& types = r.def->craftingType;
        if (std::find(types.begin(), types.end(), craftingType_) != types.end()) list.push_back(static_cast<int>(i));
    }
    return list;
}

bool Game::recipeCouldBeCrafted(const RecipeDef& r, const Inventory& workbench) const {
    // Recipe.couldThisPotentiallyBeCrafted: cada ingrediente está en la mesa o en el inventario del grupo.
    const Inventory* party = party_.inventory.get();
    for (const std::string& id : r.componentList) {
        if (!workbench.contains(id) && !(party && party->contains(id))) return false;
    }
    for (const std::string& id : r.multiComponentList) {
        if (workbench.itemCount(id) < r.multiNumber && !(party && party->itemCount(id) >= r.multiNumber)) return false;
    }
    return true;
}

bool Game::recipeCanBeCrafted(const RecipeDef& r, const Inventory& workbench) const {
    // Recipe.canThisBeCrafted: todos los ingredientes en la mesa y nada más.
    for (const std::string& id : r.componentList) {
        if (!workbench.contains(id)) return false;
    }
    for (const std::string& id : r.multiComponentList) {
        if (workbench.itemCount(id) < r.multiNumber) return false;
    }
    for (const auto& item : workbench.items()) {
        const std::string& id = item->id();
        if (std::find(r.componentList.begin(), r.componentList.end(), id) == r.componentList.end() &&
            std::find(r.multiComponentList.begin(), r.multiComponentList.end(), id) == r.multiComponentList.end()) {
            return false;
        }
    }
    return true;
}

std::vector<std::string> Game::recipeList(const Inventory& workbench) const {
    // CraftingControl.getRecipeList: la elegida en amarillo y las que se podrían hacer en verde claro.
    std::vector<std::string> list;
    for (int i : availableRecipes()) {
        const RecipeDef& r = *recipes_[static_cast<size_t>(i)].def;
        std::string text = recipeName(r);
        if (i == currentRecipe_) text = std::string(tags::kYellow) + text + tags::kClose;
        else if (recipeCouldBeCrafted(r, workbench)) text = std::string(tags::kGreenLight) + text + tags::kClose;
        list.push_back(text);
    }
    return list;
}

std::string Game::recipeDescription(const Inventory& workbench) const {
    // Recipe.printRecipe: el nombre, lo que da, los ingredientes (en verde los que hay) y la prueba de Artesanía.
    if (currentRecipe_ < 0 || currentRecipe_ >= static_cast<int>(recipes_.size())) return "";
    const RecipeState& state = recipes_[static_cast<size_t>(currentRecipe_)];
    const RecipeDef& r = *state.def;
    std::string text;
    if (!state.known) {
        text = "An unknown recipe.";
    } else {
        const ItemDef* yield = r.yields.empty() ? nullptr : data_.item(r.yields.front());
        text = yield ? "A recipe for crafting " + yield->title + "." : "A recipe.";
        text += "\n\nIngredients:\n\n";
        const Inventory* party = party_.inventory.get();
        auto line = [&](const std::string& id, int count) {
            const ItemDef* item = data_.item(id);
            std::string s = std::to_string(count) + " x " + (item ? item->title : id);
            if ((party && party->itemCount(id) >= count) || workbench.itemCount(id) >= count) {
                s = std::string(tags::kGreenLight) + s + tags::kClose;
            }
            return s + "\n";
        };
        for (const std::string& id : r.componentList) text += line(id, 1);
        for (const std::string& id : r.multiComponentList) text += line(id, r.multiNumber);
        const Character* pc = party_.current();
        if (pc) {
            text += "\n\n" + pc->name() + " has a Crafting skill of " + tags::kCyan + "2d6 + " +
                    std::to_string(pc->currentValue("ATT_Crafting")) + tags::kClose + " versus Difficulty " + tags::kWhite +
                    std::to_string(r.difficulty) + tags::kClose + " to produce a larger amount.";
        }
    }
    return DataList::fullDescription(recipeName(r) + " Recipe", text);
}

std::string Game::recipesContainingIngredient(const std::string& itemId) const {
    // CraftingControl.getRecipesContainingIngredient ("Used in: ..." en la descripción de comida y reactivos).
    std::string names;
    for (const RecipeState& s : recipes_) {
        const RecipeDef& r = *s.def;
        if (std::find(r.componentList.begin(), r.componentList.end(), itemId) != r.componentList.end() ||
            std::find(r.multiComponentList.begin(), r.multiComponentList.end(), itemId) != r.multiComponentList.end()) {
            if (!names.empty()) names += ", ";
            names += recipeName(r);
        }
    }
    if (names.empty()) return "";
    return "Used in: " + std::string(tags::kGray) + names + tags::kClose;
}

void Game::setFirstKnownRecipe() {
    const std::vector<int> list = availableRecipes();
    if (!list.empty()) currentRecipe_ = list.front();
}

bool Game::isAKnownRecipeAvailable() const {
    if (recipes_.empty()) return false;
    const std::vector<int> list = availableRecipes();
    return std::find(list.begin(), list.end(), currentRecipe_) != list.end();
}

void Game::transferRecipeToWorkbench(Inventory& workbench) {
    // Recipe.transferItemsFromPartyToWorkbench: el montón de cada ingrediente pasa a la mesa.
    Inventory* party = party_.inventory.get();
    if (!party || currentRecipe_ < 0) return;
    const RecipeDef& r = *recipes_[static_cast<size_t>(currentRecipe_)].def;
    for (const std::vector<std::string>* list : {&r.componentList, &r.multiComponentList}) {
        for (const std::string& id : *list) {
            if (Item* item = party->find(id)) {
                party->setCurrent(item);
                workbench.addItem(party->removeCurrentItemStack());
            }
        }
    }
}

std::vector<std::unique_ptr<Item>> Game::craft(Inventory& workbench) {
    // CraftingControl.craft: la primera receta (conocida o no) que encaje con lo de la mesa; Recipe.createYield:
    // se aprende, se gastan los ingredientes y se tira Artesanía contra su dificultad (+1 si sale bien).
    std::vector<std::unique_ptr<Item>> result;
    Character* pc = party_.current();
    for (RecipeState& s : recipes_) {
        const RecipeDef& r = *s.def;
        if (!recipeCanBeCrafted(r, workbench)) continue;
        if (!s.known) {
            s.known = true;
            gui_.addHoverText("New Recipe", recipeName(r));
        }
        const ItemDef* yield = r.yields.empty() ? nullptr : data_.item(r.yields.front());
        if (!yield) return result;
        for (const std::string& id : r.componentList) workbench.deleteItem(id);
        for (const std::string& id : r.multiComponentList) {
            for (int i = 0; i < r.multiNumber; ++i) workbench.deleteItem(id);
        }
        int count = r.numberYielded;
        if (pc && testRandomVsStatic(random_, pc->currentValue("ATT_Crafting"), "ATT_Crafting", r.difficulty).success) ++count;
        std::unique_ptr<Item> item = itemFactory_.instantiate(yield->id);
        if (!item) return result;
        if (item->isStackable()) {
            item->setCount(count);
            result.push_back(std::move(item));
        } else {
            // (Rareza conservada: sin apilar salen uno más de los que tocan.)
            result.push_back(std::move(item));
            for (int i = 0; i < count; ++i) {
                if (auto extra = itemFactory_.instantiate(yield->id)) result.push_back(std::move(extra));
            }
        }
        return result;
    }
    return result;
}

void Game::mountWorkBench(MapProp& prop) {
    // DataControl.mountWorkBench: MainControl pasa a la ficha de la mesa.
    workBench_ = &prop;
}

}  // namespace skald
