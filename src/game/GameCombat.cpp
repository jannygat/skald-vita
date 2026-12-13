// La parte de combate de DataControl (launchCombat, clearCombat…) y los estados de combate de MainControl:
// CombatStartState ("Steel Thyself!"), CombatPlacementState (colocar al grupo), CombatPlanningState (el turno del
// jugador), CombatResolveState (esperar a que acabe una acción), CombatContinue ("Continue") y CombatOverState
// ("Victory!", experiencia y botín).
#include <algorithm>

#include "core/Log.h"
#include "core/Profile.h"
#include "game/Abilities.h"
#include "game/DataList.h"
#include "game/Game.h"
#include "game/Audio.h"
#include "game/TextTools.h"

namespace skald {

// ---------------------------------------------------------------------------------------------
// Servicios de combate de los personajes (CharacterServices)

const DifficultyDef* Game::difficultySettings() {
    // GlobalSettings.getDifficultySettings: la de los datos o la personalizada (con sus valores de los ajustes).
    return &settings().difficultyValues(data_);
}

void Game::overrunOpponent() {
    if (combat_) combat_->overrunTarget();
}

bool Game::tileSpotted(int x, int y) { return map_ && map_->isValid(x, y) && map_->state(x, y).spotted; }

void Game::addItemToLootBuffer(std::unique_ptr<Item> item) {
    if (combat_ && item) combat_->addItemToLootBuffer(std::move(item));
}

void Game::setCurrentPC(Character* c) {
    // Party.setCurrentPC: solo si es del grupo; Character.setAsCurrentPC.
    const auto it = std::find(party_.members.begin(), party_.members.end(), c);
    if (it == party_.members.end()) return;
    Character* old = party_.current();
    party_.currentIndex = static_cast<int>(it - party_.members.begin());
    if (old) {
        if (!c->isInCombat() && old->isHidden()) {
            old->clearHidden();
            c->hideCharacter();
        }
        old->clearEffectsBarksAndAnimations();
        old->clearPhysicsStates();
        if (!c->isInCombat()) c->setHiddenDegree(old->hiddenDegree());
    }
    c->clearEffectsBarksAndAnimations();
}

void Game::refreshMap() {
    if (map_) mapView_.refresh(*map_, party_);
}

bool Game::characterMovementComplete(Character& c) const { return c.physicMovementComplete() && !gui_.hasTacticalText(); }

// ---------------------------------------------------------------------------------------------
// DataControl

void Game::launchCombat() {
    const MapMeta* meta = map_ ? map_->meta() : nullptr;
    if (!meta || meta->overland || !meta->canFightHere) {  // Map.canLaunchCombatHere
        setDescription("You can't enter combat now");
        return;
    }
    containerInventory_ = nullptr;  // clearContainer (clearStore: no hay tiendas todavía)
    clearScene();
    if (combat_) return;
    // (clearMovePath: no hay caminos con el ratón fuera de combate)
    audio::playStartOfCombatSound();
    mapView_.setCurtain();  // curtain
    centerMapOnCombat();
    centerMapOnCombat();
    combat_ = std::make_unique<CombatEncounter>(*this);
    map_->setCombatParties(&party_, &combat_->opponentParty());
    setTargetTile(map_->partyX(), map_->partyY());  // setTargetTile(getCurrentTile())
    map_->revealNearbyNPCs();
    refreshMap();
    map_->clearNPCLists();
    // fireLaunchCombatTriggers: los props de la vista con script de inicio de combate (PropTrigger).
    for (int index : map_->visibleTiles()) {
        MapProp* prop = map_->propAt(index % map_->width(), index / map_->width());
        if (prop && !prop->data->combatLaunchTrigger.empty()) processScript(prop->data->combatLaunchTrigger, prop);
    }
}

void Game::centerMapOnCombat() {
    // Map.centerMapOnCombat: la vista se centra entre el grupo y los enemigos cercanos, si así sigue viéndose
    // alguno; si no, se queda donde estaba.
    map_->revealNearbyNPCs();
    refreshMap();
    int minX = party_.tileX(), maxX = minX, minY = party_.tileY(), maxY = minY;
    const int oldX = mapView_.viewportX(), oldY = mapView_.viewportY();
    for (const Party* p : map_->nearByEnemies()) {
        if (p->tileX() < minX) minX = p->tileX();
        else if (p->tileX() > maxX) maxX = p->tileX();
        if (p->tileY() < minY) minY = p->tileY();
        else if (p->tileY() > maxY) maxY = p->tileY();
    }
    auto setViewport = [&](int x, int y) {
        mapView_.setViewportPosition(x, y);
        map_->setViewport(x, y);
    };
    setViewport((minX + maxX) / 2, (minY + maxY) / 2);
    for (int index : map_->accessibleTilesFromParty()) {
        Party* p = map_->party(index % map_->width(), index / map_->width());
        if (p && !p->isEmpty() && p->isHostile() && !p->isPartyDead()) {
            mapView_.stopScroll();
            refreshMap();
            map_->getAllVisibleNPCs(false);
            return;
        }
    }
    setViewport(oldX, oldY);
}

void Game::nextCombatState() {
    if (combat_) combat_->gotoNextState();
}

void Game::postCombatUpkeep(Party& party, bool player) {
    // Party.postCombatUpkeep (sin invocaciones todavía): si alguno sigue en pie, los caídos se levantan con una
    // herida y el grupo del jugador se cura del todo si la dificultad lo dice.
    if (!party.isPartyDead()) {
        for (Character* c : party.members) c->resurrect();
        const DifficultyDef* d = difficultySettings();
        if (party.isPC() && d && d->healFullyAfterCombat) {
            for (Character* c : party.members) c->restoreAllFull();
        } else {
            for (Character* c : party.members) c->restShort();
        }
    }
    if (player && !originalPartyOrder_.empty()) {
        party.members = originalPartyOrder_;  // getOriginalOrder
        if (party.currentIndex >= static_cast<int>(party.members.size())) party.currentIndex = 0;
    }
    for (Character* c : party.members) c->endOfCombatUpkeep();
}

void Game::clearCombat() {
    // DataControl.clearCombat: limpieza de los bandos, el grupo vuelve a su casilla y la vista se centra.
    if (combat_) combat_->clearCombatUpkeep();
    const Character* leader = party_.current();
    combat_.reset();
    map_->setCombatParties(nullptr, nullptr);
    map_->clearMouseTile();
    map_->clearPreCombatPlacementTiles();
    mapView_.setCurtain();
    map_->gatherParty();
    refreshMap();
    // centerViewport
    mapView_.center(map_->partyX(), map_->partyY());
    map_->setViewport(mapView_.viewportX(), mapView_.viewportY());
    refreshMap();
    (void)leader;
    gui_.setBigHeader("");
    gui_.resetCombatButtons();
    gui_.setActionCounter(nullptr);
    gui_.clearInitiativeList();
    gui_.setContextualButton("");
    gui_.updateWeaponSwap(nullptr);
}

void Game::getLootBuffer() {
    // DataControl.getLootBuffer: todo al suelo de la casilla del grupo y la ventana del botín.
    if (!combat_) return;
    Inventory* ground = map_->tileInventory(map_->partyX(), map_->partyY());  // getTerrainInventory
    for (Inventory* inv : combat_->takeLootBufferContent()) {
        if (ground && inv && inv != ground && !inv->empty()) ground->transferInventoryAndClearUser(*inv);
    }
    Inventory* target = map_->tileInventory(targetX_, targetY_);
    if (target) target->setName("Loot the corpses of your enemies!");
    if (!target) return;
    PopUpLoot::Actions actions;
    actions.lootAll = [this] { getAllItemsInTargetTile(); };
    actions.openContainer = [this](Inventory& inventory) { containerInventory_ = &inventory; };  // gotoContainerState
    actions.take = [this](std::unique_ptr<Item> item) {
        if (party_.inventory && item) party_.inventory->addItem(std::move(item));
    };
    popUps_.add(std::make_unique<PopUpLoot>(assets_, data_, *target, target->name(), party_.mainCharacter(), std::move(actions)));
    gui_.markDirty();
}

// ---------------------------------------------------------------------------------------------
// Estados

void Game::enterCombatState(State s) {
    // Cada estado de combate del original crea su propia interfaz (salvo CombatPlanningState, que se reutiliza y
    // vuelve a poner sus botones en cada tick): se empieza sin rótulo grande, sin botones y sin contador.
    state_ = s;
    gui_.setMode(Gui::Mode::Combat);
    clearSelectorGrids();
    gui_.setBigHeader("");
    gui_.resetCombatButtons();
    gui_.setActionCounter(nullptr);
    gui_.setContextualButton("");
    gui_.updateWeaponSwap(nullptr);
    gui_.setMainMenuButtonVisible(s == State::CombatPlanning);
    combatButtonIndex_ = -1;
    // activateState: la música del combate del mapa ("Combat_2" si no tiene) o, al ganar, "Combat_victory".
    if (s == State::CombatOver) {
        audio::playMusic("Combat_victory");
    } else {
        const std::string music = map_ && map_->meta() ? map_->meta()->combatMusicPath : "";
        audio::playMusic(music.empty() ? "Combat_2" : music);
    }
    switch (s) {
        case State::CombatStart: {
            // CombatStartState: un grito al azar de "SystemPreCombat" (o "Steel Thyself!"), 2 s y temblor.
            gui_.clearInitiativeList();
            std::string text;
            if (const auto* list = data_.randomList("SystemPreCombat"); list && !list->empty()) {
                text = (*list)[static_cast<size_t>(random_.range(0, static_cast<int>(list->size())))];
            }
            if (text.empty()) text = "Steel Thyself!";
            gui_.setBigHeader(text);
            combatClock_.set(120, false);
            mapView_.setScreenShake(30);
            break;
        }
        case State::CombatPlacement:
            gui_.setBigHeader("Deploy Your Party!");
            combatClock_.set(90, false);
            break;
        case State::CombatPlanning:
            break;
        case State::CombatResolve:
            emergencyEscape_.set(300, false);
            break;
        case State::CombatContinue:
            autoResolveDelay_.set(10, false);
            break;
        case State::CombatSpellTargeting:
        case State::CombatAbilityTargeting: {
            // CombatTargetingBase: una interfaz nueva sin botones, con el texto de apuntar arriba.
            Character* c = combat_ ? combat_->currentCharacter() : nullptr;
            const Character::Slot slot = s == State::CombatSpellTargeting ? Character::Slot::Spells : Character::Slot::Maneuvers;
            if (c) gui_.setTargetingHeader(c->targetingString(slot));
            // (No está en el original.) El cursor empieza sobre el objetivo (o sobre el personaje), para poder
            // apuntar con la cruceta y ✕ sin el stick.
            if (c) {
                const Character* t = c->targetOpponent() ? c->targetOpponent() : c;
                const int px = (t->tileX() - mapView_.firstTileX()) * MapView::kTile + MapView::kMapXAnchor - mapView_.scrollX() + 8;
                const int py = (t->tileY() - mapView_.firstTileY()) * MapView::kTile - mapView_.scrollY() + 8;
                requestPointerWarp(px, py);
            }
            break;
        }
        case State::CombatOver:
            gui_.clearInitiativeList();
            gui_.setBigHeader("Victory!");
            combatClock_.set(120, false);
            xpClockStarted_ = false;
            break;
        default:
            break;
    }
}

void Game::enterGameOver() {
    // GameOverState (SceneBaseState): el dragón, el texto y las tres opciones.
    audio::playMusic("graveyard");
    state_ = State::GameOver;
    gui_.setBigHeader("");
    gui_.resetCombatButtons();
    gui_.setActionCounter(nullptr);
    gui_.clearInitiativeList();
    gui_.setContextualButton("");
    gui_.updateWeaponSwap(nullptr);
    gui_.setMode(Gui::Mode::Scene);
    gui_.startScene();
    gui_.setMainImage("TheDragon");
    gui_.setSceneDescription("You have died - The Dragon awakens.\n\nReload a previous save or restart the game!\n\nGame too difficult? You can "
                             "set the Difficulty in Settings -> Difficulty");
    gui_.setNumericButtons({"Load Last Save", "Load Other Save", "Restart Game"});
    gui_.setPrimaryHeader("Game Over!");
    gui_.setMainMenuButtonVisible(false);
}

void Game::leaveCombatToOverland() {
    // CombatOverState.leaveCombat: tras limpiar el combate, a la escena (si la hay) o a explorar (o al fin de la
    // partida si no queda nadie en pie).
    clearCombat();
    if (!party_.current() || party_.isPartyDead()) {
        enterGameOver();
        return;
    }
    gui_.setMode(Gui::Mode::Overland);
    gui_.setMainMenuButtonVisible(true);
    state_ = State::Overland;
    if (!scene_) playOverlandMusic();
    if (scene_) enterSceneState();
    else updateGui();
}

bool Game::combatTestNewState() {
    // CombatBaseState.testNewState
    if (!combat_) {
        leaveCombatToOverland();
        return true;
    }
    if (combat_->isPartyVictorious() && !combat_->isStateResolving()) {
        enterCombatState(State::CombatOver);
        return true;
    }
    if (combat_->isStateAContinueState() && state_ != State::CombatContinue) {
        enterCombatState(State::CombatContinue);
        return true;
    }
    if (combat_->isStatePlanningPlayer() && state_ != State::CombatPlanning) {
        enterCombatState(State::CombatPlanning);
        return true;
    }
    if (combat_->isStateResolving() && state_ != State::CombatResolve) {
        enterCombatState(State::CombatResolve);
        return true;
    }
    return false;
}

void Game::combatTestAutoResolve(const InputState& input) {
    // CombatBaseState.testAutoResolve: los turnos de los PNJ (y los del jugador que no puede actuar) pasan solos.
    if (combat_->isPartyVictorious()) {
        combat_->autoResolve = false;
    } else if (combat_->shouldIAutoResolve()) {
        Character* current = combat_->currentCharacter();
        if (input.anyPressed()) {
            combat_->autoResolve = false;
        } else if (autoResolveDelay_.isZero() && current && characterMovementComplete(*current)) {
            combat_->gotoNextState();
            autoResolveDelay_.reset();
        } else {
            autoResolveDelay_.tick();
        }
        combatButtonIndex_ = -1;
    }
}

void Game::combatDrawPortraits(bool clickable) {
    // StateBase.drawPortraits (en combate no se cambia de personaje con los retratos).
    updatePortraits();
    if (portraitRight_ >= 0 && portraitRight_ < static_cast<int>(party_.members.size())) {
        addTooltip(party_.members[static_cast<size_t>(portraitRight_)]->inspectDescription());
    }
    (void)clickable;
}

void Game::setCombatMouse() {
    // UIMap.getRelativeMousePosition + MapTileGrid.getTileAtRelativeLocalPos: la casilla bajo el puntero.
    const int oldX = map_->mouseX(), oldY = map_->mouseY();
    map_->clearMouseTile();
    mouseRelX_ = mouseRelY_ = -1.0f;
    if (pointer_.visible) {
        constexpr float kWidth = MapView::kCanvasWidth, kHeight = MapView::kCanvasHeight;
        const float rx = static_cast<float>(pointer_.x - (MapView::kMapXAnchor - mapView_.scrollX())) / kWidth;
        const float ry = static_cast<float>(pointer_.y + mapView_.scrollY()) / kHeight;
        if (rx >= 0.0f && rx <= 1.0f && ry >= 0.0f && ry <= 1.0f) {
            mouseRelX_ = rx;
            mouseRelY_ = ry;
        }
        if (rx >= 0.0f && rx <= 0.95f && ry >= 0.0f && ry <= 1.0f && rx != 0.0f && ry != 0.0f) {
            int x = mapView_.viewportX() - (MapView::kHalfWidth + 1) + static_cast<int>(MapView::kColumns * rx);
            int y = mapView_.viewportY() - (MapView::kHalfHeight + 1) + static_cast<int>(MapView::kRows * ry);
            x = std::clamp(x, 0, map_->width() - 1);
            y = std::clamp(y, 0, map_->height() - 1);
            map_->setMouseTile(x, y);
        }
    }
    if (combat_) combat_->updateMousePosition(map_->mouseX() != oldX || map_->mouseY() != oldY);
}

void Game::setCombatGuiData(bool planning) {
    // CombatBaseState.setGUIData: descripción, título, botones, iniciativa, contador de acciones y mapa.
    Character* current = combat_->currentCharacter();
    std::string text = gui_.combatButtonHoverText();
    if (planning && !descBuffer_.empty()) {  // CombatPlanningState.setCombatDescription
        gui_.setSecondaryDescription(descBuffer_);
        descBuffer_.clear();
    } else {
        if (text.empty()) text = combat_->description() + "\n\n";
        gui_.setSecondaryDescription(text);
    }
    gui_.setPrimaryHeader(combat_->title());
    std::vector<Character*> order = combat_->initiative().list();
    gui_.setInitiativeList(order, current);
    CombatView view;
    view.active = true;
    view.initiativeHover = gui_.initiativeHoverCharacter();
    view.tacticalTextActive = gui_.hasTacticalText();
    if (current) {
        if (current->isPC()) gui_.setActionCounter(current);
        view.current = current;
        view.combatHighlights = combat_->shouldIDrawUI();
    }
    mapView_.setCombatView(view);
    combatDrawPortraits(false);
}

std::vector<ActionButton> Game::planningButtons() {
    // CombatPlanningState.setButtonData
    std::vector<ActionButton> list;
    if (combat_->autoResolve || !combat_->isStatePlanningPlayer()) return list;
    flashDelay_.tick();
    if (flashDelay_.isZero()) flashDelay_.reset();
    Character* c = combat_->currentCharacter();
    const int t = flashDelay_.timer;
    list.push_back({"menubarboxattack", "Perform attack."});
    if (!c || !c->hasLegalCombatActivatedComponent(Character::Slot::Spells)) list.push_back({"menubarboxspellsnegative", "No spells available."});
    else if (t > 10 && t < 25) list.push_back({"menubarboxspellsflash", "Select a Spell to cast."});
    else list.push_back({"menubarboxspells", "Select a Spell to cast."});
    if (c && c->cooldown() > 0) {
        const int cd = std::min(c->cooldown(), 4);
        list.push_back({"menubarboxfeatscooldown" + std::to_string(cd),
                        cd == 1 ? "Cooldown: 1 turn." : "Cooldown: " + std::to_string(cd) + " turns."});
    } else if (!c || !c->hasLegalCombatActivatedComponent(Character::Slot::Maneuvers)) {
        list.push_back({"menubarboxfeatsnegative", "No Maneuvers to perform."});
    } else if (t > 5 && t < 20) {
        list.push_back({"menubarboxfeatsflash", "Select a Maneuver to perform."});
    } else {
        list.push_back({"menubarboxfeats", "Select a Maneuver to perform."});
    }
    if (consumableItems().empty()) list.push_back({"menubarboxitemsnegative", "No Items available."});
    else if (t < 15) list.push_back({"menubarboxitemsflash", "Select an Item to use."});
    else list.push_back({"menubarboxitems", "Select an Item to use."});
    list.push_back({"menubarboxdefend", "Pass turn and defend."});
    list.push_back({"menubarboxitemsoverland", "Open the current character's Inventory."});
    list.push_back({"menubarboxhold", "Hold action until end of turn."});
    list.push_back({"menubarboxinfo", "View combat log."});
    list.push_back({"menubarboxrepeat", "Repeat last action."});
    return list;
}

void Game::openSelector(Selector selector) {
    // setSpellSelectorGrid / setAbilitySelectorGrid / setConsumableSelectorGrid: la misma otra vez la cierra.
    if (selector_ == selector) {
        clearSelectorGrids();
        return;
    }
    Character* c = combat_ ? combat_->currentCharacter() : nullptr;
    if (!c) return;
    std::vector<Image> icons;
    int x = 124;
    if (selector != Selector::Items) {
        // getCombatActivatedSpellButtonDataList / getCombatActivatedAbilityButtonDataList (con candado las que no se
        // pueden usar ahora).
        const Character::Slot slot = selector == Selector::Spells ? Character::Slot::Spells : Character::Slot::Maneuvers;
        const Image* locked = assets_.image("images/guiicons/abilityicons/abilitylocked");
        for (const AbilityDef* a : c->combatActivatedComponents(slot)) {
            if (!c->canUseAbility(*a).success && locked) icons.push_back(*locked);
            else icons.push_back(abilities::gridIcon(assets_, data_, *a));
        }
        x = selector == Selector::Spells ? 86 : 105;
    } else {
        // getConsumablesButtonDataList: el icono de cada consumible (Item.getBaseIcon).
        for (Item* item : consumableItems()) {
            const Image* base = assets_.image(item->iconPath());
            if (!base) base = assets_.image("images/inventoryicons/generic");
            icons.push_back(base ? *base : Image(16, 16));
        }
    }
    gui_.setAbilitySelectorGrid(std::make_unique<CombatAbilityGrid>(assets_, data_, icons, x));
    selector_ = selector;
}

void Game::winGame(const std::string& cutsceneId) {
    // DataControl.winGame: el logro y MainControl.winGame -> GameWinState (con la escena animada del final).
    achievements_->set("ACH_AllIsDarkness");
    scene_.reset();
    state_ = State::GameWin;
    gui_.setMode(Gui::Mode::Menu);
    gui_.setMenuButtons({});
    cutScenes_.addAnimated(cutsceneId, [this](const std::string& s) { return processScript(s); });
}

void Game::addGameWinScreen() {
    // CutSceneControl.addGameWinScreen: el texto con el protagonista, su nivel, su clase y los días de partida.
    Character* main = party_.mainCharacter();
    if (!main) main = party_.current();
    const std::string name = main ? main->name() : "";
    std::string text = "Let it be known that after much toil and hardship, " + name +
                       " joins the illustrious ranks of the most holy order of the Persevering Blade.";
    text += "\n\nTo be one of us is to have spat in the face of Death and Despair. It is to be one who forges ahead where lesser souls "
            "stand trembling. Now, onward to glory!";
    text += "\n\n---";
    text += "\n\nYou completed the game as a Level " + std::to_string(main ? main->level() : 1) + " " + (main ? main->className() : "") +
            " in " + std::to_string(calendar_.daysSinceStart()) + " days.";
    text += "\n\nReport thine feat on Twitter to (a)SkaldRPG!\n\nAL";
    cutScenes_.addGameWin(text);
}

void Game::finalBossSummon() {
    // DataControl.finalBossSummon: en combate y con 5 enemigos en pie como mucho, criaturas en las balizas.
    if (!combat_) return;
    int live = 0;
    for (const Character* c : combat_->opponentParty().members) live += c->isDead() ? 0 : 1;  // getLiveCharacters
    if (live > 5) return;
    std::vector<std::pair<int, int>> tiles;
    for (MapProp* p : map_->propsById("PRO_Beacon1")) tiles.emplace_back(p->x, p->y);
    summonCreatures(tiles, {"CHA_SpawnFlyingPolyp", "CHA_SpawnFleshstrider", "CHA_SpawnNewborne", "CHA_SpawnNewborne"}, true);
}

void Game::summonCreatures(const std::vector<std::pair<int, int>>& tiles, const std::vector<std::string>& ids, bool hostile) {
    // DataControl.summonCreature: en las casillas de la zona a las que se puede llegar desde el grupo.
    if (ids.empty() || tiles.empty() || !combat_ || !map_) return;
    const std::vector<int> accessible = map_->accessibleTilesFromParty();
    for (const auto& [x, y] : tiles) {
        if (std::find(accessible.begin(), accessible.end(), y * map_->width() + x) == accessible.end()) continue;
        combat_->summonCreature(x, y, ids[static_cast<size_t>(random_.range(0, static_cast<int>(ids.size())))], hostile);
    }
}

void Game::setTileObject(int x, int y, const std::string& id) {
    if (!map_ || id.empty()) return;
    if (text::upper(id) != "FIREMEDIUM") {
        logError("Objeto de mapa desconocido: %s", id.c_str());  // (también en el original)
        return;
    }
    map_->setTileFire(x, y, effectColors_);  // MapObjectFire
}

std::vector<Item*> Game::consumableItems() {
    std::vector<Item*> list;
    if (!party_.inventory) return list;
    for (const auto& item : party_.inventory->items()) {
        if (item->type() == ItemType::Consumable) list.push_back(item.get());
    }
    return list;
}

void Game::clearSelectorGrids() {
    selector_ = Selector::None;
    gui_.setAbilitySelectorGrid(nullptr);
}

void Game::updatePlanningSelector() {
    // CombatPlanningState.updateAbilitySelectorGrid / updateSelectorGridInteractions
    CombatAbilityGrid* grid = gui_.abilitySelectorGrid();
    Character* c = combat_->currentCharacter();
    if (!grid || !c || selector_ == Selector::None) return;
    if (selector_ == Selector::Items) {
        // La rejilla de consumibles: señalar uno lo elige (y su nombre), un clic lo usa (rareza conservada: el
        // que se usa es el señalado) y gasta los movimientos o el turno; clic derecho, su descripción.
        Inventory* inv = party_.inventory.get();
        auto setCurrentByIndex = [&](int index) {  // Inventory.setCurrentConsumableItemByIndex
            const std::vector<Item*> list = consumableItems();
            if (!inv || index < 0 || index >= static_cast<int>(list.size())) return false;
            inv->setCurrent(list[static_cast<size_t>(index)]);
            return inv->current() != nullptr;
        };
        if (grid->hoverIndex() != -1 && setCurrentByIndex(grid->hoverIndex())) {
            descBuffer_ = inv->current()->name();
            gui_.setAbilitySelectorGridText(inv->current()->name());
        }
        if (grid->leftClickIndex() != -1) {
            if (!tooltip_.active()) {
                if (setCurrentByIndex(grid->hoverIndex())) {
                    const ActionResult r = inv->useCurrentItem(*c);
                    descBuffer_ = r.result;
                    c->useItemInCombat();
                }
                clearSelectorGrids();
            }
        } else if (grid->rightClickIndex() != -1 && !tooltip_.active() && setCurrentByIndex(grid->hoverIndex())) {
            addTooltip(DataList::fullDescription(inv->current()->name(), inv->current()->description()));
        }
        return;
    }
    const Character::Slot slot = selector_ == Selector::Spells ? Character::Slot::Spells : Character::Slot::Maneuvers;
    if (grid->hoverIndex() != -1) {
        if (const AbilityDef* a = c->setCombatActivatedComponentByIndex(slot, grid->hoverIndex())) {
            descBuffer_ = abilities::name(*a);
            gui_.setAbilitySelectorGridText(abilities::name(*a));
        }
    }
    if (grid->leftClickIndex() != -1) {
        if (tooltip_.active()) return;
        const AbilityDef* a = c->setCombatActivatedComponentByIndex(slot, grid->leftClickIndex());
        if (a) {
            const ActionResult r = c->canUseAbility(*a);
            if (r.success) enterCombatState(slot == Character::Slot::Spells ? State::CombatSpellTargeting : State::CombatAbilityTargeting);
            else addPopUpOK(r.result);
        }
        clearSelectorGrids();
    } else if (grid->rightClickIndex() != -1 && !tooltip_.active()) {
        if (const AbilityDef* a = c->setCombatActivatedComponentByIndex(slot, grid->rightClickIndex())) {
            addTooltip(abilities::fullDescriptionAndHeader(data_, *a));
        }
    }
}

void Game::updateCombatTargeting(const InputState& input) {
    // CombatTargetingBase.update (CombatSpellTargeting / CombatAbilityTargeting)
    const bool spell = state_ == State::CombatSpellTargeting;
    const Character::Slot slot = spell ? Character::Slot::Spells : Character::Slot::Maneuvers;
    Character* c = combat_ ? combat_->currentCharacter() : nullptr;
    if (!c) {
        enterCombatState(State::CombatPlanning);
        return;
    }
    auto exit = [&](State s) {
        enterCombatState(s);
        c->clearAreaEffectSelection();
    };
    // setGUIData: la descripción, la lista de iniciativa, el contador con lo que gastaría y el mapa.
    gui_.setSecondaryDescription(spell ? "Select a target for your SPELL!" : "Select a target for your Maneuver!");
    gui_.setPrimaryHeader(combat_->title());
    gui_.setInitiativeList(combat_->initiative().list(), c);
    const AbilityDef* ability = c->abilitySlot(slot).current;
    int timeCost = 0;
    if (ability) {
        const std::string cost = ability->kind == AbilityKind::Spell || ability->timeCost.empty() ? "FullRound" : ability->timeCost;
        timeCost = cost == "FullRound" ? 2 : (cost == "MoveEquivalent" ? 1 : 0);
    }
    if (c->isPC()) gui_.setActionCounter(c, timeCost);
    // (No está en el original.) Con la cruceta, el cursor salta de casilla en casilla.
    int stepX = 0, stepY = 0;
    if (input.isPressed(Action::Left)) stepX = -1;
    else if (input.isPressed(Action::Right)) stepX = 1;
    else if (input.isPressed(Action::Up)) stepY = 1;
    else if (input.isPressed(Action::Down)) stepY = -1;
    if ((stepX != 0 || stepY != 0) && pointer_.visible) requestPointerWarp(pointer_.x + stepX * MapView::kTile, pointer_.y + stepY * MapView::kTile);
    // setMousePosition: la zona sigue a la casilla del ratón; clic o ✕ la usa.
    setCombatMouse();
    if (map_->hasMouseTile()) {
        const int x = map_->mouseX(), y = map_->mouseY();
        c->setCombatTargetSelection(slot, x, y);
        if (pointer_.released[0] || input.isPressed(Action::Confirm)) {
            if (Character* target = map_->characterAt(x, y)) c->setTargetOpponent(target);
            // (isCurrentAreaEffectLegal: la zona elegida siempre lo es)
            if (spell) {
                c->castSpellOrder();  // CombatEncounter.castSpell
            } else {
                c->useAbilityOrder();  // CombatEncounter.useCombatManeuver
            }
            combat_->gotoNextState();
            exit(State::CombatResolve);
            return;
        }
    }
    CombatView view;
    view.active = true;
    view.current = c;
    view.combatHighlights = combat_->shouldIDrawUI();
    view.initiativeHover = gui_.initiativeHoverCharacter();
    view.tacticalTextActive = gui_.hasTacticalText();
    mapView_.setCombatView(view);
    combatDrawPortraits(false);
    if (input.isPressed(Action::Cancel)) exit(State::CombatPlanning);
}

void Game::updateCombatState(const InputState& input) {
    prof::Scope profile(prof::Combat);
    switch (state_) {
        case State::CombatStart: updateCombatStart(); break;
        case State::CombatPlacement: updateCombatPlacement(input); break;
        case State::CombatPlanning: updateCombatPlanning(input); break;
        case State::CombatResolve: updateCombatResolve(); break;
        case State::CombatContinue: updateCombatContinue(input); break;
        case State::CombatOver: updateCombatOver(); break;
        case State::CombatSpellTargeting:
        case State::CombatAbilityTargeting: updateCombatTargeting(input); break;
        default: break;
    }
}

void Game::updateCombatStart() {
    // CombatStartState.update
    combatClock_.tick();
    // setGUIData: retratos y la interfaz de explorar (la caja marrón acaba con el resumen getBuffer).
    combatDrawPortraits(false);
    gui_.setSecondaryDescription(getBuffer());
    gui_.setPrimaryHeader(map_->meta() ? map_->meta()->title : map_->id());
    CombatView view;
    view.active = combat_ != nullptr;
    mapView_.setCombatView(view);
    if (combatClock_.isZero()) enterCombatState(State::CombatPlacement);
}

void Game::updateCombatPlacement(const InputState& input) {
    // CombatPlacementState.update
    Character* pc = party_.current();
    setCombatMouse();
    if (pointer_.released[0] && !gui_.contextualButtonHover()) {
        combat_->placeCharacterAtMouseTile(pc);
    } else if (pointer_.released[1]) {
        mouseTileDescriptionToolTip();
    }
    pc = party_.current();
    if (input.isPressed(Action::Left)) combat_->placeCharacterAtAdjacentTile(pc, -1, 0);
    else if (input.isPressed(Action::Right)) combat_->placeCharacterAtAdjacentTile(pc, 1, 0);
    else if (input.isPressed(Action::Up)) combat_->placeCharacterAtAdjacentTile(pc, 0, 1);
    else if (input.isPressed(Action::Down)) combat_->placeCharacterAtAdjacentTile(pc, 0, -1);
    combatClock_.tick();
    if (combatClock_.isZero()) gui_.setBigHeader("");
    if (input.isPressed(Action::NextCharacter)) changePC(1);
    const bool begin = gui_.updateContextualButton() || input.isPressed(Action::Confirm);
    // setGUIData
    gui_.setPrimaryHeader("Deploy Party");
    gui_.setContextualButton("Begin Combat!");
    gui_.setSecondaryDescription("Deploy your party and press \"Begin Combat!\"");
    gui_.setInitiativeList(combat_->initiative().list(), combat_->currentCharacter());
    CombatView view;
    view.active = true;
    view.current = party_.current();
    view.combatHighlights = true;
    view.highlightAll = true;
    view.initiativeHover = gui_.initiativeHoverCharacter();
    view.tacticalTextActive = gui_.hasTacticalText();
    view.anyKeyDown = input.anyHeld();
    mapView_.setCombatView(view);
    combatDrawPortraits(false);
    if (begin) {
        map_->clearPreCombatPlacementTiles();
        nextCombatState();
        enterCombatState(State::CombatPlanning);
    }
}

void Game::updateCombatPlanning(const InputState& input) {
    // CombatPlanningState.update
    if (combatTestNewState()) return;
    combatButtonIndex_ = gui_.updateCombatButtons();
    gui_.updateAbilitySelectorGrid();
    auto clearTooltipsAndSelectorGrids = [&]() {
        clearSelectorGrids();
        tooltip_.clear();
        gui_.markDirty();
    };
    // setGUIData: ratón (con una rejilla abierta, un clic fuera la cierra), cambio de arma, la rejilla y la interfaz.
    if (!gui_.hoveringOverCombatTabs() && !tooltip_.mouseOver()) {
        if (selector_ != Selector::None) {
            if (pointer_.released[0] || pointer_.released[1]) clearTooltipsAndSelectorGrids();
        } else {
            setCombatMouse();
            if (pointer_.pressed[0]) mouseClickedFlag_ = true;
            if (mouseClickedFlag_ && pointer_.released[0]) {
                mouseClickedFlag_ = false;
                combat_->moveToMouse();
            } else if (pointer_.released[1]) {
                mouseTileDescriptionToolTip();
            }
        }
    }
    gui_.updateWeaponSwap(combat_->currentCharacter());
    updatePlanningSelector();
    if (state_ != State::CombatPlanning) return;  // (se ha elegido una habilidad: a apuntar)
    gui_.setCombatButtons(planningButtons());
    setCombatGuiData(true);
    Character* current = combat_->currentCharacter();
    if (input.isPressed(Action::Cancel) && selector_ != Selector::None) {
        clearSelectorGrids();
    } else if (input.isPressed(Action::Cancel) || gui_.mainMenuButtonPressed()) {
        openInGameMenu();  // CombatPlanningState: Esc (○) o el botón "Main Menu"
        return;
    }
    if (newSceneMounted_) newSceneMounted_ = false;
    if (current && current->isPassing()) {
        combat_->gotoNextState();
        combatButtonIndex_ = -1;
        clearTooltipsAndSelectorGrids();
        return;
    }
    // testMoveAlongPath: el PJ sigue su camino paso a paso.
    if (combat_->isCurrentCharacterPlayer() && current->moveAlongCombatPath) {
        if (moveDelay_.isZero() && characterMovementComplete(*current)) {
            combat_->moveCurrentCharacterAlongPath();
            moveDelay_.reset();
        } else {
            moveDelay_.tick();
        }
    }
    combatTestAutoResolve(input);
    if (state_ != State::CombatPlanning) return;
    // StateBase.updateSheetQuickButtons: las fichas también se abren en combate (sin cambiar de personaje).
    SheetTab tab = SheetTab::None;
    if (input.isPressed(Action::Spellbook)) tab = SheetTab::Spells;
    else if (input.isPressed(Action::Feats) || input.isPressed(Action::LevelUp)) tab = SheetTab::Feats;
    else if (input.isPressed(Action::Journal) || (controllerTexts_ && input.isPressed(Action::Menu))) tab = SheetTab::Quests;
    else if (input.isPressed(Action::CharacterSheet)) tab = SheetTab::Character;
    else if (input.isPressed(Action::Inventory)) tab = SheetTab::Inventory;
    if (tab != SheetTab::None) {
        enterSheetState(tab);
        return;
    }
    auto attackAndGotoNextState = [&]() {
        if (!combat_->isBattlefieldEmpty()) combat_->gotoNextState();
        clearTooltipsAndSelectorGrids();
    };
    auto testRepeatAction = [&]() {
        Character* c = combat_->currentCharacter();
        if (!c) return;
        if (c->hasRepeatableActions()) {
            c->repeatAction();
            combat_->gotoNextState();
        } else {
            attackAndGotoNextState();
        }
        clearTooltipsAndSelectorGrids();
    };
    auto moveCharacter = [&](int dx, int dy) {
        clearTooltipsAndSelectorGrids();
        combat_->moveCharacter(dx, dy);
        combat_->gotoNextState();
    };
    if (input.isPressed(Action::Confirm)) {
        // contextualButtonWasPressed: con mando ataca; con teclado repite la última acción.
        if (controllerTexts_) attackAndGotoNextState();
        else testRepeatAction();
    } else if (input.isPressed(Action::NextCharacter)) {
        combat_->cycleTargetForPlayerCharacter();
    } else if (input.isPressed(Action::Up)) {
        moveCharacter(0, 1);
    } else if (input.isPressed(Action::Left)) {
        moveCharacter(-1, 0);
    } else if (input.isPressed(Action::Right)) {
        moveCharacter(1, 0);
    } else if (input.isPressed(Action::Down)) {
        moveCharacter(0, -1);
    } else if (combatButtonIndex_ == -1) {
        return;
    }
    switch (combatButtonIndex_) {
        case 0: attackAndGotoNextState(); break;
        case 1: openSelector(Selector::Spells); break;
        case 2: openSelector(Selector::Maneuvers); break;
        case 3: openSelector(Selector::Items); break;
        case 4:
            if (!combat_->isBattlefieldEmpty()) combat_->defend();
            clearTooltipsAndSelectorGrids();
            break;
        case 5:
            clearTooltipsAndSelectorGrids();
            enterSheetState(SheetTab::Inventory);
            break;
        case 6:
            combat_->holdCurrentCharacterAction();
            clearTooltipsAndSelectorGrids();
            break;
        case 7:
            clearTooltipsAndSelectorGrids();
            enterSheetState(SheetTab::CombatLog);  // CombatLogState
            break;
        case 8: testRepeatAction(); break;
        default: break;
    }
    combatButtonIndex_ = -1;
}

void Game::updateCombatResolve() {
    // CombatResolveState.update (con el reloj de emergencia por si se atasca).
    if (combatTestNewState()) return;
    emergencyEscape_.tick();
    if (emergencyEscape_.isZero()) {
        logError("El combate parece atascado (CombatResolve)");
        if (Character* c = combat_->currentCharacter()) {
            c->pass();
            c->clearNavigationCourse();
        }
        combat_->forceNextCharacter();
        emergencyEscape_.reset();
        return;
    }
    setCombatGuiData(false);
    if (combat_->isCurrentCharacterReadyForResults() && !combat_->moveNPCIfNecessary()) combat_->gotoNextState();
}

void Game::updateCombatContinue(const InputState& input) {
    // CombatContinue.update
    if (combatTestNewState()) return;
    combatButtonIndex_ = gui_.updateCombatButtons();
    if (!combat_->shouldIAutoResolve()) gui_.setCombatButtons({{"menubarboxcontinue", "Continue"}});
    setCombatGuiData(false);
    if (combat_->isStateFailedAction()) {
        combat_->gotoNextState();
        combatButtonIndex_ = -1;
        return;
    }
    combatTestAutoResolve(input);
    if (!combat_->shouldIAutoResolve()) {
        if (combatButtonIndex_ == -1 && (pointer_.released[0] || input.isPressed(Action::Confirm))) {
            nextCombatState();
            combatButtonIndex_ = -1;
        } else if (combatButtonIndex_ == 0 && !combat_->isBattlefieldEmpty()) {
            combat_->gotoNextState();
        }
    }
}

void Game::updateCombatOver() {
    // CombatOverState.update: "Victory!" 2 s, la experiencia otros 2 y, si hay botín, su ventana.
    combatClock_.tick();
    if (combatClock_.isZero()) {
        if (!xpClockStarted_) {
            combat_->loot();
            gui_.setBigHeader("Gained " + std::to_string(combat_->xpBuffer()) + " XP!");
            xpClock_.set(120, false);
            xpClockStarted_ = true;
        }
        xpClock_.tick();
        if (xpClock_.isZero()) {
            if (combat_->lootBufferHasLoot()) {
                getLootBuffer();
            } else {
                leaveCombatToOverland();
                return;
            }
        }
    }
    combatDrawPortraits(false);
    gui_.setSecondaryDescription(getBuffer());
    gui_.setPrimaryHeader(map_->meta() ? map_->meta()->title : map_->id());
    CombatView view;
    view.active = true;
    mapView_.setCombatView(view);
}

}  // namespace skald
