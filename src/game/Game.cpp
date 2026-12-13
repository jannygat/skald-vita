#include "game/Audio.h"
#include "game/Game.h"
#include "game/Abilities.h"
#include "game/Descriptions.h"

#include "game/TextStyle.h"
#include "game/TextTools.h"

#include <algorithm>
#include <chrono>

#include "core/Log.h"
#include "core/Profile.h"
#include "core/Text.h"
#include "game/Props.h"

namespace skald {

namespace {
constexpr Color32 kTitleColor{255, 255, 255, 255};

Color32 paletteColor(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}
}  // namespace

Game::Game(std::string dataRoot) : assets_(std::move(dataRoot)) {
    world_.setItemFactory(&itemFactory_);
    world_.setCharacterFactory([this](const std::string& id) { return instantiateCharacter(id); });
}

void Game::setupCharacterVisual(Character& character) {
    if (character.def().paperDoll && !data_.modelOffsets().loaded) {
        pending("tablas del modelo por piezas (data/codigo): sin ellas no se dibujan los personajes");
        return;
    }
    const CharacterLook& look = character.look();
    Character::Visual& visual = character.visual();
    visual.model = std::make_unique<CharacterModel>(assets_, data_, look);
    character.updateItemSlot();  // lo que ya lleva puesto
    if (!character.isPC() || !character.def().paperDoll) return;  // (los de los PNJ se componen al dibujarlos)
    const AnimationDef* base = data_.animation(look.baseAnimation);
    if (!base) base = data_.animation("ANI_BaseAlert");
    const AnimationDef* overland = data_.animation("ANI_IdleOverland");
    if (!base || !overland) return;
    // Compone ya los fotogramas que se usan al explorar (en las dos orientaciones): así no hay tirones la
    // primera vez que aparecen.
    for (bool facesRight : {true, false}) {
        for (int frame : base->frames) visual.model->frame(frame, facesRight, false);
        for (int frame : overland->frames) visual.model->frame(frame, facesRight, true);
    }
}

Character* Game::instantiateCharacter(const std::string& id) {
    // GameData.instantiateCharacter: los únicos solo existen una vez; los de la edición Deluxe, solo con ella.
    if (id.empty()) return nullptr;
    const CharacterDef* def = data_.character(id);
    if (!def) {
        logError("Personaje desconocido: %s", id.c_str());
        return nullptr;
    }
    if (def->deluxeEdition && !data_.isDeluxeEdition()) return nullptr;
    if (def->unique) {
        if (Character* existing = findCharacter(id)) return existing;
    }
    characters_.push_back(std::make_unique<Character>(data_, *this, *def));
    return characters_.back().get();
}

Character* Game::findCharacter(const std::string& id) {
    for (auto& c : characters_) {
        if (c->id() == id && !c->isToBeRemoved()) return c.get();
    }
    return nullptr;
}

FactionState* Game::factionState(const std::string& id) {
    for (FactionState& f : factions_) {
        if (f.def->id == id) return &f;
    }
    return nullptr;
}

void Game::makeFactionHostile(FactionState& faction) {
    // Faction.makeHostile
    if (faction.hostile || !faction.def->willGoHostile) return;
    faction.hostile = true;
    processScript(faction.def->hostileTrigger);
    gui_.addHoverText(faction.def->title, "Faction has turned HOSTILE.", true);
    logInfo("La facción %s se vuelve hostil", faction.def->title.c_str());
}

void Game::giveQuestReward(const std::string& loadout, int gold, int xp, int xpPercentage) {
    // Quest.rewardQuest: el equipo y el oro al inventario del grupo, y la experiencia a todos.
    if (party_.inventory) itemFactory_.applyLoadout(loadout, *party_.inventory);
    if (gold > 0) {
        if (party_.inventory) party_.inventory->addMoney(gold);
        addPositiveBark("+" + std::to_string(gold) + " Gold");
    }
    if (xp > 0) {
        for (Character* m : party_.members) m->addXp(xp);
    }
    if (xpPercentage > 0) {
        for (Character* m : party_.members) m->addPercentageXPToNextLevel(xpPercentage);
    }
}

void Game::refreshFactionList() {
    // FactionControl.populateFactionList: una SkaldObjectList ordenada por nombre; al crearla queda elegida la
    // última añadida (la última de los datos). Aquí se rehacen los textos con su estado actual.
    if (factionOrder_.empty() && !factions_.empty()) {
        for (const FactionState& f : factions_) factionOrder_.push_back(&f);
        std::stable_sort(factionOrder_.begin(), factionOrder_.end(), [](const FactionState* a, const FactionState* b) {
            const std::string& na = a->def->title.empty() ? a->def->id : a->def->title;
            const std::string& nb = b->def->title.empty() ? b->def->id : b->def->title;
            return text::cultureLess(na, nb);
        });
        for (size_t i = 0; i < factionOrder_.size(); ++i) {
            if (factionOrder_[i] == &factions_.back()) factionList_.current = static_cast<int>(i);
        }
    }
    factionList_.name = "Factions";
    factionList_.list = DataList();
    for (const FactionState* f : factionOrder_) {
        // Faction.getListName / getDescription
        const std::string& name = f->def->title;
        const std::string body = f->def->description + (f->hostile ? "\n\nFaction is HOSTILE!" : "\n\nFaction is NEUTRAL.");
        factionList_.list.addCustom(f->def->id, f->hostile ? name + " [Hostile]" : name, DataList::fullDescription(name, body));
    }
}

void Game::conferAbilitiesToMainCharacter(const std::vector<std::string>& abilityIds) {
    if (Character* main = party_.mainCharacter()) main->addAbilities(abilityIds);
}

int Game::mainCharacterLevel() {
    Character* main = party_.mainCharacter();
    return main ? main->level() : 1;
}

void Game::addPremadeCharacters() {
    Character* main = instantiateCharacter("CHA_Main");
    if (!main) return;
    main->setMainCharacter(true);
    main->setPC(true);
    // Sin creación de personaje todavía: el primer retrato que esta ofrece (APE_PortraitAMale1).
    if (main->portraitId().empty()) main->setPortraitId("APE_PortraitAMale1");
    setupCharacterVisual(*main);
    logInfo("Protagonista: %s, nivel %d, %s %s (%s); vitalidad %d, heridas %d, magia %d", main->name().c_str(), main->level(),
            main->race() ? main->race()->title.c_str() : "?", main->characterClass() ? main->characterClass()->title.c_str() : "?",
            main->background() ? main->background()->title.c_str() : "?", main->maxVitality(), main->maxWounds(),
            main->maxAttunement());
    party_.addAndSetAsMainParty(main);
    party_.mergeInventory(itemFactory_);
    party_.currentIndex = 0;
    if (Inventory* inv = party_.inventory.get()) {
        logInfo("Inventario inicial: %s", inv->printCountList().c_str());
    }
}

void Game::recruit(Character* c, bool levelToCharacter) {
    if (!c) return;
    if (c->isUnique() && party_.contains(c->id())) {
        logInfo("No se puede añadir %s: ya está en el grupo", c->id().c_str());
        return;
    }
    // c.getMapTile()?.clearParty(): sale de su casilla (un mercenario contratado sigue en ella).
    if (!c->mapId().empty()) {
        if (Map* m = world_.map(c->mapId()); m && m->partyRaw(c->tileX(), c->tileY()) != &party_) m->clearParty(c->tileX(), c->tileY());
    }
    if (Character* main = party_.mainCharacter(); main && levelToCharacter) {
        if (c->level() < main->level()) c->addLevelDontLevelUp(main->level() - c->level());
    }
    if (!party_.canFitMoreMembers()) {
        addPopUpOK("There cannot be more than 6 characters in the active party.\n\nThis character is sent to the camp.");
        c->clearTilePosition();  // SideBench.add
        if (std::find(sideBench_.begin(), sideBench_.end(), c) == sideBench_.end()) sideBench_.push_back(c);
        return;
    }
    c->setPC(true);
    setDescription("You add " + c->name() + " to your party.");  // setPC(true) (getFullNameUpper)
    setupCharacterVisual(*c);
    party_.addAndSetAsMainParty(c);  // el que lleva el grupo no cambia
    party_.mergeInventory(itemFactory_);
    audio::playSound("Fanfare7");
}

Character* Game::removeFromParty(Character* c) {
    auto it = std::find(party_.members.begin(), party_.members.end(), c);
    if (!c || it == party_.members.end()) return c;
    c->clearParty();
    c->clearTilePosition();
    party_.members.erase(it);
    party_.currentIndex = 0;  // removeCurrentObject -> setNextObject(1): el primero de la lista
    return c;
}

void Game::purgeNPCs() {
    // Party.setMainCharacter (el protagonista, revivido, lleva el grupo) y fuera los demás.
    if (party_.members.empty()) return;
    Character* keep = party_.mainCharacter();
    if (keep) keep->resurrect();
    else keep = party_.current();  // (setNextLiveCharacter)
    std::vector<Character*> others;
    for (Character* m : party_.members) {
        if (m != keep) others.push_back(m);
    }
    for (Character* c : others) removeFromParty(c);
}

void Game::runScriptAs(Character& character, const std::string& script) {
    if (script.empty()) return;
    ScriptCaller caller;
    caller.character = &character;
    script::processString(*this, script, &caller);
}

void Game::bark(Character& character, const std::string& text, BarkKind kind, int delay) {
    // BarkControl: colores de cada tipo (el borde negro es igual para todos).
    const Font& font = data_.font("FON_TinyFont");
    switch (kind) {
        case BarkKind::Vocal: character.barks().addVocal(assets_, font, text, paletteColor(data_, "COL_White", kTitleColor)); break;
        case BarkKind::Positive: character.barks().add(assets_, font, text, paletteColor(data_, "COL_Yellow", kTitleColor), delay); break;
        case BarkKind::Negative: character.barks().add(assets_, font, text, paletteColor(data_, "COL_RedLight", kTitleColor), delay); break;
        case BarkKind::Info: character.barks().add(assets_, font, text, paletteColor(data_, "COL_White", kTitleColor), delay); break;
    }
}

PortraitInfo Game::portraitInfo(const Character& character) {
    // PortraitTools: retrato, barras, icono de subir de nivel y los de los estados.
    auto fraction = [](int value, int max) { return max == 0 ? 1.0f : static_cast<float>(value) / static_cast<float>(max); };
    const Character* member = &character;
    PortraitInfo info;
    info.portraitPath = data_.portraitModel(member->portraitId());
    info.vitality = fraction(member->vitality(), member->maxVitality());
    info.wounds = fraction(member->wounds(), member->maxWounds());
    info.attunement = fraction(member->attunement(), member->maxAttunement());
    // Character.getLevelUpIcon: fijo si quedan puntos de desarrollo; parpadea si puede subir de nivel.
    if (member->canLevelUp()) info.icon = mapView_.animationFrame() <= 1 ? "LevelUp" : "LevelUp2";
    else if (member->developmentPoints() != 0) info.icon = "LevelUp";
    // Character.getPortrait: la cara según su estado, los iconos de sus estados y el de la recarga.
    bool negative = false;
    for (const ConditionDef* c : member->conditions()) {
        if (!c->isAdvantage) negative = true;
        const std::string model = !c->modelPath.empty() ? c->modelPath : (c->isAdvantage ? "GenericPositive" : "GenericNegative");
        if (std::find(info.extraIcons.begin(), info.extraIcons.end(), model) == info.extraIcons.end()) info.extraIcons.push_back(model);
    }
    if (member->cooldown() > 0) info.extraIcons.push_back("Cooldown" + std::to_string(std::min(member->cooldown(), 4)));
    if (member->isDead()) info.subImage = 4;
    else if (member->isBloodied()) info.subImage = 1;
    else if (member->isAsleep()) info.subImage = 2;
    else if (negative) info.subImage = 3;
    return info;
}

void Game::updatePortraits() {
    // PortraitTools.makePortraitList con los personajes del grupo (vitalidad, heridas y magia reales).
    std::vector<PortraitInfo> list;
    for (const auto& member : party_.members) list.push_back(portraitInfo(*member));
    bool same = list.size() == shownPortraits_.size() && shownPortraitCurrent_ == party_.currentIndex;
    for (size_t i = 0; same && i < list.size(); ++i) {
        same = list[i].portraitPath == shownPortraits_[i].portraitPath && list[i].vitality == shownPortraits_[i].vitality &&
               list[i].wounds == shownPortraits_[i].wounds && list[i].attunement == shownPortraits_[i].attunement &&
               list[i].icon == shownPortraits_[i].icon && list[i].subImage == shownPortraits_[i].subImage &&
               list[i].extraIcons == shownPortraits_[i].extraIcons;
    }
    if (same) return;
    gui_.setPortraits(list, party_.currentIndex);
    shownPortraits_ = std::move(list);
    shownPortraitCurrent_ = party_.currentIndex;
}

bool Game::init(StartMode mode) {
    if (!initCommon()) return false;
    if (mode == StartMode::Splash || mode == StartMode::Title) {
        // MainControl.start (GameStartSplashState) o MainControl.restartGame (IntroSplash).
        animateMenuLogo_ = mode == StartMode::Splash;
        enterMenu(mode == StartMode::Splash ? MenuKind::Splash : MenuKind::PreIntro);
        return true;
    }
    if (mode == StartMode::CharacterCreation) {
        beginCharacterCreation();
        return party_.current() != nullptr;
    }
    addPremadeCharacters();
    if (!party_.current()) return false;
    updatePortraits();
    return setStartingData(mode == StartMode::Intro);
}

bool Game::initCommon() {
    // Lo común a una partida nueva y a una cargada: datos, colores, calendario, variables, facciones, sucesos,
    // misiones, diario y logros como al empezar.
    if (!data_.load(assets_)) return false;
    gui_.setPopUps(&popUps_);
    buildTooltipCategories();
    textstyle::applyToInterface(data_);  // los ajustes de letra (necesitan los colores de los datos)
    setRecipeLookup([this](const std::string& id) { return recipesContainingIngredient(id); });  // "Used in: ..."
    gui_.applyTextStyle();
    mapView_.setData(&data_);
    // Colores C64 de las partículas (ParticleSystem)
    auto color = [&](const char* id, Color32& out) {
        if (const ColorDef* c = data_.color(id)) out = c->color;
    };
    color("COL_White", effectColors_.white);
    color("COL_Red", effectColors_.red);
    color("COL_RedLight", effectColors_.redLight);
    color("COL_Yellow", effectColors_.yellow);
    color("COL_Cyan", effectColors_.cyan);
    color("COL_Blue", effectColors_.blue);
    color("COL_BlueLight", effectColors_.blueLight);
    color("COL_Violet", effectColors_.violet);
    color("COL_GreenLight", effectColors_.greenLight);
    color("COL_Black", effectColors_.black);
    color("COL_Green", effectColors_.green);
    color("COL_Gray", effectColors_.gray);
    color("COL_GrayDark", effectColors_.grayDark);
    color("COL_GrayLight", effectColors_.grayLight);
    color("COL_Brown", effectColors_.brown);
    color("COL_BrownLight", effectColors_.brownLight);
    mapView_.setEffectColors(&effectColors_);
    gui_.setTooltip(&tooltip_);
    ui::setClickSound([] { audio::playButtonClick(); });  // UIElement: un clic sobre cualquier elemento
    // Partida nueva: calendario, variables y el protagonista.
    calendar_.setNewGame();
    for (const auto& v : data_.variables()) variables_[v.first] = v.second;
    // FactionControl.populateFactionList
    factions_.clear();
    factions_.reserve(data_.factions().size());  // (los personajes guardan punteros a ellas)
    for (const FactionDef& f : data_.factions()) factions_.push_back(FactionState{&f, false});
    resetEvents();
    resetRecipes();
    quests_ = std::make_unique<QuestControl>(data_, *this);
    journal_ = std::make_unique<Journal>(data_, *this);
    achievements_ = std::make_unique<Achievements>(data_, *this);
    if (!data_.mapMeta(data_.startingMap())) {
        logError("No existe el mapa inicial %s", data_.startingMap().c_str());
        return false;
    }
    return true;
}

bool Game::setStartingData(bool trigger) {
    // DataControl.setStartingData
    if (!mountMap(data_.startingMap())) return false;
    moveOverland(0, 0);
    if (trigger) processScript(data_.startingTrigger());
    setDescription("The adventure begins!");
    return true;
}

void Game::beginCharacterCreation() {
    // IntroMenuState.beginCharacterCreations: addPremadeCharacters + editCurrentCharacterAsMain
    // (CharacterCreatorUseCase: clearAllCharacterData) y DifficultySelector.
    party_.members.clear();
    party_.inventory.reset();
    party_.currentIndex = 0;
    characters_.clear();  // (aún no hay mapas: nadie más apunta a ellos)
    addPremadeCharacters();
    if (Character* pc = party_.current()) pc->clearAllCharacterData();
    creationCharacter_ = party_.current();  // CharacterCreatorUseCaseMain
    creationMercenary_ = false;
    shownPortraits_.clear();
    shownPortraitCurrent_ = -1;
    updatePortraits();
    enterSheetState(SheetTab::Difficulty);
}

// ---------------------------------------------------------------------------------------------
// Cambios de mapa

bool Game::mountMap(const std::string& mapId, bool fireTriggers) {
    party_.clearNavigationCourse();
    const auto loadStart = std::chrono::steady_clock::now();
    Map* next = world_.map(mapId);
    const auto loadMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - loadStart);
    if (!next) {
        logError("No se puede entrar en el mapa '%s'", mapId.c_str());
        return false;
    }
    if (fireTriggers && map_ && map_->meta()) {  // Map.clearMapUpkeep -> fireLeaveTriggers
        const MapMeta& old = *map_->meta();
        if (map_->firstTimeLeavePending() && !old.firstTimeLeaveTrigger.empty()) {
            map_->clearFirstTimeLeave();
            processScript(old.firstTimeLeaveTrigger);
        } else {
            processScript(old.leaveTrigger);
        }
    }
    if (map_) {
        // (No está en el original.) Los muñecos ya compuestos de los PNJ del mapa que se deja se liberan: si no,
        // la memoria crecería con cada lugar visitado. Se vuelven a componer al dibujarlos si se regresa.
        for (auto& owned : characters_) {
            if (!owned->isPC() && owned->mapId() == map_->id()) owned->visual().model.reset();
        }
        deleteMapInstancesOnLeave();      // deleteAllOnLeave: MapTileGrid.clearInstancesAndDelete
        map_->clearCharacterInstances();  // MapTileGrid.clearInstances
    }
    party_.clearInteractParty();
    map_ = next;
    logInfo("Entrando en %s (%u mapas cargados; carga %u ms)", mapId.c_str(),
            static_cast<unsigned>(world_.loadedCount()), static_cast<unsigned>(loadMs.count()));

