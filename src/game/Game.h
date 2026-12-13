#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/Assets.h"
#include "core/Image.h"
#include "core/Input.h"
#include "game/Barks.h"
#include "game/Calendar.h"
#include "game/CharacterModel.h"
#include "game/CutScenes.h"
#include "game/Combat.h"
#include "game/GameData.h"
#include "game/Gui.h"
#include "game/SheetScreen.h"
#include "game/Map.h"
#include "game/MapView.h"
#include "game/MenuBackground.h"
#include "game/OverlandState.h"
#include "game/Party.h"
#include "game/PopUps.h"
#include "game/Quests.h"
#include "game/Settings.h"
#include "game/Scene.h"
#include "game/Store.h"
#include "game/Script.h"
#include "game/World.h"

namespace skald {

// Raíz del juego: no sabe nada de la plataforma. La plataforma llama a update() 60 veces por segundo
// (como FixedUpdate en el original) y a render() para obtener el fotograma de 480x270.
// También hace de DataControl del original en lo que toca a moverse por los mapas, interactuar y ejecutar
// scripts (los métodos que pueden llamar los scripts están en ScriptMethods.cpp).
class Game : public ScriptHost, public CharacterServices, public StoryServices {
    friend class InventoryScreen;  // las fichas son estados del original con acceso a DataControl
    friend class InventoryBaseScreen;
    friend class ContainerScreen;
    friend class TradeScreen;
    friend class CampScreen;
    friend class PartyManagementScreen;
    friend class Store;
    friend class SheetScreen;
    friend class CreationScreen;
    friend class CombatEncounter;  // el combate usa DataControl (mapa, grupo, azar, registro)
    friend class OverlandState;    // OverlandState usa DataControl (ratón, camino, descripciones)
    friend class InitiativeList;

public:
    static constexpr int kScreenWidth = 480;  // ScreenControl.GAME_WIDTH
    static constexpr int kScreenHeight = 270;
    static constexpr int kTicksPerSecond = 60;

    explicit Game(std::string dataRoot);

    // Cómo empieza la partida.
    enum class StartMode {
        Splash,             // como el original: diapositivas (GameStartSplashState), logo y menú principal
        Title,              // logo y menú principal (IntroSplash: "Restart Game" o una carga que falla)
        CharacterCreation,  // partida nueva: creación de personaje y luego DataControl.setStartingData
        Intro,              // con Andros tal cual (sin creación) y el script de inicio (depuración: --sin-creacion)
        Direct              // explorando directamente, sin escenas de inicio (depuración: --mapa, inicio.txt)
    };
    // Carga los datos y empieza. Devuelve false si no se puede arrancar.
    bool init(StartMode mode = StartMode::Splash);
    // PopUpQuitGame: "Quit" en un menú (Application.Quit). El bucle principal termina.
    bool quitRequested() const { return quitRequested_; }

    // --- Partidas guardadas (SaveGame.cpp) ---
    void setSaveDirectory(std::string dir) { saveDir_ = std::move(dir); }
    const std::string& saveDirectory() const { return saveDir_; }
    // DataControl.gameSave: guarda todo en <carpeta>/<nombre>.skv y avisa "Game Saved" (o el error).
    bool saveGame(const std::string& name);
    bool canSave() const;  // MenuState: ni en combate ni en una escena
    // DataControl.gameLoad: pide a la plataforma un juego nuevo que cargue la partida (initFromSave).
    void requestLoad(const std::string& name) {
        loadRequested_ = name;
        restartRequested_ = true;
    }
    const std::string& loadRequested() const { return loadRequested_; }
    // Un juego recién creado que empieza con la partida guardada 'name'. Si no se puede, 'error' dice por qué.
    bool initFromSave(const std::string& name, std::string& error);
    void update(const InputState& input);
    // El búfer tiene la fila 0 ABAJO (convención de Unity): la plataforma lo invierte al mostrarlo.
    const Image& render();

    // --- Movimiento e interacción (DataControl) ---------------------------------------------------
    // DataControl.moveOverland: orienta al grupo e intenta dar un paso.
    void moveOverland(int dx, int dy, bool bump = true);
    // DataControl.setOverland: entrar en una casilla, o chocar con ella (el primer choque la señala con
    // "You see: …"; el segundo empuja e interactúa). (-1, -1) = quedarse y recalcular visión y luz.
    bool setOverland(int targetX, int targetY, bool bump = true);
    // DataControl.verbTrigger (✕ / Espacio): usar lo que hay en la casilla objetivo, o esperar.
    void verbTrigger();
    // DataControl.wait: pasa un rato ("..." sobre el líder).
    void wait();
    void passRound();  // DataControl.passRound: un turno sin moverse ("You wait a short while.")

