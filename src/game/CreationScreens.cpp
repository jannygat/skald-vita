#include "game/CreationScreens.h"

#include "game/Audio.h"

#include <algorithm>

#include "game/Character.h"
#include "game/CharacterSheets.h"
#include "game/DataList.h"
#include "game/Descriptions.h"
#include "game/FeatsScreen.h"
#include "game/Game.h"
#include "game/PopUps.h"
#include "game/TextSlider.h"
#include "game/TextTools.h"

namespace skald {

// ---------------------------------------------------------------------------------------------
// CreationScreen (CharacterBuilderBaseState)

const std::vector<SheetTab>& CreationScreen::steps() const {
    // setStateSelector: con un mercenario no se elige la dificultad (startWithDifficultySelector).
    static const std::vector<SheetTab> list = {SheetTab::Difficulty,   SheetTab::ClassEditor,   SheetTab::BackgroundEditor,
                                               SheetTab::StatsEditor, SheetTab::FeatsCreation, SheetTab::AppearanceEditor};
    static const std::vector<SheetTab> mercenary(list.begin() + 1, list.end());
    return game_.creationMercenary_ ? mercenary : list;
}

const std::vector<std::string>& CreationScreen::stepNames() const {
    static const std::vector<std::string> names = {"Difficulty", "Class", "Background", "Attributes", "Feats", "Appearance"};
    static const std::vector<std::string> mercenary(names.begin() + 1, names.end());
    return game_.creationMercenary_ ? mercenary : names;
}

CreationScreen::CreationScreen(Game& game, SheetTab id) : SheetScreen(game, id) {
    audio::playMusic("Merchant");  // CharacterBuilderBaseState
}

Character* CreationScreen::character() {
    // CharacterCreatorUseCase.getCharacter
    return game_.creationCharacter_ ? game_.creationCharacter_ : game_.party().mainCharacter();
}

void CreationScreen::rebuildVisual(Character& character) { game_.setupCharacterVisual(character); }

SheetScreen::Result CreationScreen::nextStep() const {
    // StateCarousel.getNextState(1): el siguiente paso (tras el último, el primero).
    const auto& list = steps();
    auto it = std::find(list.begin(), list.end(), id_);
    if (it == list.end() || ++it == list.end()) return Result::to(list.front());
    return Result::to(*it);
}

void CreationScreen::addIntroPopUp(const std::string& message) {
    gui().setSecondaryDescription(message);
    if (!game_.creationMercenary_) game_.addPopUpOK(message);  // allowPopUp (con un mercenario, no)
}

void CreationScreen::abort() {
    // exit(): la respuesta se mira en el siguiente update.
    std::shared_ptr<int> answer = abortAnswer_;
    addPopUp(std::make_unique<PopUpYesNo>(game_.assets(), game_.data(), "Are you sure you want to abort? All progress will be lost.",
                                          [answer](bool yes) { *answer = yes ? 1 : 0; }));
    numeric_ = -1;
}

void CreationScreen::handleButtons() {
    if (numeric_ == 1) abort();
}

void CreationScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    // SheetComplex.getControllerScrollableList: la lista.
    if (ui::ListButtons* list = frame_->listButtons()) list->collectScrollable(out);
}

bool CreationScreen::updateCreation(const InputState& input, Result& result) {
    // StateBase.update + GUIControl.update
    frame_->update(input);
    numeric_ = frame_->buttonPressed();
    if (*abortAnswer_ == 1) {  // popUpYesNo.resultWasPositive
        *abortAnswer_ = -1;
        result = Result{Result::Kind::AbortCreation, SheetTab::None};
        return false;
    }
    if (controller()) {  // setMouseToClosestOption* (solo con mando)
        if (input.isPressed(Action::Down)) navigate(1, 0);
        else if (input.isPressed(Action::Up)) navigate(-1, 0);
        else if (input.isPressed(Action::Right)) navigate(0, 1);
        else if (input.isPressed(Action::Left)) navigate(0, -1);
    }
    handleButtons();
    // La lista: la pulsada pasa a ser la elegida (getObjectByPageIndex) y se ve su descripción.
    const int pressed = frame_->listButtonPressed();
    if (!list_.empty() && pressed >= 0) {
        if (pressed < static_cast<int>(list_.size())) current_ = pressed;
        if (current_ >= 0) mainText_ = list_[static_cast<size_t>(current_)].description;
    }
    return true;
}