    // Map.mountMapUpkeep
    map_->setPlayerParty(&party_, &random_);
    populateMap();
    prefetchCharacterImages();
    mapView_.resetForNewMap();  // incluye setCurtain
    party_.setTilePosition(map_->partyX(), map_->partyY(), map_->id());
    party_.snapToGrid();
    setTargetTile(map_->partyX(), map_->partyY());
    setPositionTeleport(map_->partyX(), map_->partyY());
    setPosition();
    if (const MapMeta* meta = map_->meta(); meta && fireTriggers) {  // fireEnterTriggers
        if (map_->firstTimeEnterPending() && !meta->firstTimeEnterTrigger.empty()) {
            map_->clearFirstTimeEnter();
            processScript(meta->firstTimeEnterTrigger);
        } else {
            processScript(meta->enterTrigger);
        }
    }
    mapView_.clearOverlays();
    partiallyResetEventCounters();  // DataControl.mountMapDirect
    if (const VehicleDef* v = map_->takeVehicle(map_->partyX(), map_->partyY())) party_.vehicle = v;  // (y el barco)
    audio::playMusic(map_->meta() ? map_->meta()->musicPath : "");  // DataControl.mountMapDirect (vacía: sigue la que suena)
    return true;
}

bool Game::gotoMap(const std::string& mapId, int x, int y) {
    if (!mountMap(mapId)) return false;
    gotoPoint(x, y);
    return true;
}