    // --- Cambios de mapa ------------------------------------------------------------------------
    // DataControl.launchCombat: empieza un combate con los enemigos cercanos (si el mapa lo permite).
    void launchCombat();
    bool shouldILaunchCombatPublic() const { return shouldILaunchCombat(); }
    // DataControl.mountMap: entra en un mapa en la posición que el grupo tenía en él (al principio, startX/Y).
    bool mountMap(const std::string& mapId, bool fireTriggers = true);
    // DataControl.gotoMap: entra en un mapa y va a (x, y).
    bool gotoMap(const std::string& mapId, int x, int y);
    // DataControl.transposeToMap: cambia de mapa conservando x, y (escaleras: el mapa de arriba/abajo).
    void transposeToMap(const std::string& mapId);
    void ascend();   // al mapa de arriba (mapAboveId)
    void descend();  // al de abajo (mapBelowId)

    // --- Mensajes -------------------------------------------------------------------------------
    // Texto de la caja de descripción (DataControl.setDescription / appendDesc / getDescription).
    void setDescription(std::string text) { description_ = std::move(text); }
    void appendDescription(const std::string& text);
    // DataControl.getDescription: si está vacía, pasa a ser el resumen (hora, día, posición, tiempo).
    const std::string& getDescription();
    // DataControl.getBuffer
    std::string getBuffer() const;
    // Textos flotantes sobre el líder.
    void addVocalBark(const std::string& text);
    void addPositiveBark(const std::string& text);
    // Ejecuta un script del juego ({metodo|a;b}, #IF…) y devuelve el texto resultante (processString).
    std::string processScript(const std::string& script, MapProp* callerProp = nullptr);
    // DataControl.runScript: ejecuta un script con nombre de data/scriptContainer.
    std::string runNamedScript(const std::string& scriptId);

    // --- Escenas (DataControl) ------------------------------------------------------------------
    // gotoScene: el nodo 'nodeId' de la escena 'sceneId'.
    void gotoScene(const std::string& sceneId, const std::string& nodeId);
    // mountScene: otro nodo de la escena actual ("" no hace nada).
    void mountScene(const std::string& nodeId);
    // mountSimpleScene: título, texto y "Leave".
    void addPropTestPopUp(MapProp& prop);  // PopUpControl.addPropRandomTestPopUp (PopUpTestPropRandom)
    void mountWorkBench(MapProp& prop);    // DataControl.mountWorkBench (PropWorkBench)
    void winGame(const std::string& cutsceneId);  // DataControl.winGame
    void addGameWinScreen();                       // DataControl.addGameWinScreen
    void finalBossSummon();                        // DataControl.finalBossSummon
    void mountSimpleScene(const std::string& title, const std::string& text);
    // clearScene: cierra la escena (salvo que se acabe de montar otra en este mismo tick).
    void clearScene();
    void clearSceneImage();
    bool isSceneMounted() const { return scene_ != nullptr; }
    // Ventanas emergentes (PopUpControl).
    void addPopUpOK(const std::string& text) override;
    void addPopUp(std::unique_ptr<PopUp> popUp);
    // ToolTipPrinter.setToolTipWithRules: una descripción emergente junto al puntero (si la ventana abierta,
    // si la hay, lo permite).
    void addTooltip(const std::string& text, const ui::TooltipCategory* category = ui::rulesTooltips());
    // ToolTipControl.ToolTipsRules / ToolTipsLore: las palabras clave del juego.
    void buildTooltipCategories();
    ui::TooltipCategory rulesTooltips_, loreTooltips_;
    void makeCampWithBed();  // DataControl.makeCampWithBed (PropBed)
    // --- Cerraduras y trampas (GameLocks.cpp: PropLockable) ---
    void triggerTrap(MapProp& prop);         // PropActivatable.triggerTrap
    void addPopUpLock(MapProp& prop);        // PopUpControl.addPopUpLock
    void makeFactionHostileIfSpotted(const std::string& factionId);
    void addTutorialPopUp(const std::string& tutorialId);
    // Registra algo que el original haría y aquí aún falta (una vez por mensaje distinto).
    void pending(const std::string& what);
    // ¿Lleva el grupo este objeto? (las llaves: PropLockable.testKey)
    bool hasItem(const std::string& itemId) const;

    // --- Objetos (DataControl) -----------------------------------------------------------------
    Inventory* partyInventory() { return party_.inventory.get(); }
    // DataControl.itemsOnGround: hay objetos en la casilla del grupo y es la casilla objetivo.
    bool itemsOnGround() const;
    // DataControl.mountContainer: ventana con lo que hay en la casilla objetivo (si no está cerrado con llave).
    void mountContainer();
    // DataControl.getAllItemsInTargetTile: todo lo de la casilla objetivo al inventario del grupo.
    void getAllItemsInTargetTile();
    // DataControl.getContainerInventory: el contenedor abierto o, si no hay, el suelo de la casilla del grupo.
    Inventory* containerScreenInventory();
    // DataControl.dropItem / dropItemStack: del inventario del grupo al contenedor (o al suelo).
    void dropItem(bool stack);
    // DataControl.getItemInTargetTile / getItemStackInTargetTile: de la casilla objetivo al inventario.
    void takeItemFromTargetTile(bool stack);
    // PropPickup.deactivate: el prop desaparece y su contenido pasa al grupo.
    void pickUp(MapProp& prop);

