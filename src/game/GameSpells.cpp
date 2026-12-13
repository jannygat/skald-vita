// Hechizos fuera de combate: la rejilla del botón 2 de la fila de acciones (OverlandState.setSpellSelectorGrid y
// updateSelectorGridInteractions) y la elección de objetivos del grupo (OverlandSpellTargeting + UIPartyEffectSelector).

#include "game/Abilities.h"
#include "game/AbilityGrid.h"
#include "game/Game.h"

namespace skald {

void Game::toggleOverlandSpellGrid() {
    // setSpellSelectorGrid: la rejilla con los hechizos que se pueden lanzar fuera de combate (la misma otra vez la
    // cierra); con candado los que ahora no se pueden.
    if (overlandSpellGrid_) {
        clearOverlandSpellGrid();
        return;
    }
    Character* c = party_.current();
    if (!c) return;
    std::vector<Image> icons;
    const Image* locked = assets_.image("images/guiicons/abilityicons/abilitylocked");
    for (const AbilityDef* a : c->nonCombatActivatedComponents(Character::Slot::Spells)) {
        if (!c->canUseAbility(*a).success && locked) icons.push_back(*locked);
        else icons.push_back(abilities::gridIcon(assets_, data_, *a));
    }
    gui_.setAbilitySelectorGrid(std::make_unique<CombatAbilityGrid>(assets_, data_, icons, 108));
    overlandSpellGrid_ = true;
}

void Game::clearOverlandSpellGrid() {
    if (!overlandSpellGrid_) return;
    gui_.setAbilitySelectorGrid(nullptr);
    overlandSpellGrid_ = false;
}

void Game::updateOverlandSpellGrid() {
    // updateSelectorGridInteractions: señalar uno pone su nombre; un clic lo elige (y se pasa a elegir objetivo si
    // se puede lanzar); clic derecho, su descripción.
    if (!overlandSpellGrid_) return;
    gui_.updateAbilitySelectorGrid();
    CombatAbilityGrid* grid = gui_.abilitySelectorGrid();
    Character* c = party_.current();
    if (!grid || !c) return;
    const Character::Slot slot = Character::Slot::Spells;
    if (grid->hoverIndex() != -1) {
        if (const AbilityDef* a = c->setNonCombatActivatedComponentByIndex(slot, grid->hoverIndex())) {
            gui_.setAbilitySelectorGridText(abilities::name(*a));
        }
    }
    if (grid->leftClickIndex() != -1) {
        if (tooltip_.active()) return;
        const AbilityDef* a = c->setNonCombatActivatedComponentByIndex(slot, grid->leftClickIndex());
        clearOverlandSpellGrid();
        if (a) {
            const ActionResult r = c->canUseAbility(*a);
            if (r.success) enterOverlandSpellTargeting();
            else addPopUpOK(r.result);
        }
    } else if (grid->rightClickIndex() != -1 && !tooltip_.active()) {
        if (const AbilityDef* a = c->setNonCombatActivatedComponentByIndex(slot, grid->rightClickIndex())) {
            addTooltip(abilities::fullDescriptionAndHeader(data_, *a));
        }
    }
}

void Game::enterOverlandSpellTargeting() {
    // OverlandSpellTargeting + SpellContainer.getOutOfCombatSpellTargetSelector: "Self" solo el que lo lanza;
    // "Melee", "Touch" y "Point", uno del grupo (empieza el primero); el resto, todo el grupo (empiezan todos).
    Character* c = party_.current();
    const AbilityDef* a = c ? c->abilitySlot(Character::Slot::Spells).current : nullptr;
    if (!a) return;
    const std::string& pattern = a->effectPattern;
    bool all = true;
    spellTargetCandidates_.clear();
    if (pattern == "Self") {
        spellTargetCandidates_.push_back(c);
        all = false;
    } else {
        spellTargetCandidates_ = party_.members;
        all = !(pattern == "Melee" || pattern == "Touch" || pattern == "Point");
    }
    std::vector<Image> portraits;
    for (Character* target : spellTargetCandidates_) {
        const PortraitInfo info = portraitInfo(*target);
        portraits.push_back(gui_.portraitImage(info.portraitPath, info.icon, info.subImage, &info.extraIcons));
    }
    state_ = State::OverlandSpellTargeting;
    gui_.setEffectSelector(portraits, all);
    gui_.setContextualButton("Cast Spell", 108);
    gui_.setActionButtons({});  // (GUIControlOverlandEffectTargeting no tiene la fila de acciones)
}

void Game::leaveOverlandSpellTargeting() {
    gui_.clearEffectSelector();
    gui_.setContextualButton("");
    spellTargetCandidates_.clear();
    state_ = State::Overland;
    updateGui();
}

void Game::updateOverlandSpellTargeting(const InputState& input) {
    // OverlandSpellTargeting.update: Esc (○) vuelve; el botón "Cast Spell" (o ✕) lo lanza a los elegidos.
    if (input.isPressed(Action::Cancel)) {
        leaveOverlandSpellTargeting();
        return;
    }
    int step = 0;  // (añadido nuestro: la cruceta cambia de objetivo en los de uno)
    if (input.isPressed(Action::Left) || input.isPressed(Action::Up)) step = -1;
    else if (input.isPressed(Action::Right) || input.isPressed(Action::Down)) step = 1;
    gui_.updateEffectSelector(step);
    const bool cast = gui_.updateContextualButton() || input.isPressed(Action::Confirm);
    if (!cast) return;
    std::vector<Character*> selected;
    for (int index : gui_.effectSelectorSelection()) {
        if (index >= 0 && index < static_cast<int>(spellTargetCandidates_.size())) selected.push_back(spellTargetCandidates_[static_cast<size_t>(index)]);
    }
    if (selected.empty()) {
        addPopUpOK("You must select at least 1 target to cast spell!");
        return;
    }
    Character* c = party_.current();
    if (c) {
        c->setOutOfCombatTargetSelection(Character::Slot::Spells, selected);
        c->castSpellOutOfCombat();
    }
    leaveOverlandSpellTargeting();
}

}  // namespace skald