void Game::transposeToMap(const std::string& mapId) {
    const int x = map_->partyX(), y = map_->partyY();
    if (!mountMap(mapId)) return;
    setPositionTeleport(x, y);
}

void Game::ascend() {
    autoSaveOnEnterMap();
    transposeToMap(map_->meta() ? map_->meta()->mapAboveId : "");
}

void Game::descend() {
    autoSaveOnEnterMap();
    transposeToMap(map_->meta() ? map_->meta()->mapBelowId : "");
}

void Game::autoSaveOnEnterMap() {
    // GlobalSettings: "Enter Map Auto Save" (activado por defecto)
    if (settings().gameplay.autoSaveOnEnterMap) saveGame("Auto_Save");
}

void Game::mountMapFromTile() {
    const MapProp* prop = map_->propAt(targetX_, targetY_);
    if (!prop || prop->data->warpMap.empty()) return;
    autoSaveOnEnterMap();
    const MapMeta* meta = data_.mapMeta(prop->data->warpMap);
    if (!meta) {
        logError("Mapa anidado desconocido: %s", prop->data->warpMap.c_str());
        return;
    }
    if (meta->enterPrompt) {
        // Escena "Enter / Leave" con el nombre, la descripción y la imagen del lugar.
        SceneNode node;
        node.name = meta->title;
        node.description = meta->description;
        node.imagePath = meta->imagePath;
        node.noImage = meta->imagePath.empty();
        SceneNode::Exit enter;
        enter.option = "Enter";
        enter.target = "{clearScene}";
        enter.exitTrigger = "{gotoMap|" + meta->id + ";" + std::to_string(meta->startX) + ";" + std::to_string(meta->startY) + "}";
        SceneNode::Exit leave;
        leave.option = "Leave";
        leave.target = "{clearScene}";
        node.exits = {enter, leave};
        setScene(std::move(node));
    } else {
        gotoMap(meta->id, meta->startX, meta->startY);
    }
}

// ---------------------------------------------------------------------------------------------
// Posición

void Game::setPosition() {
    // Map.setPosition(): lo mismo que dar un paso a la misma casilla (los PNJ también se mueven).
    setPosition(map_->partyX(), map_->partyY());
}

void Game::placePlayerParty(int x, int y) {
    // Map.setPositionDirect: el grupo deja su casilla y ocupa la nueva (y sus personajes pasan a estar en ella).
    const int oldX = map_->partyX(), oldY = map_->partyY();
    if (map_->partyRaw(oldX, oldY) == &party_) map_->clearParty(oldX, oldY);
    map_->setPartyPosition(x, y);  // MapTileGrid.setTilePosition
    map_->setParty(x, y, &party_);
}

void Game::setPosition(int x, int y) {
    // Map.setPosition(x, y): setPositionDirect, moveNPC, updateDrawLogic y getAllVisibleNPCs.
    if (!map_->isValid(x, y)) return;
    const int dx = x - map_->partyX(), dy = y - map_->partyY();
    placePlayerParty(x, y);
    mapView_.onPartyMoved(dx, dy, x, y);  // (con la zona muerta de la cámara)
    map_->setViewport(mapView_.viewportX(), mapView_.viewportY());
    map_->moveNPC();
    int cx = 0, cy = 0;
    if (map_->takeContactTarget(cx, cy)) setTargetTile(cx, cy);
    mapView_.refresh(*map_, party_);  // updateDrawLogic
    map_->getAllVisibleNPCs(true);
}

void Game::populateMap() {
    // Map.populateMap: los personajes del registro que están en este mapa pasan a sus casillas.
    for (auto& owned : characters_) {
        Character* c = owned.get();
        if (c->isToBeRemoved() || c->mapId() != map_->id()) continue;
        const int x = c->tileX(), y = c->tileY();
        if (!map_->isValid(x, y) || party_.contains(c->id())) continue;
        if (map_->party(x, y)) {
            map_->placeCharacterCloseToPoint(x, y, c);
            continue;
        }
        map_->addCharacter(x, y, c);
        if (Party* p = map_->partyRaw(x, y)) p->snapToGrid();
    }
}

void Game::prefetchCharacterImages() {
    // (No está en el original.) Lee ya, mientras se cambia de mapa, las imágenes de las piezas de los personajes
    // del mapa: si no, se leerían de la tarjeta de memoria la primera vez que cada uno aparece en pantalla, con un
    // tirón en mitad del paseo (en los pueblos hay 60 personajes). Para ello se compone un fotograma con un modelo
    // provisional: el del personaje se sigue creando al dibujarlo por primera vez, con su aspecto de ese momento.
    if (!map_) return;
    for (auto& owned : characters_) {
        Character& c = *owned;
        if (c.isToBeRemoved() || c.mapId() != map_->id() || c.visual().model) continue;
        if (c.def().paperDoll && !data_.modelOffsets().loaded) continue;
        CharacterModel model(assets_, data_, c.look());
        model.setEquipment(c.modelEquipment());
        const AnimationDef* base = data_.animation(c.look().baseAnimation);
        model.frame(base && !base->frames.empty() ? base->frames.front() : 0, true, false);
    }
}

void Game::setPositionTeleport(int x, int y) {
    if (!map_->isValid(x, y)) return;
    int openX = x, openY = y;
    if (!map_->closestOpenTile(x, y, openX, openY)) {
        logError("No hay casilla libre cerca de %d,%d en %s", x, y, map_->id().c_str());
        openX = x;
        openY = y;
    }
    placePlayerParty(openX, openY);
    mapView_.center(openX, openY);  // centerViewPort
    map_->setViewport(mapView_.viewportX(), mapView_.viewportY());
    party_.snapToGrid();
    // Map.setPositionTeleport llama dos veces a updateDrawLogic (la segunda ya con la luz de la primera).
    mapView_.refresh(*map_, party_);
    mapView_.refresh(*map_, party_);
}

void Game::gotoPoint(int x, int y) {
    mapView_.stopScroll();  // prepareToSnapMove
    party_.snapToGrid();
    setOverland(x, y);
    mapView_.stopScroll();
    party_.snapToGrid();
    setPosition();
}

// ---------------------------------------------------------------------------------------------
// Movimiento e interacción

void Game::moveOverland(int dx, int dy, bool bump) {
    if (dy > 0 && dx == 0) party_.setFacing(Party::North);
    else if (dy < 0 && dx == 0) party_.setFacing(Party::South);
    else if (dx > 0 && dy == 0) party_.setFacing(Party::East);
    else if (dx < 0 && dy == 0) party_.setFacing(Party::West);
    setOverland(party_.tileX() + dx, party_.tileY() + dy, bump);
}

std::string Game::interactWithVehicle() {
    // DataControl.interactWithVehicle: el barco se queda atracado y se entra en su cubierta.
    if (!party_.vehicle) {
        logError("No vehicle is set!");
        return "No vehicle is set!";
    }
    const std::string nested = party_.vehicle->nestedMap;
    if (!nested.empty()) {
        map_->setVehicle(party_.tileX(), party_.tileY(), party_.vehicle);
        party_.vehicle = nullptr;
        mountMap(nested);
    }
    return "Mounting Map Id: " + nested;
}

std::string Game::inspectDescription(int x, int y) {
    // MapTile.getInspectDescription
    if (!map_->isValid(x, y) || !map_->state(x, y).spotted) return "";
    if (Party* p = map_->party(x, y)) return p->members.empty() ? "No one is here!" : p->current()->inspectDescription();
    std::string text;
    const MapProp* prop = map_->propAt(x, y);
    std::string propText;  // Prop.getInspectDescription: su nombre y, si es de una facción, "[Owned: …]"
    if (prop) {
        propText = props::name(*prop);
        if (prop->data->illegal && !prop->data->faction.empty() && data_.faction(prop->data->faction)) {
            propText += "\n\n[Owned: " + data_.factionName(prop->data->faction) + "]";
        }
    }
    if (const VehicleDef* v = map_->vehicleAt(x, y)) text = v->title.empty() ? std::string("A Ship") : v->title;
    else if (!propText.empty()) text = propText;
    else text = processScript(map_->tileName(x, y));
    std::string out = text.empty() ? "" : "You see: " + text + ".";
    if (!settings().gameplay.stealthInfo) return out;
    if (!out.empty()) out += "\n\n";
    char light[32];  // getLightLevel().ToString() recortado a 4 caracteres
    std::snprintf(light, sizeof(light), "%.7g", static_cast<double>(map_->state(x, y).light.level()));
    std::string lightText = light;
    if (lightText.size() > 4) lightText.resize(4);
    out += text::nameValuePair("Position", std::to_string(x) + "/" + std::to_string(y)) + "\n";
    out += text::nameValuePair("Light Lvl.", lightText) + "\n";
    return out + text::nameValuePair("Stealth", text::plusMinus(map_->stealthBonus(x, y)));
}

void Game::mouseTileDescriptionToolTip() {
    // Map.getMouseTileDescriptionToolTip: ToolTipPrinter.setToolTipWithRules con la descripción, si la hay.
    if (map_->mouseX() < 0) return;
    const std::string text = inspectDescription(map_->mouseX(), map_->mouseY());
    if (!text.empty()) addTooltip(text);
}