    // ScriptHost
    bool callScriptMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs,
                          ScriptCaller* caller, std::string& result) override;
    std::string scriptVariable(const std::string& name) override;
    // CharacterServices
    void runScriptAs(Character& character, const std::string& script) override;
    void bark(Character& character, const std::string& text, BarkKind kind, int delay = 0) override;
    ItemFactory& itemFactory() override { return itemFactory_; }
    FactionState* factionState(const std::string& id) override;
    void makeFactionHostile(FactionState& faction) override;
    int mainCharacterLevel() override;
    Random& gameRandom() override { return random_; }
    const DifficultyDef* difficultySettings() override;
    void combatLog(const std::string& header, const std::string& text) override { combatLog_.add(header, text); }
    void overrunOpponent() override;
    bool tileSpotted(int x, int y) override;
    const EffectColors& effectColors() override { return effectColors_; }
    void addItemToLootBuffer(std::unique_ptr<Item> item) override;
    bool tileExists(int x, int y) override { return map_ && map_->isValid(x, y); }
    Character* characterOnTile(int x, int y) override { return map_ ? map_->characterAt(x, y) : nullptr; }
    void pendingFeature(const std::string& what) override { pending(what); }
    void openBook(const std::string& content) override;
    void summonCreatures(const std::vector<std::pair<int, int>>& tiles, const std::vector<std::string>& ids, bool hostile) override;
    void setTileObject(int x, int y, const std::string& id) override;

    // --- Combate (GameCombat.cpp: DataControl y los estados Combat* de MainControl) ---
    bool isCombatActive() const override { return combat_ != nullptr; }
    CombatEncounter* combat() { return combat_.get(); }
    const CombatLog& combatLogEntries() const { return combatLog_; }
    void clearCombatLog() { combatLog_.clear(); }  // CombatLog.clearLog
    // Party.setCurrentPC + Character.setAsCurrentPC: otro personaje lleva el grupo (se le pasan el sigilo y se
    // limpian los efectos y textos flotantes de los dos).
    void setCurrentPC(Character* c);
    // Map.updateDrawLogic: recalcula visión, luz y niebla (MapView.refresh).
    void refreshMap();
    // Character.physicMovementComplete con lo que el personaje no sabe: si hay un texto táctico en pantalla.
    bool characterMovementComplete(Character& c) const;

    // --- Personajes (DataControl / GameData.instantiateCharacter) ---
    // GameData.instantiateCharacter: lo crea y lo guarda en el registro (los únicos, una sola vez). Nulo si no existe.
    Character* instantiateCharacter(const std::string& id);
    Character* findCharacter(const std::string& id);  // el del registro (el primero con ese id)
    // --- Misiones, diario y logros (StoryServices) ---
    std::string processStoryString(const std::string& script) override { return processScript(script); }
    void addHoverText(const std::string& header, const std::string& description) override {
        gui_.addHoverText(header, description);
    }
    void giveQuestReward(const std::string& loadout, int gold, int xp, int xpPercentage) override;
    std::string printDayTime() override { return calendar_.printDayTime(); }
    void conferAbilitiesToMainCharacter(const std::vector<std::string>& abilityIds) override;
    QuestControl& quests() { return *quests_; }
    Journal& journal() { return *journal_; }
    // FactionControl.getFactionList: las facciones por nombre (se conserva la elegida y la página).
    StoryList& factionList() { return factionList_; }
    void refreshFactionList();