std::vector<std::string> CreationScreen::scrolledList() const {
    std::vector<std::string> names;
    for (size_t i = 0; i < list_.size() && i < 20; ++i) {
        const std::string& n = list_[i].listName;
        names.push_back(static_cast<int>(i) == current_ ? std::string(tags::kYellow) + n + tags::kClose : n);
    }
    return names;
}

void CreationScreen::setCreationButtons(const std::vector<std::string>& options) {
    std::vector<std::string> labels = options;
    labels.push_back("Abort");
    frame_->setButtons(labels);
    if (!list_.empty()) frame_->setListButtons(scrolledList());
    frame_->setHeader(sheetName());
    gui().setPrimaryHeader("Character Creation");
    frame_->setDescription(mainText_);
    const auto& list = steps();
    const int index = static_cast<int>(std::find(list.begin(), list.end(), id_) - list.begin());
    frame_->setTabs(stepNames(), index);
}

void CreationScreen::setCreationGuiData() {
    // Sin mapa, getBuffer es "" y la caja marrón conserva el texto de bienvenida del paso.
    gui().setSecondaryDescription(game_.getBuffer());
    game_.updatePortraits();
}

// ---------------------------------------------------------------------------------------------
// DifficultyScreen (DifficultySelectorState)

DifficultyScreen::DifficultyScreen(Game& game) : CreationScreen(game, SheetTab::Difficulty) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetlistextrarowbackground", controller(),
                                          SheetFrame::Layout::ExtraRow);
    frame_->setABXY();
    snapOffsetX_ = 25;  // GUIControlExtraRowList.setMouseToSelectedOption
    snapOffsetY_ = -8;
    game_.setDifficultyLevel(2);  // (sí: el original empieza la creación en "Easy")
    setData();
    setGuiData();
    addIntroPopUp("Welcome to character creation! Start by picking a DIFFICULTY for your playthrough. Difficulty can be changed during play.");
}

void DifficultyScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    // ExtraButtonRowSheetComplex.getControllerScrollableList: los botones de las dificultades.
    if (ui::UICanvasHorizontal* row = frame_->horizontalButtons()) {
        for (auto& e : row->elements()) {
            if (e->useableAsScrollableElement()) out.push_back(e.get());
        }
    }
}

void DifficultyScreen::setData() {
    // La descripción de la dificultad y la lista de lo que cambia (sin el ajuste de la propia dificultad).
    const DifficultyDef* d = game_.difficulty();
    mainText_ = d ? d->description : "Custom difficulty.";
    list_.clear();
    const DifficultyDef& values = settings().difficultyValues(game_.data());
    for (const DifficultySettingDef& s : difficultySettingDefs()) {
        std::string value;
        if (s.boolean) value = values.*(s.flag) ? "Enabled" : "Disabled";
        else value = std::to_string(values.*(s.number));
        Entry e;
        e.id = s.id;
        e.listName = std::string(s.name) + ":\t" + tags::kWhite + value + tags::kClose;  // Setting.getListName
        e.description = DataList::fullDescription(e.listName, s.description);
        list_.push_back(std::move(e));
    }
    current_ = 0;
}

SheetScreen::Result DifficultyScreen::update(const InputState& input) {
    Result result;
    if (!updateCreation(input, result)) return result;
    const int pressed = frame_->horizontalButtonPressed();
    if (pressed >= 0) {
        game_.setDifficultyLevel(pressed + 1);
        setData();
    }
    if (numeric_ == 0) {  // "Select": DataControl.settingsSave y el paso siguiente
        saveSettings(game_.data());
        return nextStep();
    }
    setGuiData();
    return Result::stay();
}