std::string Game::shortInspectDescription(int x, int y) const {
    if (const VehicleDef* v = map_->vehicleAt(x, y)) return "You see: " + (v->title.empty() ? std::string("A Ship") : v->title);
    const MapProp* prop = map_->propAt(x, y);
    if (!prop) return "";
    const std::string& name = props::name(*prop);
    return name.empty() ? "" : "You see: " + name;
}

void Game::bumpToTile() {
    // DataControl.bumpToTile: el personaje actual amaga un cuarto del camino hacia la casilla.
    if (Character* pc = party_.current()) pc->setPixelTargetInterpolated(targetX_ * 16, targetY_ * 16, 2.0f, 0.25f);
    audio::playBumpSound();
}

bool Game::setOverland(int targetX, int targetY, bool bump) {
    if (!party_.navigationCourseHasNodes()) map_->setExamineTile(-1, -1);
    if (!mapView_.isScrollReady()) return false;
    if (Character* pc = party_.current(); pc && pc->isDead()) {
        bark(*pc, "Unconscious", BarkKind::Negative);
        setDescription(pc->name() + " is not conscious.\nYou must select a conscious character to act!");
        party_.clearNavigationCourse();
        return false;
    }
    if (targetX == -1 && targetY == -1) {  // quedarse quieto: pasa el tiempo y se recalcula todo
        updateMapTime();
        setPosition();
        party_.clearNavigationCourse();
        return false;
    }
    setDescription("");
    if (!map_->isValid(targetX, targetY)) {
        party_.clearNavigationCourse();
        const std::string exitId = map_->exitByEdge(targetX, targetY);
        if (!exitId.empty()) {  // mountMapEdgePrompt
            mountMap(exitId);
            return true;
        }
        appendDescription("You can't go that way!");
        return false;
    }
    bool sameTarget = false;  // segundo choque contra la misma casilla
    if (bump) {
        if (targetX_ == targetX && targetY_ == targetY) sameTarget = true;
        else setTargetTile(targetX, targetY);
    } else {
        sameTarget = true;
        setTargetTile(targetX, targetY);
    }
    if (MapProp* prop = map_->propAt(targetX, targetY)) processScript(prop->data->tryEnterTrigger, prop);

    if (!map_->isPassable(targetX, targetY)) {
        party_.clearNavigationCourse();
        map_->setExamineTile(targetX, targetY);
        if (!sameTarget) appendDescription(shortInspectDescription(targetX, targetY));
        setPosition();
        if (map_->isWater(party_.tileX(), party_.tileY())) return false;
        if (sameTarget) bumpToTile();
        updateMapTime();
        const MapProp* prop = map_->propAt(targetX, targetY);
        if (prop && !prop->data->warpMap.empty()) {  // MapTile.getNestedMapId (PropWarp.map)
            mountMapFromTile();
            return false;
        }
        if (sameTarget && prop && props::isInteractive(*prop)) verbTrigger();
        return false;
    }
    // Un PNJ en la casilla: si es hostil, combate; si no, hablar con él.
    if (Party* other = map_->party(targetX, targetY); other && !other->isPC()) {
        party_.clearNavigationCourse();
        if (other->isHostile()) {
            launchCombat();
        } else {
            mountInteractParty(other);
            setDescription(terrainDescription());
        }
        return false;
    }
    if (map_->isWater(targetX, targetY)) {
        if (map_->vehicleAt(targetX, targetY)) {  // un barco atracado: se embarca
            if (party_.vehicle) {
                party_.clearNavigationCourse();
                setDescription("You encounter another ship!");
                return false;
            }
            party_.vehicle = map_->takeVehicle(targetX, targetY);
            setDescription("You board a ship!");
        } else if (!party_.vehicle) {
            setDescription("Water blocks your path!");
            party_.clearNavigationCourse();
            if (sameTarget) bumpToTile();
            return false;
        }
    } else if (party_.vehicle) {  // tierra: el barco se queda atracado donde estaba el grupo
        map_->setVehicle(party_.tileX(), party_.tileY(), party_.vehicle);
        party_.vehicle = nullptr;
        setDescription("You make landfall!");
    }

    setPosition(targetX, targetY);
    // MapTile.setVisited: scripts del prop de la casilla (disparadores) al pisarla.
    TileState& tile = map_->state(targetX, targetY);
    if (MapProp* prop = map_->propAt(targetX, targetY)) {
        if (!tile.visited) processScript(prop->data->firstTimeTrigger, prop);
        processScript(prop->data->enterTrigger, prop);
    }
    tile.visited = true;
    updateMapTime();
    setDescription(terrainDescription());
    if (Party* other = map_->party(targetX, targetY); other && !other->isPC() && !other->isHostile()) {
        mountInteractParty(other);
        setDescription(terrainDescription());
        return false;
    }
    triggerEvent();
    map_->playMoveSound(map_->partyX(), map_->partyY());  // currentTile.playMoveSound
    return true;
}

void Game::verbTrigger() {
    MapProp* prop = map_->propAt(targetX_, targetY_);
    if (itemsOnGround() || (prop && prop->data->container)) mountContainer();
    if (!prop || !props::isInteractive(*prop)) {
        if (!containerInventory_) wait();
        return;
    }
    props::interact(*this, *prop);  // MapTile.processVerbTrigger
    setOverland(-1, -1);
}

void Game::passRound() {
    setOverland(-1, -1);
    setDescription("You wait a short while.\n");
}

void Game::wait() {
    passRound();
    addVocalBark("...");
}

// ---------------------------------------------------------------------------------------------
// Mensajes

void Game::appendDescription(const std::string& text) {
    if (text.empty()) return;
    if (!description_.empty() && description_.back() != '\n') description_ += "\n";
    description_ += text;
}

void Game::addVocalBark(const std::string& text) {
    // DataControl.addVocalBark -> el personaje que lleva el grupo.
    if (Character* pc = party_.current()) bark(*pc, text, BarkKind::Vocal);
}

void Game::addPositiveBark(const std::string& text) {
    if (Character* pc = party_.current()) bark(*pc, text, BarkKind::Positive);
}

std::string Game::processScript(const std::string& script, MapProp* callerProp) {
    if (script.empty()) return "";
    prof::Scope profile(prof::Script);
    ScriptCaller caller;
    caller.prop = callerProp;
    return script::processString(*this, script, &caller);
}

std::string Game::scriptVariable(const std::string& name) {
    auto it = variables_.find(name);
    return it == variables_.end() ? "" : it->second;
}

const std::string& Game::getDescription() {
    if (description_.empty()) description_ = getBuffer();
    return description_;
}

std::string Game::getBuffer() const {
    // DataControl.getBuffer: hora y día, posición, tiempo atmosférico y momento del día.
    if (!map_) return "";
    std::string text = "\n" + calendar_.printDayTimeFormatted() + "\n";
    text += formatNameValueYellow("X Pos.:", std::to_string(map_->partyX())) + "\n";
    text += formatNameValueYellow("Y Pos.:", std::to_string(map_->partyY()));
    text += "\n\n " + map_->weatherDescription() + "\n " + calendar_.dayTimeString();
    return text;
}

std::string Game::terrainDescription() {
    // DataControl.getTerrainDesc: la descripción de la casilla (su prop o su casilla de información) o el resumen.
    std::string text;
    const MapProp* prop = map_->propAt(targetX_, targetY_);
    if (prop && !prop->data->description.empty()) text = prop->data->description;
    else text = processScript(map_->tileDescription(targetX_, targetY_));
    if (itemsOnGround()) {
        if (const Inventory* inv = map_->existingTileInventory(targetX_, targetY_)) text = "Items in tile: \n" + inv->printCountList();
    }
    // (El modo sigilo: con las habilidades.)
    if (text.empty()) text = getBuffer();
    return text;
}

void Game::updateMapTime() {
    // Map.getTravelTimeInSeconds: 15 minutos por paso en el mapa del mundo, 6 segundos en los demás.
    calendar_.addSeconds(map_->meta() && map_->meta()->overland ? 900 : 6);
}

MapProp* Game::currentProp() { return map_->propAt(targetX_, targetY_); }

void Game::pending(const std::string& what) {
    if (std::find(pendingLogged_.begin(), pendingLogged_.end(), what) != pendingLogged_.end()) return;
    pendingLogged_.push_back(what);
    logInfo("Pendiente: %s", what.c_str());
}

bool Game::hasItem(const std::string& itemId) const {
    return !itemId.empty() && party_.inventory && party_.inventory->contains(itemId);
}

bool Game::itemsOnGround() const {
    const int x = map_->partyX(), y = map_->partyY();
    if (x != targetX_ || y != targetY_) return false;
    const Inventory* inv = map_->existingTileInventory(x, y);
    return inv && !inv->empty();
}

void Game::mountContainer() {
    // Solo si no hay prop, no es "cerrable" o está listo (sin cerradura y a la vista: PropLockable.readyToMount).
    MapProp* prop = map_->propAt(targetX_, targetY_);
    if (prop && prop->data->lockable && (prop->locked || prop->hidden)) return;
    Inventory* inv = map_->tileInventory(targetX_, targetY_);
    if (!inv) return;
    PopUpLoot::Actions actions;
    actions.lootAll = [this] { getAllItemsInTargetTile(); };
    actions.openContainer = [this](Inventory& inventory) { containerInventory_ = &inventory; };  // gotoContainerState
    actions.take = [this](std::unique_ptr<Item> item) {
        if (party_.inventory && item) party_.inventory->addItem(std::move(item));
    };
    popUps_.add(std::make_unique<PopUpLoot>(assets_, data_, *inv, prop ? props::name(*prop) : std::string(),
                                            party_.mainCharacter(), std::move(actions)));
    gui_.markDirty();
}