    // DataControl.recruit: el personaje se une al grupo (al nivel del protagonista).
    void recruit(Character* character, bool levelToCharacter = true);  // DataControl.recruit
    // Métodos de script que cambian el mundo (ScriptWorld.cpp).
    bool callWorldMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs, std::string& result);
    std::string randomListEntry(const std::string& listId);  // GameData.getRandomStringListEntry
    void takeDamageAll(int amount, const std::vector<std::string>& types, bool silent);
    void killAll();  // Party.killAll
    // Party.removeCharacter / purgeNPCs: deja el grupo (y el mapa); purgeNPCs deja solo al protagonista.
    Character* removeFromParty(Character* character);
    void purgeNPCs();
    Character* currentPC() { return party_.current(); }
    // DataControl.changePC: otro personaje lleva el grupo (+1 = el siguiente, dando la vuelta).
    void changePC(int step);
    // DataControl.moveMember: el personaje actual se cambia de sitio con el siguiente (el último pasa al principio).
    void moveMember();

    // GlobalSettings.getDifficultySettings (en el ajuste global): el nivel elegido (0 = personalizada) y sus datos
    // (nulo si es la personalizada).
    int difficultyLevel() const { return settings().difficulty.level; }
    void setDifficultyLevel(int level);
    // Tras cambiar un ajuste (pantalla de ajustes): rehacer lo que dependa de ellos.
    void settingsChanged();
    const DifficultyDef* difficulty() const { return settings().difficultyData(data_); }
    // DifficultySettings.getPlayerAttributeRerolls (de la dificultad en juego o de la personalizada).
    int playerAttributeRerolls() const { return settings().difficultyValues(data_).playerAttributeTestRerolls; }
    // Se juega con mando (Vita): los tutoriales usan sus textos para mando (SkaldIO.isControllerConnected).
    void setControllerTexts(bool value) { controllerTexts_ = value; }
    bool controllerTexts() const { return controllerTexts_; }
    // El texto se escribe con un teclado en pantalla (Vita: sceImeDialog) y llega entero de una vez.
    void setScreenKeyboard(bool value) { screenKeyboard_ = value; }
    bool screenKeyboard() const { return screenKeyboard_; }
    // Semilla del azar del juego (el original usa el reloj; las capturas de prueba usan la fija).
    void seedRandom(uint32_t seed) { random_.setSeed(seed); }
    Random& random() { return random_; }
    // SkaldIO.setVirtualMousePosition: el juego pide mover el cursor (lo atiende la plataforma tras el tick).
    void requestPointerWarp(int x, int y) {
        warpX_ = x;
        warpY_ = y;
        warpPending_ = true;
    }
    // SkaldIO.openVirtualKeyboard: el juego pide texto (la plataforma abre el teclado en pantalla si lo hay).
    void requestTextInput(bool on) {
        textInputOn_ = on;
        textInputPending_ = true;
    }
    bool takeTextInputRequest(bool& on) {
        if (!textInputPending_) return false;
        textInputPending_ = false;
        on = textInputOn_;
        return true;
    }
    bool takePointerWarp(int& x, int& y) {
        if (!warpPending_) return false;
        warpPending_ = false;
        x = warpX_;
        y = warpY_;
        return true;
    }
    // MainControl.restartGame ("Restart Game" en el fin de la partida): la plataforma crea un juego nuevo.
    bool restartRequested() const { return restartRequested_; }
    // Texto de depuración (p. ej. rendimiento) que se muestra encima del mapa; varias líneas con '\n'.
    void setDebugText(std::string text) { debugText_ = std::move(text); }

    Assets& assets() { return assets_; }
    const GameData& data() const { return data_; }
    Map& map() { return *map_; }
    bool hasMap() const { return map_ != nullptr; }  // en la creación de personaje aún no hay
    MapView& mapView() { return mapView_; }
    Party& party() { return party_; }
    Calendar& calendar() { return calendar_; }
    CharacterModel* leaderModel() { return party_.current() ? party_.current()->visual().model.get() : nullptr; }