void DifficultyScreen::setGuiData() {
    setCreationGuiData();
    std::vector<std::string> names;
    for (const DifficultyDef& d : game_.data().difficulties()) names.push_back(d.title.empty() ? "Unnamed" : d.title);
    int index = game_.difficultyLevel();
    if (index > 0) --index;
    frame_->setHorizontalButtons(names, index);
    setCreationButtons({"Select"});
}

// ---------------------------------------------------------------------------------------------
// FeatureChoiceScreen (CharacterCreationClassState / CharacterCreationBackgroundState)

FeatureChoiceScreen::FeatureChoiceScreen(Game& game, SheetTab id) : CreationScreen(game, id) {
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetlistbackground", controller(), SheetFrame::Layout::List);
    frame_->setABXY();
    const GameData& data = game.data();
    const bool classes = id == SheetTab::ClassEditor;
    // GameData.getClassList / getBackgroundList: los que no están ocultos (y los Deluxe solo con la Deluxe),
    // ordenados por nombre.
    std::vector<const FeatureDef*> features;
    for (const std::string& fid : classes ? data.playerClassIds() : data.playerBackgroundIds()) {
        const FeatureDef* f = classes ? data.classDef(fid) : data.backgroundDef(fid);
        if (!f || f->hidden || std::find(features.begin(), features.end(), f) != features.end()) continue;
        if (!classes && f->deluxe && !data.isDeluxeEdition()) continue;
        features.push_back(f);
    }
    std::stable_sort(features.begin(), features.end(), [](const FeatureDef* a, const FeatureDef* b) {
        const std::string na = a->title.empty() ? a->id : a->title, nb = b->title.empty() ? b->id : b->title;
        return text::cultureLess(na, nb);
    });
    for (const FeatureDef* f : features) {
        Entry e;
        e.id = f->id;
        e.listName = f->title + (f->selectable ? "" : " [Locked]");  // CharacterFeature.getListName
        e.selectable = f->selectable;
        e.description = DataList::fullDescription(f->title, classes ? describe::characterClass(data, *f) : describe::background(data, *f));
        list_.push_back(std::move(e));
    }
    // setFirstSelectableObjectAsCurrentObject
    for (size_t i = 0; i < list_.size(); ++i) {
        if (list_[i].selectable) {
            current_ = static_cast<int>(i);
            break;
        }
    }
    if (current_ >= 0) mainText_ = list_[static_cast<size_t>(current_)].description;
    setGuiData();
    addIntroPopUp(classes ? "Next, select a CLASS for your character! Classes define a character's role in the party by adding "
                            "certain exclusive abilities."
                          : "Select a BACKGROUND for your character. BACKGROUNDS add points in skills, influence starting "
                            "conditions and narrative content.");
}

std::string FeatureChoiceScreen::sheetName() const {
    return id_ == SheetTab::ClassEditor ? "Select a Class" : "Select a Background";
}

SheetScreen::Result FeatureChoiceScreen::update(const InputState& input) {
    Result result;
    if (!updateCreation(input, result)) return result;
    if (numeric_ == 0 && current_ >= 0) {
        const Entry& chosen = list_[static_cast<size_t>(current_)];
        if (chosen.selectable) {
            Character* pc = character();
            if (pc) {
                if (id_ == SheetTab::ClassEditor) pc->addClass(chosen.id);  // addCharacterClass
                else pc->addBackground(chosen.id);                         // addCharacterBackground
            }
            return nextStep();
        }
        game_.addPopUpOK(id_ == SheetTab::ClassEditor ? "This class cannot be selected." : "This background cannot be selected.");
    }
    setGuiData();
    return Result::stay();
}

