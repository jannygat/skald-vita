#include "game/AbilitySheets.h"

#include "game/Abilities.h"
#include "game/AbilityGrid.h"
#include "game/Character.h"
#include "game/Game.h"

namespace skald {

namespace {

// Los iconos de una lista de habilidades (getButtonData): con candado las que el personaje no puede usar.
std::vector<Image> abilityIcons(Assets& assets, const GameData& data, const Character* owner, const std::vector<const AbilityDef*>& list) {
    std::vector<Image> icons;
    const Image* locked = assets.image("images/guiicons/abilityicons/abilitylocked");
    for (const AbilityDef* a : list) {
        if (owner && !abilities::canUse(data, *owner, *a).success && locked) icons.push_back(*locked);
        else icons.push_back(abilities::gridIcon(assets, data, *a));
    }
    return icons;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// SpellsScreen

SpellsScreen::SpellsScreen(Game& game) : SheetScreen(game, SheetTab::Spells) {
    character_ = currentPC();
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetspellbookbackground", controller());
    build();
    setGuiData();
}

void SpellsScreen::build() {
    if (panel_) frame_->leftColumn().removeLastElement();
    auto panel = std::make_unique<CharacterSheetPanel>(game_.assets(), game_.data(), CharacterSheetPanel::Kind::Spells);
    panel_ = frame_->leftColumn().addNew(std::move(panel));
    spells_ = character_ ? character_->sortedSpells() : std::vector<const AbilityDef*>{};
    // UISpellbookSelectorGrid(…, 40): 11 por fila, con los iconos de cuando se abre la ficha.
    auto grid = std::make_unique<AbilityGrid>(game_.assets(), 11, AbilityGrid::Style::Sheet, 40);
    grid->setButtons(abilityIcons(game_.assets(), game_.data(), character_, spells_));
    grid_ = panel_->leftColumn().addNew(std::move(grid));
    panel_->alignElements();
    frame_->root().alignElements();
    builtFor_ = character_;
    listsOf_ = nullptr;
    current_ = nullptr;
}

SheetScreen::Result SpellsScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    if (currentPC() != character_) {
        character_ = currentPC();
        panel_->clearCurrentObject();
        current_ = nullptr;
    }
    setGuiData();
    imagesVersion_ = grid_->version();
    return Result::stay();
}

void SpellsScreen::setGuiData() {
    setBaseGuiData();
    setButtons({});
    if (!character_) return;
    // UISpellBookSheet.update: con otro personaje se rehace todo.
    if (builtFor_ != character_) build();
    const bool changed = listsOf_ != character_;
    if (changed) {
        listsOf_ = character_;
        magic_ = character_->listOfMagicAttributes();
        schools_ = character_->listOfSpellSchools();
    }
    panel_->updateEntry(0, magic_, changed);
    panel_->updateEntry(1, schools_, changed);
    // updateTier: el hechizo pulsado pasa a ser lo elegido (su descripción se calcula siempre de nuevo).
    grid_->update();
    const int clicked = grid_->leftClickIndex();
    if (clicked >= 0 && clicked < static_cast<int>(spells_.size())) current_ = spells_[static_cast<size_t>(clicked)];
    if (current_) panel_->setCurrentDescription(abilities::fullDescriptionAndHeader(game_.data(), *current_));
    frame_->setDescription(panel_->description());
    frame_->setHeader(character_->name() + ": Spell Grimoire");
}

// ---------------------------------------------------------------------------------------------
// AbilitiesScreen

AbilitiesScreen::AbilitiesScreen(Game& game) : SheetScreen(game, SheetTab::Abilities) {
    character_ = currentPC();
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetabilitiesbackground", controller());
    build();
    setGuiData();
}

void AbilitiesScreen::build() {
    if (panel_) frame_->leftColumn().removeLastElement();
    auto panel = std::make_unique<CharacterSheetPanel>(game_.assets(), game_.data(), CharacterSheetPanel::Kind::Abilities);
    panel_ = frame_->leftColumn().addNew(std::move(panel));
    sections_.clear();
    current_ = nullptr;
    builtFor_ = character_;
    if (!character_) return;
    const GameData& data = game_.data();
    const Color32 header = data.color("COL_Cyan") ? data.color("COL_Cyan")->color : Color32{117, 206, 200, 255};
    const std::pair<const char*, AbilityKind> kinds[3] = {
        {"Maneuver Abilities", AbilityKind::Maneuver}, {"Triggered Abilities", AbilityKind::Triggered}, {"Passive Bonus Abilities", AbilityKind::Passive}};
    for (const auto& kind : kinds) {
        // UIAbilitySheet.Textblock: el título en el color de las cabeceras.
        auto title = std::make_unique<ui::UITextBlock>(game_.assets(), 0, 0, 0, 8, header, data.font("FON_TinyFont"));
        title->stretchHorizontal = true;
        title->setContent(kind.first);
        title->padding.top = 2;
        title->padding.bottom = 2;
        title->setLetterShadowColor(kBlack);
        title->padding.left = 5;
        panel_->leftColumn().add(std::move(title));
        Section section;
        section.list = character_->abilitiesOfKind(kind.second);
        // UIAbilitySheetGrid(…, 42): los iconos sin mirar si se pueden usar (getButtonData(null)).
        auto grid = std::make_unique<AbilityGrid>(game_.assets(), 11, AbilityGrid::Style::Sheet, 42);
        grid->setButtons(abilityIcons(game_.assets(), data, nullptr, section.list));
        section.grid = panel_->leftColumn().addNew(std::move(grid));
        sections_.push_back(std::move(section));
    }
    panel_->alignElements();
    frame_->root().alignElements();
}

SheetScreen::Result AbilitiesScreen::update(const InputState& input) {
    Result result;
    if (!updateBase(input, result)) return result;
    if (currentPC() != character_) {
        character_ = currentPC();
        panel_->clearCurrentObject();
        current_ = nullptr;
    }
    setGuiData();
    uint64_t version = 0;
    for (const Section& s : sections_) version = version * 31 + s.grid->version();
    imagesVersion_ = version;
    return Result::stay();
}

void AbilitiesScreen::setGuiData() {
    setBaseGuiData();
    setButtons({});
    if (!character_) return;
    if (builtFor_ != character_) build();  // UIAbilitySheet.update: otro personaje
    for (Section& s : sections_) {
        s.grid->update();
        const int clicked = s.grid->leftClickIndex();
        if (clicked >= 0 && clicked < static_cast<int>(s.list.size())) current_ = s.list[static_cast<size_t>(clicked)];
    }
    if (current_) panel_->setCurrentDescription(abilities::fullDescriptionAndHeader(game_.data(), *current_));
    frame_->setDescription(panel_->description());
    frame_->setHeader(character_->name() + ": Abilities");
}

}  // namespace skald