private:
    enum class State {  // estados de MainControl que existen por ahora
        Overland, Scene, Sheet, Interact, AttackPrompt,
        CombatStart, CombatPlacement, CombatPlanning, CombatResolve, CombatContinue, CombatSpellTargeting,
        CombatAbilityTargeting, CombatOver, GameOver,
        Menu,  // los menús de pantalla completa (GameMenus.cpp)
        OverlandSpellTargeting,  // elegir a quién se lanza un hechizo fuera de combate
        GameWin                  // GameWinState: el final (la escena animada y la pantalla de victoria, sin salida)
    };
    static bool isCombatState(State s) { return s >= State::CombatStart && s <= State::CombatOver; }

    // --- Combate (GameCombat.cpp) ---
    struct CountDownClock {  // CountDownClock del original
        int timer = 0, maxTimer = 0;
        bool looping = true;
        void set(int max, bool loop) {
            maxTimer = timer = max;
            looping = loop;
        }
        bool isZero() const { return timer <= 0; }
        void reset() { timer = maxTimer; }
        void tick() {
            if (timer <= 0) {
                if (looping) reset();
            } else {
                --timer;
            }
        }
    };
    void enterCombatState(State s);
    void updateCombatState(const InputState& input);
    void updateCombatStart();
    void updateCombatPlacement(const InputState& input);
    void updateCombatPlanning(const InputState& input);
    void updateCombatResolve();
    void updateCombatContinue(const InputState& input);
    void updateCombatOver();
    // CombatSpellTargeting / CombatAbilityTargeting (CombatTargetingBase): elegir dónde se usa la habilidad.
    void updateCombatTargeting(const InputState& input);
    // Las rejillas de CombatPlanningState para elegir un hechizo, una maniobra o un objeto.
    enum class Selector { None, Spells, Maneuvers, Items };
    void openSelector(Selector selector);  // setSpellSelectorGrid… (la misma otra vez la cierra)
    void clearSelectorGrids();             // clearAllSelectorGrids
    void updatePlanningSelector();         // updateAbilitySelectorGrid + updateSelectorGridInteractions
    std::vector<Item*> consumableItems();  // Inventory.getConsumableItemList (los del grupo)
    bool combatTestNewState();  // CombatBaseState.testNewState
    void combatTestAutoResolve(const InputState& input);
    void setCombatGuiData(bool planning);  // CombatBaseState.setGUIData
    void setCombatMouse();  // la casilla bajo el ratón (UIMap.getRelativeMousePosition + setMouseTile)
    void centerMapOnCombat();
    void clearCombat();     // DataControl.clearCombat
    void nextCombatState();
    void getLootBuffer();
    void postCombatUpkeep(Party& party, bool player);  // Party.postCombatUpkeep
    void combatDrawPortraits(bool clickable);
    std::vector<ActionButton> planningButtons();
    void leaveCombatToOverland();
    void enterGameOver();  // GameOverState
    std::unique_ptr<CombatEncounter> combat_;  // DataControl.combatEncounter
    CombatLog combatLog_;
    std::vector<Character*> originalPartyOrder_;  // Party.setOriginalOrder
    EffectColors effectColors_;
    CountDownClock combatClock_, xpClock_, autoResolveDelay_, emergencyEscape_;
    CountDownClock moveDelay_{10, 10, false};  // CombatPlanningState.moveDelay
    CountDownClock flashDelay_{45, 45, true};  // CombatPlanningState.flashDelay (botones que parpadean)
    Selector selector_ = Selector::None;
    bool xpClockStarted_ = false;
    bool mouseClickedFlag_ = false;  // CombatPlanningState.mouseClickedFlag
    std::string descBuffer_;         // CombatPlanningState.descBuffer
    int combatButtonIndex_ = -1;     // StateBase.buttonRowInputIndex
    bool restartRequested_ = false;
    bool quitRequested_ = false;
    std::string saveDir_ = "partidas";
    std::string loadRequested_;
    bool initCommon();
    Json buildSaveJson();
    bool applySaveJson(const Json& j, std::string& error);
    std::string saveHeader();

    // --- Compañeros en el campamento (DataControl.sideBench; GameCamp.cpp) ---
    void sendCharacterToBench(Character* c);   // DataControl.sendCharacterToBench
    void getCharacterFromBench(Character* c);  // DataControl.getCharacterFromBench
    bool isOnSideBench(const std::string& id) const;
    std::vector<Character*> sideBench_;

    // --- Hechizos fuera de combate (GameSpells.cpp: OverlandState.setSpellSelectorGrid y OverlandSpellTargeting) ---
    void toggleOverlandSpellGrid();
    void clearOverlandSpellGrid();
    void updateOverlandSpellGrid();
    void enterOverlandSpellTargeting();
    void updateOverlandSpellTargeting(const InputState& input);
    void leaveOverlandSpellTargeting();
    PortraitInfo portraitInfo(const Character& c);
    bool overlandSpellGrid_ = false;
    std::vector<Character*> spellTargetCandidates_;

    // --- Tiendas (GameStores.cpp: DataControl y Store) ---
    Store* characterStore(Character& c);  // Character.getStore
    void setStore(Store* store);
    std::string mountStore(const std::string& storeId);
    void mountStoreFromCharacter();
    void clearStore();
    void restockStore();
    void applyStoreService(int index);  // Store.applyService: Heal y Rest
    void addPopUpStealing();
    void addPopUpStealLocked();
    // --- Campamento (GameCamp.cpp) ---
    enum class CampingOrder { None, Inn, Bed, Rough };  // CampActivityState.CampingOrder*
    bool makeCamp(CampingOrder order);  // DataControl.makeCampAtInn / makeCampWithBed / makeCampRough
    void makeCampAtInn();
    int foodRequirement() const;        // Party.getFoodRequiement (0 si no hace falta comida)
    std::vector<std::string> beginRest(Inventory& cookingPot);  // CampActivityState.beginRest: el resumen
    ActionResult performCampActivity(Character& c);
    static std::vector<std::string> campActivityNames();
    std::string campActivityDescription(int index, const Character& c) const;
    std::string campingDescription() const;
    std::string campingImage() const;
    CampingOrder campingOrder_ = CampingOrder::None;  // DataControl.campingOrder
    std::unique_ptr<Store> scriptStore_;  // la de {mountStore|id} (nueva cada vez, como en el original)
    Store* currentStore_ = nullptr;       // DataControl.currentStore

    // --- Menús (GameMenus.cpp) ---
    // GameStartSplashState (diapositivas), PreIntroMenuState (el logo), IntroMenuState (menú principal) y
    // MenuState (el menú de la partida); sobre el fondo de IntroBackgroundMaker. Guardar y cargar son fichas
    // (SaveLoadScreen) sobre el mismo fondo.
    enum class MenuKind { Splash, PreIntro, Intro, InGame };
    enum class MenuOrigin { Title, InGame, GameOver };  // adónde se vuelve al salir de guardar / cargar
    bool isGameStarted() const { return map_ != nullptr; }  // DataControl.isGameStarted
    void enterMenu(MenuKind kind);
    void updateMenu(const InputState& input);
    MenuBackground& menuBackground();
    void tickMenuBackground();      // IntroBackgroundMaker.drawAndGetOutput (BaseMenuState.setBackground)
    void openInGameMenu();          // setTargetState(SkaldStates.Menu)
    void leaveMenu();               // NestedMenuState.exit / MenuState: a explorar (o a la escena o al turno)
    void openSaveLoad(SheetTab tab, MenuOrigin origin);  // también los ajustes
    void closeSaveLoad();
    void addPopUpQuitGame();
    void addPopUpNotPorted(const std::string& what);
    void loadLast(bool orLoadMenu);  // DataControl.loadLast (y, desde el fin de la partida, si no hay: el menú)
    std::unique_ptr<MenuBackground> menuBackground_;
    bool animateMenuLogo_ = false;  // solo al arrancar con las diapositivas
    MenuKind menuKind_ = MenuKind::Intro;
    MenuOrigin saveLoadOrigin_ = MenuOrigin::Title;
    int splashIndex_ = 0;
    CountDownClock splashClock_;

    // --- PNJ (GameNpcs.cpp) ---
    // DataControl.mountInteractParty: tocar a un PNJ (su script de contacto) y, si se puede, hablar con él.
    void mountInteractParty(Party* p);
    void enterInteractState();  // new InteractState
    void setInteractGuiData();
    void updateInteractState(const InputState& input, int option);
    void leaveInteraction();    // clearInteractParty y a explorar (o a la escena que se haya abierto)
    bool shouldILaunchCombat() const;
    void hide();                            // DataControl.hide
    void overlandActionButton(int index);
    void toggleLight();  // DataControl.toggleLight (Party.toggleLightOnOff)
    // DataControl.showControlOverlayToolTip: los avisos de los controles al empezar (teclado: WASD y Mayús.; con
    // mando, el original pone "Show Controller Layout", su ventana de controles, que aquí no existe: no se pone).
    void showControlOverlayToolTip() {
        if (controllerTexts_) return;
        gui_.addHoverImage("WASD_Prompt");
        gui_.addHoverImage("SHIFT_Prompt");
    }   // OverlandState.updateOverlandActionButtons
    std::vector<Character*> charactersById(const std::string& id);
    void clearAllNPCsWhere(Map& map, const std::function<bool(Character&)>& match);
    void spawnByPropsOnMap(const std::string& npcId, const std::string& propId, const std::string& mapId);
    bool callNpcMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs, std::string& result);
    // --- Sucesos (GameEvents.cpp: MasterEventManager / DynamicEventControl) ---
    // --- Artesanía (CraftingControl; GameCrafting.cpp) ---
    struct RecipeState {
        const RecipeDef* def = nullptr;
        bool known = false;
    };
    void resetRecipes();
    RecipeState* findRecipe(const std::string& id);
    std::string recipeName(const RecipeDef& r) const;
    void learnRecipe(const std::string& id);
    std::vector<int> availableRecipes() const;
    bool recipeCouldBeCrafted(const RecipeDef& r, const Inventory& workbench) const;
    bool recipeCanBeCrafted(const RecipeDef& r, const Inventory& workbench) const;
    std::vector<std::string> recipeList(const Inventory& workbench) const;
    std::string recipeDescription(const Inventory& workbench) const;
    std::string recipesContainingIngredient(const std::string& itemId) const;
    void setFirstKnownRecipe();
    bool isAKnownRecipeAvailable() const;
    void transferRecipeToWorkbench(Inventory& workbench);
    std::vector<std::unique_ptr<Item>> craft(Inventory& workbench);
    std::vector<RecipeState> recipes_;
    int currentRecipe_ = -1;
    std::string craftingType_;      // CraftingControl.currentType
    MapProp* workBench_ = nullptr;  // DataControl.workBench (pendiente de abrir su ficha)
    friend class CraftingScreen;

    // --- Encuentros aleatorios (EncounterControl + RandomEncounterState; GameEncounters.cpp) ---
    struct EncounterState {
        const EncounterDef* def = nullptr;
        bool active = false;
        bool deleted = false;
    };
    // RandomEncounterState: el encuentro que se muestra, sus enemigos y lo que dice.
    struct EncounterScene {
        const EncounterDef* def = nullptr;
        std::vector<Character*> npcs;
        std::string text;
        bool terminate = false;  // ya solo queda "Continue"
        bool placed = false;     // los enemigos ya están en un mapa
    };
    void resetEncounters();
    EncounterState* findEncounter(const std::string& id);
    void partiallyResetEventCounters();  // MasterEventManager.partiallyResetCounters
    std::string launchEncounter();       // DataControl.launchEncounter
    void enterRandomEncounter();
    bool encounterHostile() const;
    void refreshEncounterScene();
    void encounterOption(int index);
    void encounterTest(bool legal, const char* notLegal, const char* description, const char* success, const char* failure,
                       const char* opponentAttribute, const char* attribute);
    void encounterSuccess(const std::string& text);
    void mountEncounter();
    void endEncounter();
    void deleteMapInstancesOnLeave();  // Map.clearMapUpkeep con deleteAllOnLeave
    std::vector<EncounterState> encounters_;
    int encounterCounter_ = 0;                      // EventTimer(11) de los encuentros opcionales
    const EncounterDef* randomEncounter_ = nullptr;  // DataControl.randomEncounter (pendiente de mostrarse)
    std::unique_ptr<EncounterScene> encounterScene_;

    struct EventState {
        const EventDef* def = nullptr;
        bool active = false;
        bool deleted = false;
    };
    void resetEvents();                       // partida nueva: los de los datos, con su "active"
    EventState* findEvent(const std::string& id);
    bool testEventCondition(const EventDef& e);  // BaseEvent.testCondition
    std::string triggerEvent();               // DataControl.triggerEvent: al dar un paso
    std::string executeEvent(EventState& e);  // DataControl.executeEvent
    bool callEventMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs, std::string& result);

    // Fichas (CharacterState, AttributeState, InventoryGridState…)
    void enterSheetState(SheetTab tab);
    // IntroMenuState.beginCharacterCreations: Andros de nuevo, sin datos (editCurrentCharacterAsMain), y la dificultad.
    void beginCharacterCreation();
    // CharacterCreatorUseCase: a quién se crea (el protagonista o un mercenario contratado).
    Character* creationCharacter_ = nullptr;
    bool creationMercenary_ = false;
    void editCharacterAsMerc(Character& mercenary);  // DataControl.editCharacterAsMerc (CharacterCreatorUseCaseMercenary)
    void offerMercenary(Character& mercenary) override;
    // DataControl.setStartingData: el mapa inicial, el script de inicio (si 'trigger') y "The adventure begins!".
    bool setStartingData(bool trigger);
    void leaveSheetState(bool refreshGui = true);  // StateBase.clearAndGoToOverland
    void updateSheetLayer();     // recompone la ficha si ha cambiado y compone la interfaz
    // StateBase.updateSheetQuickButtons en el mapa: la ficha que se abre con una tecla (None = ninguna).
    SheetTab overlandQuickButton(const InputState& input);
    // SceneState
    void enterSceneState();
    void enterOverlandState();
    void playOverlandMusic();  // OverlandState.activateState
    void setSceneGuiData();
    void updateSceneState(int chosenOption);
    void setSceneInput(int option);  // DataControl.setSceneInput
    void setScene(SceneNode node);
    SceneNode makeSceneNode(const SceneNodeData& data);  // new SceneNode(rawData): ejecuta su script de inicio
    std::string sceneImagePath();

    void updateGui();
    void drawDebugText();
    void drawCursor();  // MouseControl.drawMouse
    bool callGameMethod(const std::string& name, const std::vector<std::string>& args, bool hasArgs, std::string& result);
    bool callPropMethod(MapProp& prop, const std::string& name, std::string& result);
    MapProp* currentProp();  // DataControl.getCurrentProp: el prop de la casilla objetivo
    void updateMapTime();    // DataControl.updateMapTime: cada paso pasa el tiempo
    std::string terrainDescription();  // DataControl.getTerrainDesc
    void addPremadeCharacters();  // DataControl.addPremadeCharacters: Andros (CHA_Main)
    void setupCharacterVisual(Character& character);
    void prefetchCharacterImages();  // imágenes de los personajes del mapa recién montado  // modelo por piezas y animaciones de un personaje
    void updatePortraits();  // retratos y barras del grupo (solo si algo ha cambiado)
    // StateBase.drawPortraits: clic derecho = examinar; clic izquierdo = ese personaje lleva el grupo (si ya lo
    // llevaba, se pide su ficha: devuelve true).
    bool handlePortraitClicks(bool swapAllowed);
    bool callCharacterMethod(Character& character, const std::string& name, const std::vector<std::string>& args, std::string& result);

    // Map.setPosition(): recalcula visión, luz y niebla sin moverse.
    void setPosition();
    // Map.setPosition(x, y): el grupo pasa a esa casilla (con la zona muerta de la cámara) y se recalcula todo.
    void setPosition(int x, int y);
    // Map.setPositionDirect: el grupo del jugador pasa a ocupar (x, y) en el mapa actual.
    void placePlayerParty(int x, int y);
    // Map.populateMap: pone en sus casillas a los personajes que están en el mapa actual.
    void populateMap();
    // Map.setPositionTeleport: a (x, y) o la casilla libre más cercana, con la cámara centrada.
    void setPositionTeleport(int x, int y);
    // DataControl.gotoPoint: ir a (x, y) dentro del mapa actual.
    void gotoPoint(int x, int y);
    void setTargetTile(int x, int y) { targetX_ = x; targetY_ = y; }
    void bumpToTile();
    void mountMapFromTile();  // entrar en el mapa anidado de la casilla objetivo
    void autoSaveOnEnterMap();  // GamePlaySettings.getAutoSaveOnEnterMap -> autoSave
    std::string interactWithVehicle();  // DataControl.interactWithVehicle (botón 7 con barco)
    std::string shortInspectDescription(int x, int y) const;
    // MapTile.getInspectDescription: lo que se ve al examinar una casilla (clic derecho al explorar o en combate).
    std::string inspectDescription(int x, int y);
    // Map.getMouseTileDescriptionToolTip
    void mouseTileDescriptionToolTip();
    float mouseRelX_ = -1.0f, mouseRelY_ = -1.0f;  // UIMap.getRelativeMousePosition (-1 fuera del mapa)  // MapTile.getShortInspectDescription

    Assets assets_;
    GameData data_;
    Calendar calendar_;
    World world_{assets_, data_, calendar_};
    Map* map_ = nullptr;  // DataControl.currentMap
    MapView mapView_{assets_};
    std::vector<std::unique_ptr<Character>> characters_;  // GameData.characterList: todos los personajes
    std::vector<FactionState> factions_;                   // FactionControl
    std::vector<EventState> events_;                       // DynamicEventControl (esenciales y opcionales)
    std::unique_ptr<QuestControl> quests_;                 // DataControl.questControl
    std::unique_ptr<Journal> journal_;                     // DataControl.journal
    std::unique_ptr<Achievements> achievements_;           // AchievementControl
    StoryList factionList_;
    int breath_ = 0;  // Party.breath (aire bajo el agua)
    CutScenes cutScenes_{assets_, data_, effectColors_};                  // CutSceneControl
    Image cutsceneImage_{kScreenWidth, kScreenHeight};     // lo que dibuja la escena animada en este tick
    bool cutsceneShown_ = false;
    std::vector<const FactionState*> factionOrder_;        // en el orden de la lista (por nombre)
    int eventCounter_ = 0;                                 // EventTimer de los opcionales
    Party party_;
    int targetX_ = -1, targetY_ = -1;  // casilla objetivo (MapTileGrid.targetTile)
    std::vector<PortraitInfo> shownPortraits_;  // lo último que se pasó a la interfaz
    int shownPortraitCurrent_ = -1;
    Gui gui_{assets_, data_};
    PopUpQueue popUps_;
    Tooltip tooltip_{assets_, data_};
    State state_ = State::Overland;
    std::unique_ptr<Scene> scene_;      // DataControl.currentScene
    std::unique_ptr<SheetScreen> sheet_;  // la ficha abierta
    uint64_t sheetSignature_ = 0;  // para recomponer la ficha solo cuando cambia algo visible
    std::string sceneSource_;           // escena de la que se toman los nodos (DataControl.sceneSource)
    bool newSceneMounted_ = false;
    std::string sceneTitle_;            // SceneState.title: se conserva si un nodo no tiene título
    bool sceneNoImage_ = false;         // SceneBaseState.noImage
    std::string interactText_;          // InteractState.mainTextBuffer
    bool controllerTexts_ = false;
    bool screenKeyboard_ = false;
    Random random_{0x5EED5EEDu};        // azar del juego (tiradas); seedRandom lo cambia en partida real
    ItemFactory itemFactory_{data_, random_};
    Inventory* containerInventory_ = nullptr;  // DataControl.containerInventory (pantalla del contenedor)
    OverlandState overland_{*this};
    Image screen_{kScreenWidth, kScreenHeight};
    std::string description_;
    std::string debugText_;
    PointerState pointer_;
    int portraitLeft_ = -1, portraitRight_ = -1;  // retrato pulsado en este tick
    int warpX_ = 0, warpY_ = 0;
    bool warpPending_ = false;
    bool textInputOn_ = false, textInputPending_ = false;
    std::vector<std::string> pendingLogged_;
    std::unordered_map<std::string, std::string> variables_;  // GameVariableContainer
};

}  // namespace skald