void FeatureChoiceScreen::setGuiData() {
    setCreationGuiData();
    setCreationButtons({"Continue"});
}

// ---------------------------------------------------------------------------------------------
// StatsScreen (CharacterCreationStatsState)

StatsScreen::StatsScreen(Game& game) : CreationScreen(game, SheetTab::StatsEditor) {
    resetCharacter();
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetattributeeditorbackground", controller());
    frame_->setABXY();
    auto panel = std::make_unique<CharacterSheetPanel>(game.assets(), game.data(), CharacterSheetPanel::Kind::AttributeEditor);
    panel_ = frame_->leftColumn().addNew(std::move(panel));
    frame_->root().alignElements();
    setGuiData();
    addIntroPopUp("Distribute points to your PRIMARY ATTRIBUTES and SKILLS. These go a long way towards defining your character mechanically.");
}

void StatsScreen::resetCharacter() {
    if (Character* pc = character()) {
        pc->clearAttributes(1, 1, 1, 1, 1);
        pc->resetMovementStat();
    }
    attributePoints_ = kMaxAttributePoints;
    skillPoints_ = kMaxSkillPoints;
    dirty_ = true;
}

void StatsScreen::collectControllerElements(std::vector<ui::UIElement*>& out) { panel_->collectScrollable(out); }

void StatsScreen::controllerSideways(int direction) { panel_->controllerSideways(direction); }

void StatsScreen::updatePointButtons() {
    // updateAttributePointButtons / updateSkillPointButtons (con lo pulsado en el tick anterior).
    Character* pc = character();
    if (!pc) return;
    auto apply = [&](size_t entry, int& points, int minimum) {
        EditorSheetEntry* e = panel_->editorEntry(entry);
        if (!e) return;
        if (const DataListEntry* plus = e->plusObject()) {
            if (points > 0 && pc->rank(plus->id) < kMaxRanks) {
                pc->addToRank(plus->id, 1);
                --points;
                dirty_ = true;
            }
        }
        if (const DataListEntry* minus = e->minusObject()) {
            if (pc->rank(minus->id) > minimum) {
                pc->addToRank(minus->id, -1);
                ++points;
                dirty_ = true;
            }
        }
    };
    apply(0, attributePoints_, 1);
    apply(1, skillPoints_, 0);
}

DataList StatsScreen::decorate(DataList list, int rankLimit) {
    // decorateDataList: el atributo principal de la clase en verde; "+" si tiene rangos de más y "*" si está al máximo.
    Character* pc = character();
    const std::string core = pc ? pc->coreAttributeId() : "";
    for (DataListEntry& e : list.entries()) {
        if (e.id == "HEADER" || !pc) continue;
        if (e.id == core) {
            e.name = std::string(tags::kGreenLight) + e.name + tags::kClose;
            e.body += std::string("\n\n") + tags::kGreenLight + "-Main Attribute-" + tags::kClose;
        }
        const int rank = pc->rank(e.id);
        if (rank > rankLimit) e.value += std::string(tags::kGrayLight) + (rank < kMaxRanks ? "+" : "*") + tags::kClose;
        e.compose();
    }
    return list;
}

SheetScreen::Result StatsScreen::update(const InputState& input) {
    Result result;
    if (!updateCreation(input, result)) return result;
    updatePointButtons();
    if (numeric_ == 0) {
        if (isDone()) return nextStep();
        game_.addPopUpOK("You must destribute all your attribute points before you can proceed!");
    }
    setGuiData();
    return Result::stay();
}