void Game::getAllItemsInTargetTile() {
    Inventory* inv = map_->existingTileInventory(targetX_, targetY_);
    if (!inv || inv->empty()) {
        setDescription("There is nothing here.");
        return;
    }
    setDescription("Picked up:\n" + inv->printCountList());
    addPositiveBark(inv->pickedUpBark());
    if (Character* pc = party_.current(); pc && pc->inventory()) pc->inventory()->transferInventory(*inv);
    audio::playDefaultInventorySound();
}

Inventory* Game::containerScreenInventory() {
    if (containerInventory_) return containerInventory_;
    return map_ ? map_->tileInventory(map_->partyX(), map_->partyY()) : nullptr;
}

void Game::dropItem(bool stack) {
    Inventory* inv = partyInventory();
    if (!inv || inv->empty()) return;
    std::unique_ptr<Item> item = stack ? inv->removeCurrentItemStack() : inv->removeCurrentItem();
    if (!item) return;
    if (Inventory* target = containerScreenInventory()) target->addItem(std::move(item));
}

void Game::takeItemFromTargetTile(bool stack) {
    Inventory* inv = map_ ? map_->existingTileInventory(targetX_, targetY_) : nullptr;
    if (!inv || inv->empty()) return;
    setDescription("Picked up: " + inv->currentItemNameAndAmount());
    std::unique_ptr<Item> item = stack ? inv->removeCurrentItemStack() : inv->removeCurrentItem();
    if (Character* pc = party_.current(); pc && pc->inventory() && item) pc->inventory()->addItem(std::move(item));
    audio::playDefaultInventorySound();
}

void Game::pickUp(MapProp& prop) {
    map_->removeProp(prop);
    auto found = itemFactory_.makeInventory();
    for (const std::string& loadout : prop.data->pickupLoadout) itemFactory_.applyLoadout(loadout, *found);
    addPositiveBark(found->pickedUpBark());
    if (party_.inventory) party_.inventory->transferInventoryAndClearUser(*found);
}

// ---------------------------------------------------------------------------------------------
// Escenas (DataControl + SceneState)

std::string Game::runNamedScript(const std::string& scriptId) {
    const std::string script = data_.script(scriptId);
    if (script.empty()) return "No script of empty script with ID " + scriptId;
    return processScript(script);
}

SceneNode Game::makeSceneNode(const SceneNodeData& data) {
    // new SceneNode(rawData): primero su script de inicio, luego los textos y las salidas que se cumplen.
    SceneNode node;
    node.setMainCharacter = data.setMainCharacter;
    processScript(data.launchTrigger);
    node.clearIfDead = data.clearIfDead;
    node.id = data.id;
    node.name = processScript(data.title);
    node.description = processScript(data.description);
    node.imagePath = data.imagePath;
    if (node.imagePath.find("CLEAR") != std::string::npos) {
        node.clearImage = true;
        node.noImage = true;
    } else if (node.imagePath.empty()) {
        node.noImage = true;
    }
    for (const SceneExitData& e : data.exits) {
        // setSceneOptions: sin condición, o con una condición que dé "True".
        if (!e.key.empty() && !script::isTrue(processScript(e.key))) continue;
        SceneNode::Exit exit;
        exit.option = e.option;
        exit.target = e.target;
        exit.alternateTarget = e.alternateTarget;
        exit.exitTrigger = e.exitTrigger;
        exit.attributeTitle = data_.attributeTitle(e.testAttribute);
        exit.attributeId = e.testAttribute;
        exit.hasAttribute = !e.testAttribute.empty() && !exit.attributeTitle.empty();
        exit.difficulty = e.difficulty;
        exit.randomRoll = e.randomRoll;
        node.exits.push_back(std::move(exit));
    }
    return node;
}

void Game::gotoScene(const std::string& sceneId, const std::string& nodeId) {
    sceneSource_ = sceneId;
    mountScene(nodeId);
}

void Game::mountScene(const std::string& nodeId) {
    if (nodeId.empty()) return;
    const SceneNodeData* data = data_.sceneNode(sceneSource_, nodeId);
    if (!data) {
        // En el original esto acaba en una excepción que cierra la escena.
        logError("Escena desconocida: %s / %s", sceneSource_.c_str(), nodeId.c_str());
        clearScene();
        return;
    }
    SceneNode node = makeSceneNode(*data);
    // (clearIfDead: si todo el grupo está muerto, se cierra; llegará con las estadísticas.)
    setScene(std::move(node));
}

void Game::mountSimpleScene(const std::string& title, const std::string& text) {
    // new SceneNode(title, description): sin imagen y con una sola salida "Leave".
    SceneNode node;
    node.name = title;
    node.description = text;
    node.noImage = true;
    SceneNode::Exit leave;
    leave.option = "Leave";
    leave.target = "{clearScene}";
    node.exits.push_back(leave);
    setScene(std::move(node));
}

void Game::setScene(SceneNode node) {
    if (scene_) scene_->setNode(std::move(node));
    else scene_ = std::make_unique<Scene>(std::move(node));
    newSceneMounted_ = true;
    // (setMainCharacter y clearHidden: con el grupo y el sigilo.)
}

void Game::clearScene() {
    if (scene_ && !newSceneMounted_) scene_.reset();
}

void Game::clearSceneImage() {
    if (scene_) scene_->toggleNoImage();
}

std::string Game::sceneImagePath() { return scene_ ? processScript(scene_->imagePath()) : ""; }

void Game::setSceneInput(int option) {
    // DataControl.setSceneInput: el script de la salida y, después, su destino (otro nodo o un script).
    if (!scene_ || option < 0 || option >= static_cast<int>(scene_->node().exits.size())) return;
    const SceneNode::Exit exit = scene_->node().exits[static_cast<size_t>(option)];  // copia: la escena puede cambiar
    processScript(exit.exitTrigger);
    if (exit.isBranching()) {
        // PopUpSceneTestRandom / PopUpSceneTestStatic: los destinos se calculan al abrir la ventana.
        const std::string success = processScript(exit.target);
        const std::string failure = processScript(exit.alternateTarget);
        Character* pc = party_.current();
        TestSubject subject{pc->name(), pc->currentValue(exit.attributeId)};
        auto done = [this, success, failure](bool ok) { mountScene(ok ? success : failure); };
        if (exit.randomRoll) {
            // GlobalSettings: repeticiones de las pruebas del jugador según la dificultad ("Normal" = 1).
            popUps_.add(std::make_unique<PopUpSceneTestRandom>(assets_, data_, subject, exit.attributeTitle, exit.difficulty,
                                                               pc->isPC() ? playerAttributeRerolls() : 0, random_, done));
        } else {
            popUps_.add(std::make_unique<PopUpSceneTestStatic>(assets_, data_, subject, exit.attributeTitle, exit.difficulty, done));
        }
        gui_.markDirty();
        return;
    }
    mountScene(processScript(exit.target));
}

void Game::enterSceneState() {
    // new SceneState(dataControl)
    state_ = State::Scene;
    sceneTitle_.clear();
    sceneNoImage_ = false;
    gui_.setMode(Gui::Mode::Scene);
    gui_.startScene();
    setDescription("");  // activateState
    setSceneGuiData();
    if (!scene_->showImage()) {  // setNoImage
        sceneNoImage_ = true;
        gui_.clearMainImage();
    }
    audio::playQuillSound();
}

void Game::playOverlandMusic() {
    // OverlandState.activateState: la música del mapa o, si no tiene, "campfire".
    const std::string path = map_ && map_->meta() ? map_->meta()->musicPath : "";
    audio::playMusic(path.empty() ? "campfire" : path);
}

void Game::enterOverlandState() {
    playOverlandMusic();
    state_ = State::Overland;
    gui_.setMode(Gui::Mode::Overland);
    gui_.clearMainImage();
    updateGui();
}

void Game::setSceneGuiData() {
    // SceneState.setGUIData (incluye StateBase y SceneBaseState: título del mapa y caja de descripción).
    if (!scene_) return;
    gui_.setPrimaryHeader(map_->meta() ? map_->meta()->title : map_->id());
    gui_.setSecondaryDescription(getDescription());
    std::vector<std::string> options;
    for (const SceneNode::Exit& exit : scene_->node().exits) options.push_back(exit.optionText());
    gui_.setNumericButtons(options);
    if (!sceneNoImage_) gui_.setMainImage(sceneImagePath());
    gui_.setSceneDescription(processScript(scene_->node().description));  // SceneNode.getDescription
    const std::string& name = scene_->node().name;
    if (!name.empty() && name != sceneTitle_) sceneTitle_ = name;
    if (!sceneTitle_.empty()) gui_.setPrimaryHeader(sceneTitle_);
    gui_.resetSelectedOption();
}

void Game::updateSceneState(int chosenOption) {
    // SceneState.update
    if (!scene_) return;
    if (scene_->shouldImageBeCleared()) {
        if (!sceneNoImage_) {
            sceneNoImage_ = true;
            gui_.clearMainImage();
        }
    } else {
        sceneNoImage_ = false;
    }
    // (Escape / "Main Menu": con los menús.)
    if (newSceneMounted_) {
        setSceneGuiData();
        newSceneMounted_ = false;
    }
    if (chosenOption >= 0 && chosenOption < static_cast<int>(scene_->node().exits.size())) setSceneInput(chosenOption);
}