void StatsScreen::setGuiData() {
    setCreationGuiData();
    Character* pc = character();
    if (!pc) return;
    // Las listas solo cambian al gastar o recuperar puntos.
    const bool changed = dirty_;
    if (dirty_) {
        dirty_ = false;
        lists_ = {decorate(pc->listOfPrimaryAttributes(), 1), decorate(pc->listOfSkills(), 0), pc->listOfSecondaryAttributes(),
                  pc->listOfCombatStats(), pc->listOfDefences()};
    }
    for (size_t i = 0; i < lists_.size(); ++i) panel_->updateEntry(i, lists_[i], changed);
    if (EditorSheetEntry* e = panel_->editorEntry(0)) e->setPointValue(attributePoints_);
    if (EditorSheetEntry* e = panel_->editorEntry(1)) e->setPointValue(skillPoints_);
    mainText_ = panel_->description();  // getCurrentObjectFullDescriptionAndHeader
    setCreationButtons({"Continue"});
}

// ---------------------------------------------------------------------------------------------
// FeatsCreationScreen (CharacterCreationFeatsState)

FeatsCreationScreen::FeatsCreationScreen(Game& game) : CreationScreen(game, SheetTab::FeatsCreation) {
    Character* pc = character();
    frame_ = std::make_unique<SheetFrame>(game.assets(), game.data(), "sheetbigleftcolumn", controller());
    frame_->setABXY();
    auto tree = std::make_unique<FeatTreeView>(game.assets(), game.data());
    if (pc) tree->setData(*pc);
    tree->setWidth(frame_->leftColumn().baseWidth());
    tree->alignElements();
    tree_ = frame_->leftColumn().addNew(std::move(tree));
    frame_->root().alignElements();
    snapOffsetX_ = 8;  // GUIControlFeatBuy.setMouseToSelectedOption
    snapOffsetY_ = -8;
    if (pc) pc->updateFeatLegality();
    std::string text = "These are the Feats derived from your class. Distribute your Development Points in them to gain benefits and new Abilities.";
    const FeatureDef* cls = pc ? pc->characterClass() : nullptr;
    if (cls && (cls->archetype == "CLA_Magos" || cls->archetype == "CLA_Cleric")) {
        text += "\n\nTo gain spellcasting abilities, you must purchase ranks in the relevant (violet) Feat-tree. More spells can be "
                "learned by studying spell-tomes that you acquire as you adventure.";
    }
    game_.addPopUpOK(text);
    mainText_ = text;
    setGuiData();
}

std::string FeatsCreationScreen::sheetName() const {
    // (El original pone primero el nombre del paso y luego este; aquí directamente este.)
    const Character* pc = const_cast<FeatsCreationScreen*>(this)->character();
    return pc ? pc->name() + ": " + pc->className() + " Feats" : "";
}

void FeatsCreationScreen::collectControllerElements(std::vector<ui::UIElement*>& out) { tree_->collectScrollable(out); }

void FeatsCreationScreen::controllerSideways(int direction) {
    tree_->controllerSideways(direction);
    selection_.clear();
}

bool FeatsCreationScreen::readyToProceed() const {
    const Character* pc = const_cast<FeatsCreationScreen*>(this)->character();
    return pc && pc->developmentPoints() == 0;
}

SheetScreen::Result FeatsCreationScreen::update(const InputState& input) {
    Character* pc = character();
    if (!pc) return Result::stay();
    pc->updateFeatLegality();
    tree_->update(*pc, [this](const std::string& text) { game_.addPopUpOK(text); });
    if (terminate_) return nextStep();  // tras elegir los hechizos
    if (const Character::Feat* feat = tree_->currentFeat()) {
        if (feat != describedFeat_ || feat->totalRank() != describedRank_) {
            describedFeat_ = feat;
            describedRank_ = feat->totalRank();
            mainText_ = featFullDescription(game_, *feat);
        }
    }
    Result result;
    if (!updateCreation(input, result)) return result;
    if (numeric_ == 0) {
        if (readyToProceed()) {
            pc->finalizeFeatPurchases();
            if (!pc->spellsToLearn().empty()) {
                addSpellSelectorPopUps(game_, *pc);  // NewSpellsToLearnControl.finalize
                terminate_ = true;
            } else {
                return nextStep();
            }
        } else {
            game_.addPopUpOK("You need to distribute all your Development Points before proceeding!\n\n" +
                             std::to_string(pc->developmentPoints()) + " Development Points remaining.");
        }
    }
    setGuiData();
    imagesVersion_ = tree_->imagesVersion();
    return Result::stay();
}

void FeatsCreationScreen::setGuiData() {
    setCreationGuiData();
    setCreationButtons({readyToProceed() ? "Continue" : "..."});
    if (Character* pc = character()) tree_->setPointsText(pc->printDevelopmentPoints());
}

// ---------------------------------------------------------------------------------------------
// AppearanceScreen (CharacterCreationApperanceState)

AppearanceScreen::AppearanceScreen(Game& game) : CreationScreen(game, SheetTab::AppearanceEditor) {
    const GameData& data = game.data();
    mainText_ = "You can use this screen to customize your characters physical appearance.\n\nNote that changes made here are purely cosmetic.";
    frame_ = std::make_unique<SheetFrame>(game.assets(), data, "sheetapperanceeditorbackground", controller(),
                                          SheetFrame::Layout::Appearance);
    frame_->setPadMap(SheetFrame::PadMap::AXBY);
    // UITextSliderControl: 118 px, centrado.
    auto sliders = std::make_unique<ui::UICanvasVertical>(0, 0, 118, 0);
    sliders->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    sliders->padding.top = 0;
    sliders_ = frame_->leftColumn().addNew(std::move(sliders));
    hairStyles_ = data.playerHairStyles();
    beardStyles_ = data.playerBeardStyles();
    portraits_ = data.playerPortraits();
    auto titles = [](const std::vector<GameData::AppearanceChoice>& list) {
        std::vector<std::string> out;
        for (const auto& c : list) out.push_back(c.title);
        return out;
    };
    gender_ = addSlider("Gender", {"Male", "Female"}, "", 0);
    portrait_ = addSlider("Portrait", titles(portraits_), "Portrait", 0);
    Character* pc = character();
    if (!pc || pc->def().paperDoll) {
        hair_ = addSlider("Hair Style", titles(hairStyles_), "Style", 5);
        beard_ = addSlider("Facial Hair", titles(beardStyles_), "Style", 5);
    } else {
        game_.pending("modelos de personaje que no son muñecos por piezas (creación de personaje)");
    }
    hairColor_ = addSlider("Hair Color", data.colorIds("hair"), "Color", 7);
    skin_ = addSlider("Skin Tone", data.colorIds("skin"), "Color", 0);
    mainColor_ = addSlider("Main Color", data.colorIds("clothing"), "Color", 10);
    secondaryColor_ = addSlider("Secondary Color", data.colorIds("clothing"), "Color", 13);
    tertiaryColor_ = addSlider("Tertiary Color", data.colorIds("clothing"), "Color", 8);
    frame_->root().alignElements();
    applyAppearance();
    setGuiData();
    addIntroPopUp("Finalize your character by editing their appearance.");
}

TextSlider* AppearanceScreen::addSlider(const std::string& title, std::vector<std::string> values, const std::string& prefix, int start) {
    auto slider = std::make_unique<TextSlider>(game_.assets(), game_.data(), title, std::move(values), sliders_->baseWidth(), prefix, start);
    TextSlider* raw = sliders_->addNew(std::move(slider));
    sliderList_.push_back(raw);
    return raw;
}

void AppearanceScreen::collectControllerElements(std::vector<ui::UIElement*>& out) {
    for (TextSlider* s : sliderList_) out.push_back(s->controllerButton());
}

void AppearanceScreen::controllerSideways(int direction) {
    for (TextSlider* s : sliderList_) s->setControllerToPlus(direction > 0);
}