void Game::buildTooltipCategories() {
    // ToolTipControl: las categorías se crean la primera vez que se piden; aquí, al cargar los datos.
    const auto start = std::chrono::steady_clock::now();
    rulesTooltips_ = ui::TooltipCategory();
    loreTooltips_ = ui::TooltipCategory();
    const std::string gray = tags::kGrayLight, close = tags::kClose;
    auto header = [](const std::string& name) { return std::string(tags::kHeader) + text::upper(name) + tags::kHeaderClose + "\n"; };
    // ToolTip(entrada): "[Concept]" y su texto; sus palabras clave (separadas por comas, sin recortar) o su nombre.
    auto addConcepts = [&](ui::TooltipCategory& category, const std::string& id) {
        for (const TooltipEntryDef& e : data_.tooltipEntries(id)) {
            std::vector<std::string> keywords;
            if (!e.keywords.empty()) {
                size_t start = 0;
                while (true) {
                    const size_t comma = e.keywords.find(',', start);
                    keywords.push_back(e.keywords.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
                    if (comma == std::string::npos) break;
                    start = comma + 1;
                }
            }
            const std::string name = e.title.empty() ? e.id : e.title;
            const std::string full = header(name) + gray + "[Concept]" + close + "\n\n" + e.description;
            category.add(name, [full] { return full; }, keywords);
        }
    };
    // ToolTipsRules: conceptos, habilidades y hechizos, estados, atributos, comida, consumibles, clases, trasfondos
    // y arquetipos (en ese orden: si dos comparten palabra clave, gana el primero).
    addConcepts(rulesTooltips_, "Rules");
    for (const std::string& id : data_.abilityOrder()) {
        const AbilityDef* a = data_.ability(id);
        if (!a) continue;
        rulesTooltips_.add(abilities::name(*a), [this, a, header] { return header(abilities::name(*a)) + abilities::fullDescription(data_, *a); });
    }
    for (const std::string& id : data_.conditionOrder()) {
        const ConditionDef* c = data_.condition(id);
        if (!c) continue;
        const std::string name = c->title.empty() ? c->id : c->title;
        rulesTooltips_.add(name, [this, c, name, header] { return header(name) + describe::condition(data_, *c); });
    }
    for (const std::string& id : data_.attributeOrder()) {
        const AttributeDef* a = data_.attribute(id);
        if (!a) continue;
        const std::string name = a->title.empty() ? a->id : a->title;
        const std::string tag = a->type.empty() ? "Attribute" : "Attribute - " + a->type;
        const std::string full = header(name) + gray + "[" + tag + "]" + close + "\n\n" + a->description;
        rulesTooltips_.add(name, [full] { return full; });
    }
    for (const char* list : {"foods", "consumeables"}) {  // ToolTipNoHeader: solo su ficha
        for (const std::string& id : data_.itemListIds(list)) {
            std::unique_ptr<Item> item = itemFactory_.instantiate(id);
            if (!item) continue;
            rulesTooltips_.add(item->name(), [this, id] {
                std::unique_ptr<Item> it = itemFactory_.instantiate(id);
                return it ? it->printComparativeStats(nullptr) : std::string();
            });
        }
    }
    auto byName = [&](std::vector<const FeatureDef*> list) {  // SkaldObjectList: ordenada por nombre
        std::stable_sort(list.begin(), list.end(), [](const FeatureDef* a, const FeatureDef* b) { return a->title < b->title; });
        return list;
    };
    std::vector<const FeatureDef*> classes, backgrounds, archetypes;
    for (const std::string& id : data_.playerClassIds()) {
        if (const FeatureDef* f = data_.classDef(id); f && !f->hidden) classes.push_back(f);
    }
    for (const std::string& id : data_.playerBackgroundIds()) {
        if (const FeatureDef* f = data_.backgroundDef(id); f && !f->hidden && (data_.isDeluxeEdition() || !f->deluxe)) backgrounds.push_back(f);
    }
    for (const std::string& id : data_.archetypeIds()) {
        if (const FeatureDef* f = data_.classDef(id); f && !f->hidden) archetypes.push_back(f);
    }
    for (const FeatureDef* f : byName(classes)) {
        rulesTooltips_.add(f->title, [this, f, header] { return header(f->title) + describe::characterClass(data_, *f); });
    }
    for (const FeatureDef* f : byName(backgrounds)) {
        rulesTooltips_.add(f->title, [this, f, header, gray, close] {
            return header(f->title) + gray + "[Background]" + close + "\n\n" + describe::background(data_, *f);
        });
    }
    for (const FeatureDef* f : byName(archetypes)) {
        rulesTooltips_.add(f->title, [this, f, header, gray, close] {
            return header(f->title) + gray + "[Archetype]" + close + "\n\n" + describe::characterClass(data_, *f);
        });
    }
    // ToolTipsLore: solo los conceptos de la historia.
    addConcepts(loreTooltips_, "Lore");
    ui::setTooltipCategories(&rulesTooltips_, &loreTooltips_);
    if (const ColorDef* green = data_.color("COL_Green")) {
        const Color32 g = green->color;
        ui::setDefaultTooltipColor(uint32_t(g.r) | uint32_t(g.g) << 8 | uint32_t(g.b) << 16 | uint32_t(g.a) << 24);
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    logInfo("Palabras clave: %u de reglas y %u de historia (%u ms)", static_cast<unsigned>(rulesTooltips_.keywordCount()),
            static_cast<unsigned>(loreTooltips_.keywordCount()), static_cast<unsigned>(ms.count()));
}

void Game::addTooltip(const std::string& text, const ui::TooltipCategory* category) {
    if (!popUps_.allowTooltips()) return;
    tooltip_.set(text, category);
    gui_.markDirty();
}

void Game::addPopUp(std::unique_ptr<PopUp> popUp) {
    popUps_.add(std::move(popUp));
    gui_.markDirty();
}

void Game::openBook(const std::string& content) {
    popUps_.add(std::make_unique<PopUpBook>(assets_, data_, content));
    gui_.markDirty();
}

void Game::addPopUpOK(const std::string& text) {
    popUps_.add(std::make_unique<PopUpOK>(assets_, data_, text));
    gui_.markDirty();
}

void Game::addTutorialPopUp(const std::string& tutorialId) {
    // PopUpControl.addTutorialPopUp: solo si su prioridad entra en el nivel de tutoriales elegido.
    const TutorialData* tutorial = data_.tutorial(tutorialId);
    if (!tutorial || tutorial->priority > settings().gameplay.tutorials) return;
    popUps_.add(std::make_unique<PopUpTutorial>(
        assets_, data_, *tutorial, controllerTexts_, [this](const std::string& next) { addTutorialPopUp(next); },
        [this] {
            settings().gameplay.tutorials = 0;  // GamePlaySettings.setToNoTutorials
            saveSettings(data_);                 // (el original no los guarda hasta salir de los ajustes)
            addPopUpOK("Tutorials have been disabled. They can be turned back on in the Setting -> Gameplay menu.");
        }));
    gui_.markDirty();
}

// ---------------------------------------------------------------------------------------------
// Bucle

void Game::update(const InputState& rawInput) {
    audio::update();  // StateControl.update -> AudioControl.update (el fundido de la música)
    {  // una palabra clave pulsada en el tick anterior (UITextBlock.getTooltipText)
        std::string text;
        const ui::TooltipCategory* category = nullptr;
        if (ui::takeTooltipRequest(text, category)) addTooltip(text, category);
    }
    // R de la Vita: en las fichas es el clic derecho del cursor (el gatillo derecho del original); fuera de
    // ellas, otra tecla de usar/confirmar (los tutoriales para mando dicen "RIGHT TRIGGER").
    InputState input = rawInput;
    const int trigger = static_cast<int>(Action::RightTrigger);
    bool overlandHighlights = false;  // StateBase.drawHighlights: tecla de resaltar (R en la Vita) o clic derecho mantenido
    if (state_ == State::Sheet) {
        input.pointer.held[1] = input.pointer.held[1] || input.held[trigger];
        input.pointer.pressed[1] = input.pointer.pressed[1] || input.pressed[trigger];
        input.pointer.released[1] = input.pointer.released[1] || input.released[trigger];
    } else {
        const int confirm = static_cast<int>(Action::Confirm);
        input.held[confirm] = input.held[confirm] || input.held[trigger];
        input.pressed[confirm] = input.pressed[confirm] || input.pressed[trigger];
        input.released[confirm] = input.released[confirm] || input.released[trigger];
    }
    // SkaldIO.update: el ratón de este tick, para la interfaz (fuera de la pantalla o sin puntero: -1).
    pointer_ = input.pointer;
    ui::MouseState& mouse = ui::mouse();
    mouse.x = pointer_.visible ? pointer_.x : -1;
    mouse.y = pointer_.visible ? pointer_.y : -1;
    for (int b = 0; b < 2; ++b) {
        mouse.held[b] = pointer_.held[b];
        mouse.pressed[b] = pointer_.pressed[b];
        mouse.up[b] = pointer_.released[b];
    }
    mouse.anyKeyUp = input.anyReleased();
    mouse.wheel = pointer_.wheel;
    // ToolTipPrinter.updateTooltips (GUIControl.update lo hace antes que el resto de la interfaz).
    if (tooltip_.update()) gui_.markDirty();
    gui_.updatePortraitMouse(portraitLeft_, portraitRight_);  // GUIControl.update: portraitContainer.update
    mouse.overTooltip = tooltip_.mouseOver();
    if (state_ == State::Menu) {  // los menús de pantalla completa (GameMenus.cpp)
        updateMenu(input);
        return;
    }
    // MainControl.update: primero el cambio de estado (hay escena o no), luego la interfaz y, si no hay una
    // ventana emergente abierta, el estado.
    if (randomEncounter_ && state_ == State::Overland) enterRandomEncounter();  // RandomEncounterState
    if (scene_ && state_ == State::Overland) enterSceneState();
    else if (!scene_ && state_ == State::Scene) enterOverlandState();
    if (state_ == State::Overland && party_.isInteractPartyMounted()) enterInteractState();
    // MainControl.adjustTargetState: con un contenedor abierto (el "Inv." del botín), su pantalla; con una tienda
    // abierta (al explorar, en una escena o hablando), la del comercio; en combate, nada de comerciar.
    if (state_ == State::Overland && creationMercenary_ && creationCharacter_ && !popUps_.hasPopUp()) {
        enterSheetState(SheetTab::ClassEditor);  // getCharacterCreatorUseCase: la creación del mercenario
    }
    if (state_ == State::Overland && workBench_ && !popUps_.hasPopUp()) enterSheetState(SheetTab::Crafting);  // CraftingState
    if (state_ == State::Overland && containerInventory_ && !popUps_.hasPopUp()) enterSheetState(SheetTab::Container);
    if (campingOrder_ != CampingOrder::None && state_ == State::Overland && !popUps_.hasPopUp()) enterSheetState(SheetTab::Camp);
    if (currentStore_ && !combat_ && !popUps_.hasPopUp() &&
        (state_ == State::Overland || state_ == State::Scene || state_ == State::Interact)) {
        enterSheetState(SheetTab::Trade);
    }
    // MainControl.adjustTargetState: con un combate en marcha, explorar (o la confirmación de ataque) pasa a su
    // inicio. MainControl.setState: sin nadie del grupo en pie, fin de la partida.
    if (combat_ && (state_ == State::Overland || state_ == State::AttackPrompt)) enterCombatState(State::CombatStart);
    if ((state_ == State::CombatContinue || state_ == State::Overland) && (!party_.current() || party_.isPartyDead())) enterGameOver();
    // GUIControl.update con una escena animada: solo se dibuja ella (bakeOutputTextureCutScene) y el estado no
    // avanza mientras dure (las ventanas emergentes sí se atienden). Si termina en este tick, el estado sigue.
    bool cutsceneThisTick = false;
    if (cutScenes_.active()) {
        {
            prof::Scope profile(prof::Gui);
            cutScenes_.tick(cutsceneImage_, [this](const std::string& s) { return processScript(s); });
        }
        audio::playMusic(cutScenes_.takeMusicRequest());  // CutSceneControl: la música de la escena
        cutsceneThisTick = true;
        if (popUps_.hasPopUp()) {
            if (popUps_.handle(input)) gui_.markPopUpsDirty();
            cutsceneShown_ = true;
            return;
        }
        if (cutScenes_.active()) {
            cutsceneShown_ = true;
            return;
        }
    }
    cutsceneShown_ = cutsceneThisTick;
    if (state_ == State::GameWin) {  // GameWinState: sin salida (SplashState.exit no hace nada)
        gui_.bake();
        return;
    }
    const bool sceneLike = state_ == State::Scene || state_ == State::Interact || state_ == State::AttackPrompt || state_ == State::GameOver;
    int chosenOption = -1;
    if (sceneLike && !cutsceneThisTick) chosenOption = gui_.updateScene(input, popUps_.hasPopUp());
    if (popUps_.hasPopUp()) {
        if (popUps_.handle(input)) gui_.markPopUpsDirty();
        if (state_ == State::Sheet) {  // con una ficha abierta, el mapa sigue quieto (y la ficha sigue entrando)
            updateSheetLayer();
            return;
        }
    } else if (state_ == State::Scene && (input.isPressed(Action::Cancel) || gui_.mainMenuButtonPressed())) {
        openInGameMenu();  // SceneState: Esc (○) o el botón "Main Menu"
        gui_.bake();
        return;
    } else if (state_ == State::Scene) {
        updateSceneState(chosenOption);
    } else if (state_ == State::Interact || state_ == State::AttackPrompt) {
        updateInteractState(input, chosenOption);
    } else if (isCombatState(state_)) {
        updateCombatState(input);
    } else if (state_ == State::GameOver) {
        // GameOverState.update: la última partida (o la lista, si no la hay), la lista o volver a empezar.
        if (chosenOption == 0) {
            loadLast(true);
        } else if (chosenOption == 1) {
            openSaveLoad(SheetTab::LoadMenu, MenuOrigin::GameOver);
        } else if (chosenOption == 2) {
            restartRequested_ = true;
        }
        if (state_ == State::Sheet) {
            updateSheetLayer();
            return;
        }
    } else if (state_ == State::OverlandSpellTargeting) {
        updateOverlandSpellTargeting(input);
    } else if (state_ == State::Sheet) {
        // La ficha deja el mapa quieto (el original lo deja como estaba al abrirla). Las de guardar y cargar van
        // sobre el fondo de los menús, que sigue moviéndose.
        const bool saveLoad = SheetScreen::isMenuSheet(sheet_->id());
        if (saveLoad) tickMenuBackground();
        const SheetScreen::Result result = sheet_->update(input);
        if (result.kind == SheetScreen::Result::Kind::Close && saveLoad) {
            if (SheetScreen::isSettingsSheet(sheet_->id())) saveSettings(data_);  // SettingsBaseState.clearAndGoToOverland
            closeSaveLoad();
        } else if (result.kind == SheetScreen::Result::Kind::Tab && saveLoad) {
            // Otra pestaña de los ajustes: un estado de menú nuevo (BaseMenuState: togglePan y un tick del fondo).
            menuBackground().togglePan();
            tickMenuBackground();
            enterSheetState(result.tab);
        } else if (result.kind == SheetScreen::Result::Kind::Close) {
            if (sheet_->id() == SheetTab::Trade) clearStore();  // TradeState.clearAndGoToOverland
            if (sheet_->id() == SheetTab::Camp) campingOrder_ = CampingOrder::None;  // clearCamp
            if (sheet_->id() == SheetTab::PartyManagement) {  // PartyManagementState: Exit -> CampActivities
                enterSheetState(SheetTab::Camp);
                updateSheetLayer();
                return;
            }
            leaveSheetState();
        }
        else if (result.kind == SheetScreen::Result::Kind::Tab) enterSheetState(result.tab);
        else if (result.kind == SheetScreen::Result::Kind::Container) enterSheetState(SheetTab::Container);  // el suelo
        else if (result.kind == SheetScreen::Result::Kind::AbortCreation) {
            if (creationMercenary_) {
                // CharacterCreatorUseCaseMercenary: se devuelve el dinero y se vuelve a explorar.
                if (Character* c = creationCharacter_) {
                    c->setPC(false);
                    if (party_.inventory) party_.inventory->addMoney(c->mercenaryPrice());
                }
                creationCharacter_ = nullptr;
                creationMercenary_ = false;
                leaveSheetState();
            } else {
                enterMenu(MenuKind::Intro);  // CharacterCreatorUseCaseMain.getExitState: el menú principal
            }
        } else if (result.kind == SheetScreen::Result::Kind::StartGame) {
            // CharacterBuilderBaseState.venturForth: setStartingData (o, con un mercenario, recruit) y a explorar.
            Character* created = creationCharacter_;
            const bool mercenary = creationMercenary_;
            creationCharacter_ = nullptr;
            creationMercenary_ = false;
            leaveSheetState(false);
            if (mercenary && created) recruit(created, true);
            else setStartingData(true);
            updateGui();
        } else if (portraitLeft_ >= 0 || portraitRight_ >= 0) {
            // InfoBaseState.setGUIData -> drawPortraits (el retrato del que ya lleva el grupo abre su ficha).
            const bool allowed = portraitLeft_ < 0 || sheet_->characterSwapAllowed();
            if (handlePortraitClicks(allowed) && sheet_->stateChangeAllowedPublic()) enterSheetState(SheetTab::Character);
        }
        if (state_ == State::Sheet) {
            updateSheetLayer();
            return;
        }
        if (state_ == State::Menu || !map_) {
            gui_.bake();
            return;
        }
    } else {
        // StateBase.updateSheetQuickButtons (△ / C, □ / I…) o el botón "View Inventory" de la fila de acciones.
        const int action = gui_.updateActionButtons();
        SheetTab tab = overlandQuickButton(input);
        if (action == 5) tab = SheetTab::Inventory;
        if (handlePortraitClicks(true)) tab = SheetTab::Character;  // StateBase.drawPortraits
        if (tab != SheetTab::None) {
            enterSheetState(tab);
            if (state_ == State::Sheet) {
                gui_.bake();
                return;
            }
        }
        overlandActionButton(action);  // OverlandState.updateOverlandActionButtons
        if (action < 0 && input.isPressed(Action::ToggleLight)) {  // getPressedToggleKey
            toggleLight();
            clearOverlandSpellGrid();
            tooltip_.clear();
        }
        // OverlandState.updateSelectorGridInteractions: la rejilla de hechizos.
        updateOverlandSpellGrid();
        if (state_ != State::Overland) {
            gui_.bake();
            return;
        }
        // OverlandState.updateSystemButton: Esc (○) cierra la rejilla o abre el menú (como el botón "Main Menu");
        // F5 / F9, el guardado y la carga rápidos.
        if (input.isPressed(Action::Cancel) && overlandSpellGrid_) {
            clearOverlandSpellGrid();
        } else if (input.isPressed(Action::Cancel) || gui_.mainMenuButtonPressed()) {
            openInGameMenu();
            gui_.bake();
            return;
        }
        if (input.isPressed(Action::QuickSave)) {
            saveGame("Quick_Save");
        } else if (input.isPressed(Action::QuickLoad)) {
            requestLoad("Quick_Save");
            return;
        }
        overland_.update(input);
        overlandHighlights = input.isHeld(Action::Highlight) || rawInput.held[trigger] || pointer_.held[1];
    }
    // En combate cada personaje del grupo va en su propia casilla: su física y sus textos los avanza el mapa.
    if (!combat_) {
        party_.updatePhysics();
        Character* pc = party_.current();
        // BarkControl: solo se actualizan (y se ven) los textos del personaje que se dibuja.
        pc->barks().tick(visualRandom());
    } else if (!isCombatState(state_)) {
        CombatView view;  // (con una ficha abierta en combate el mapa sigue como estaba)
        view.active = true;
        mapView_.setCombatView(view);
    }
    if (!combat_) mapView_.setCombatView(CombatView{});

    // En las escenas con imagen el mapa no se ve: el original ni siquiera lo compone.
    if (state_ == State::Overland || isCombatState(state_) || !gui_.mainImageIsSet()) {
        const bool overland = map_->meta() && map_->meta()->overland;
        prof::Scope profileMap(prof::MapDraw);
        for (int n = map_->takeSpottedProps(); n > 0; --n) addVocalBark("I spotted something!");  // Prop.clearHidden
        mapView_.setOverlandHighlights(overlandHighlights && state_ == State::Overland);
        mapView_.setTacticalInputs(input.isHeld(Action::Highlight), combat_ && combat_->isStatePlanningPlayer());
        mapView_.tick(*map_, party_, overland, [this](Character& c) { setupCharacterVisual(c); });
        for (const TacticalHover& t : mapView_.takeTacticalTexts()) gui_.addTacticalText(t.text, t.x, t.y);
    }
    if (state_ == State::Overland) updateGui();
    else if (state_ == State::OverlandSpellTargeting) updatePortraits();
    gui_.bake();
}

void Game::enterSheetState(SheetTab tab) {
    // MainControl.changeState: cada pestaña es un estado nuevo, con su propia ficha.
    std::unique_ptr<SheetScreen> screen = makeSheetScreen(*this, tab);
    if (!screen) {
        pending("ficha " + std::to_string(static_cast<int>(tab)) + " (pendiente)");
        return;
    }
    gui_.setSheet(nullptr);
    sheet_ = std::move(screen);
    state_ = State::Sheet;
    gui_.setMode(Gui::Mode::Sheet);
    gui_.setSheet(&sheet_->root());
    sheetSignature_ = 0;
}

void Game::updateSheetLayer() {
    // La capa de la ficha solo se recompone si algo visible ha cambiado (o si aún está entrando).
    const uint64_t signature = sheet_->signature();
    if (signature != sheetSignature_) {
        sheetSignature_ = signature;
        gui_.markSheetDirty();
    }
    gui_.bake();
}

void Game::leaveSheetState(bool refreshGui) {
    // StateBase.clearAndGoToOverland: vuelve a explorar (y se olvida el contenedor abierto). En combate, "explorar"
    // es volver al turno (MainControl.adjustTargetState: Overland -> CombatPlanning).
    containerInventory_ = nullptr;
    gui_.setSheet(nullptr);
    sheet_.reset();
    if (combat_) {
        enterCombatState(State::CombatPlanning);
        return;
    }
    if (!scene_) playOverlandMusic();
    state_ = State::Overland;
    gui_.setMode(Gui::Mode::Overland);
    if (refreshGui) updateGui();
}

SheetTab Game::overlandQuickButton(const InputState& input) {
    // StateBase.updateSheetQuickButtons fuera de las fichas: aquí △ y □ del mando también abren fichas.
    if (input.isPressed(Action::Spellbook)) return SheetTab::Spells;
    if (input.isPressed(Action::Feats)) return SheetTab::Feats;
    if (input.isPressed(Action::Journal) || (controllerTexts_ && input.isPressed(Action::Menu))) return SheetTab::Quests;
    if (input.isPressed(Action::LevelUp)) return SheetTab::Feats;
    if (input.isPressed(Action::NextCharacter)) {
        changePC(1);
        return SheetTab::None;
    }
    if (input.isPressed(Action::CharacterSheet)) return SheetTab::Character;
    if (input.isPressed(Action::Inventory)) return SheetTab::Inventory;
    return SheetTab::None;
}

bool Game::handlePortraitClicks(bool swapAllowed) {
    if (portraitRight_ >= 0 && portraitRight_ < static_cast<int>(party_.members.size())) {
        addTooltip(party_.members[static_cast<size_t>(portraitRight_)]->inspectDescription());
    }
    if (portraitLeft_ < 0 || !swapAllowed || tooltip_.mouseOver()) return false;
    // Party.setCurrentPC: un hueco vacío no cambia nada (y entonces, como el original, se pide la ficha).
    const Character* previous = party_.current();
    if (portraitLeft_ < static_cast<int>(party_.members.size())) party_.currentIndex = portraitLeft_;
    if (party_.current() == previous && !popUps_.hasPopUp()) return true;
    setDescription(std::string(tags::kYellow) + text::upper(party_.current()->name()) + tags::kClose + " is now leading the party!");
    return false;
}

void Game::setDifficultyLevel(int level) {
    // DifficultySelection.forceSetDifficultyLevel + boundState: fuera de rango, da la vuelta.
    const int count = static_cast<int>(data_.difficulties().size()) + 1;
    if (level >= count) level = 0;
    else if (level < 0) level = count - 1;
    settings().difficulty.level = level;
}

void Game::changePC(int step) {
    // Party.changePC + DataControl.changePC (el nombre va en amarillo: Character.getFullNameUpper).
    const int count = static_cast<int>(party_.members.size());
    if (count == 0) return;
    int index = party_.currentIndex + step;
    if (index >= count) index = 0;
    if (index < 0) index = count - 1;
    setCurrentPC(party_.members[static_cast<size_t>(index)]);
    if (step != 0) setDescription(std::string(tags::kYellow) + text::upper(party_.current()->name()) + tags::kClose + " is now leading the party.");
}

void Game::moveMember() {
    // Party.moveMember: el actual se cambia con el siguiente; si es el último, pasa a ser el primero.
    const int count = static_cast<int>(party_.members.size());
    const int index = party_.currentIndex;
    if (count < 2 || index < 0 || index >= count) return;
    if (index + 1 == count) {
        Character* current = party_.members[static_cast<size_t>(index)];
        party_.members.erase(party_.members.begin() + index);
        party_.members.insert(party_.members.begin(), current);
        party_.currentIndex = 0;
    } else {
        std::swap(party_.members[static_cast<size_t>(index)], party_.members[static_cast<size_t>(index + 1)]);
        party_.currentIndex = index + 1;
    }
}

void Game::updateGui() {
    prof::Scope profile(prof::Gui);
    // StateBase.setGUIData + OverlandState.setGUIData: título, descripción y fila de acciones.
    gui_.setPrimaryHeader(map_->meta() ? map_->meta()->title : map_->id());
    gui_.setSecondaryDescription(getDescription());
    updatePortraits();  // StateBase.drawPortraits
    // OverlandState.setButtonData (con barco, el botón 7 es el del barco).
    const bool canCamp = !map_->meta() || map_->meta()->canRestHere;
    const bool enemies = map_->areOpponentsNearBy();
    gui_.setActionButtons({
        enemies ? ActionButton{"MenuBarBoxAttackOverland", "Draw your weapons and go to combat."}
                : ActionButton{"MenuBarBoxAttackOverlandNegative", "There are no weapons nearby to attack."},
        {"MenuBarBoxSpellsOverland", "Cast a spell."},
        {"MenuBarBoxHide", "Hide."},
        {"MenuBarBoxHold", "Pass a turn."},
        {"MenuBarBoxInfo", "View the Journal."},
        {"MenuBarBoxItemsOverland", "View Inventory."},
        party_.vehicle ? ActionButton{"OverlandShip", "Interact with ship!"}
        : canCamp      ? ActionButton{"MenuBarBoxCamp", "Make Camp."}
                       : ActionButton{"MenuBarBoxCampNegative", "You can't make camp on this map."},
    });
}

void Game::drawDebugText() {
    // Estadísticas de rendimiento (SELECT / F3) encima del mapa, arriba a la izquierda.
    if (debugText_.empty()) return;
    const Font& tiny = data_.font("FON_TinyFont");
    int y = kScreenHeight - 24;
    size_t start = 0;
    while (start <= debugText_.size()) {
        const size_t end = debugText_.find('\n', start);
        const std::string line = debugText_.substr(start, end == std::string::npos ? std::string::npos : end - start);
        drawString(assets_, screen_, 17, y - 1, line, tiny, kBlack);
        drawString(assets_, screen_, 16, y, line, tiny, kTitleColor);
        y -= tiny.wordHeight + 3;
        if (end == std::string::npos) break;
        start = end + 1;
    }
}

const Image& Game::render() {
    if (cutsceneShown_) {  // GUIControl.bakeOutputTextureCutScene: solo la escena animada (sin cursor)
        cutsceneImage_.copyOnto(screen_, 0, 0);
        return screen_;
    }
    // Con una imagen de escena, el mapa no se dibuja y el resto queda en negro (el original borra la salida).
    // En los menús, el fondo de pantalla completa (GUIControl.backgroundImage) en vez del mapa.
    if (const Image* background = gui_.menuBackground()) background->copyOnto(screen_, 0, 0);
    else if (!map_ || state_ == State::GameWin || (state_ == State::Scene && gui_.mainImageIsSet())) screen_.clear(kBlack);  // sin mapa: creación
    else mapView_.present(screen_);  // copia el lienzo y pone en negro lo que no cubre
    gui_.draw(screen_);         // marco, retratos, textos y botones (GUIControl.bakeOutputTexture)
    drawDebugText();
    drawCursor();
    return screen_;
}

void Game::drawCursor() {
    // MouseControl.drawMouse: la flecha (otra mientras se pulsa un botón) con la punta en el puntero.
    if (!pointer_.visible || pointer_.x < 0) return;
    const bool pressed = pointer_.held[0] || pointer_.held[1];
    const Image* cursor = assets_.image(pressed ? "images/guiicons/mousenew2" : "images/guiicons/mousenew");
    if (!cursor) return;
    int x = pointer_.x - 1;
    int y = pointer_.y - cursor->height() + 2;
    x = std::clamp(x, 0, kScreenWidth - cursor->width());
    if (y + cursor->height() > kScreenHeight) y = kScreenHeight - cursor->height();
    cursor->drawOnto(screen_, x, y);
}

}  // namespace skald