void AppearanceScreen::handleButtons() {
    // updateButtonPressIndex (AXBY): Continue pide el nombre (y al cerrarse empieza la partida), Randomize, Abort.
    if (numeric_ == 0) {
        Character* pc = character();
        if (!pc) return;
        PopUpName::Hooks hooks;
        Game* g = &game_;
        hooks.popUpOK = [g](const std::string& text) { g->addPopUpOK(text); };
        hooks.textInput = [g](bool on) { g->requestTextInput(on); };
        hooks.screenKeyboard = game_.screenKeyboard();
        addPopUp(std::make_unique<PopUpName>(game_.assets(), game_.data(), *pc, hooks));
        done_ = true;
    } else if (numeric_ == 1) {
        for (TextSlider* s : sliderList_) s->randomize(game_.random());
    } else if (numeric_ == 2) {
        abort();
    }
    numeric_ = -1;
}

void AppearanceScreen::applyAppearance() {
    Character* pc = character();
    if (!pc) return;
    const GameData& data = game_.data();
    CharacterLook look = pc->look();
    const bool male = gender_->value() == "Male";
    pc->setMale(male);  // setIsCharacterMale
    look.male = male;
    if (hair_ && !hairStyles_.empty()) look.hairModel = data.hairModel(hairStyles_[static_cast<size_t>(hair_->pointer())].id);
    if (beard_ && !beardStyles_.empty()) look.beardModel = data.beardModel(beardStyles_[static_cast<size_t>(beard_->pointer())].id);
    if (!portraits_.empty()) pc->setPortraitId(portraits_[static_cast<size_t>(portrait_->pointer())].id);
    look.skinColor = skin_->value();
    look.hairColor = hairColor_->value();
    look.mainColor = mainColor_->value();
    look.secondaryColor = secondaryColor_->value();
    look.tertiaryColor = tertiaryColor_->value();
    const CharacterLook& old = pc->look();
    const bool changed = old.male != look.male || old.hairModel != look.hairModel || old.beardModel != look.beardModel ||
                         old.skinColor != look.skinColor || old.hairColor != look.hairColor || old.mainColor != look.mainColor ||
                         old.secondaryColor != look.secondaryColor || old.tertiaryColor != look.tertiaryColor;
    if (changed || !pc->visual().model) {
        pc->setLook(look);
        rebuildVisual(*pc);
    }
}

SheetScreen::Result AppearanceScreen::update(const InputState& input) {
    if (done_) return Result{Result::Kind::StartGame, SheetTab::None};  // venturForth (tras poner el nombre)
    Result result;
    if (!updateCreation(input, result)) return result;
    for (TextSlider* s : sliderList_) s->update();  // textSliderControl.update
    applyAppearance();                              // (solo rehace el muñeco si algo ha cambiado)
    setGuiData();
    return Result::stay();
}

void AppearanceScreen::setGuiData() {
    setCreationGuiData();
    Character* pc = character();
    const Image* model = nullptr;
    if (pc && pc->visual().model) {
        // Character.getFixedTexture: el primer fotograma, con el arma en la mano.
        model = pc->visual().model->frame(0, true, false, true);
        if (modelKey_ != pc->visual().model.get() || modelVersion_ != pc->visual().model->version()) {
            modelKey_ = pc->visual().model.get();
            modelVersion_ = pc->visual().model->version();
            ++imagesVersion_;
        }
    }
    if (pc) {
        // Character.getPortrait: el retrato con el icono de los puntos o de subir de nivel.
        std::string icon;
        if (pc->canLevelUp()) icon = game_.mapView().animationFrame() <= 1 ? "LevelUp" : "LevelUp2";
        else if (pc->developmentPoints() != 0) icon = "LevelUp";
        const std::string path = game_.data().portraitModel(pc->portraitId());
        if (path + "|" + icon != portraitKey_) {
            portraitKey_ = path + "|" + icon;
            portraitImage_ = gui().portraitImage(path, icon);
            ++imagesVersion_;
        }
    }
    frame_->setAppearanceImages(model, &portraitImage_);
    setCreationButtons({"Continue", "Randomize"});
}

}  // namespace skald
