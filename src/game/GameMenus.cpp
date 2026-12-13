// Los menús de pantalla completa (GameStartSplashState, PreIntroMenuState, IntroMenuState, MenuState) y la
// entrada y salida de las fichas de guardar y cargar (LoadSaveBaseMenuState).

#include "game/Audio.h"
#include "game/Game.h"
#include "game/SaveGame.h"
#include "game/TextStyle.h"

namespace skald {

MenuBackground& Game::menuBackground() {
    // IntroBackgroundMaker (estático en el original: el mismo para todos los menús de la ejecución). El logo solo
    // crece la primera vez, al arrancar con las diapositivas.
    if (!menuBackground_) {
        menuBackground_ = std::make_unique<MenuBackground>(assets_, data_, effectColors_);
        if (!animateMenuLogo_) menuBackground_->skipLogo();
    }
    return *menuBackground_;
}

void Game::tickMenuBackground() {
    // BaseMenuState.setBackground: un tick del fondo.
    gui_.setMenuBackground(&menuBackground().drawAndGetOutput());
}

void Game::enterMenu(MenuKind kind) {
    menuKind_ = kind;
    state_ = State::Menu;
    gui_.setSheet(nullptr);
    sheet_.reset();
    gui_.setMode(Gui::Mode::Menu);
    if (kind == MenuKind::Splash) {
        // SplashState(GameStartSplashState): "IntroSlide1" e "IntroSlide2", 120 ticks cada una.
        splashIndex_ = 0;
        splashClock_.set(120, false);
        gui_.setMenuBackground(assets_.image("images/backgrounds/introslide1"));
        gui_.setMenuButtons({});
        return;
    }
    // BaseMenuState(): música "intro", IntroBackgroundMaker.togglePan y setGUIData (un tick del fondo).
    menuBackground().togglePan();
    tickMenuBackground();
    audio::playMusic("intro");
    if (kind == MenuKind::PreIntro) {
        gui_.setMenuButtons({});  // (PreIntroMenuState usa un GUIControl sin botones)
    } else if (kind == MenuKind::Intro) {
        // IntroMenuState.setGUIData
        gui_.setMenuButtons({saves::isLastSaveCached(saveDir_) ? "Continue Game" : "...", "New Game", "Load", "Start Module", "Settings",
                             "Credits", "Quit"});
    } else {
        // MenuState.setGUIData
        gui_.setMenuButtons({"Continue", "Load", canSave() ? "Save" : "...", "Settings", "Quit"});
    }
    gui_.resetMenuSelection();  // clearCurrentSelectedOptionAndSnap
}

void Game::updateMenu(const InputState& input) {
    // MainControl.update: con una ventana emergente abierta, solo la ventana (el fondo se queda quieto).
    if (popUps_.hasPopUp()) {
        if (popUps_.handle(input)) gui_.markPopUpsDirty();
        gui_.bake();
        return;
    }
    if (menuKind_ == MenuKind::Splash) {
        // SplashState.update: una tecla (o un clic) o el reloj pasan a la siguiente. Rareza conservada: tras la
        // última se espera otra vez (el índice pasa de largo y la imagen se queda) antes de salir.
        splashClock_.tick();
        if (input.anyPressed() || input.pointer.pressed[0] || input.pointer.pressed[1] || splashClock_.isZero()) {
            if (splashIndex_ < 2) {
                ++splashIndex_;
                splashClock_.reset();
                if (splashIndex_ < 2) gui_.setMenuBackground(assets_.image("images/backgrounds/introslide2"));
            } else {
                enterMenu(MenuKind::PreIntro);  // GameStartSplashState.exit -> IntroSplash
            }
        }
        gui_.bake();
        return;
    }
    tickMenuBackground();
    if (menuKind_ == MenuKind::PreIntro) {
        // PreIntroMenuState.update: cuando el logo termina de crecer, el menú principal.
        if (menuBackground_->logoFinished()) enterMenu(MenuKind::Intro);
        gui_.bake();
        return;
    }
    const int chosen = gui_.updateMenuButtons(input, false);
    if (menuKind_ == MenuKind::InGame) {
        // MenuState.update
        if (input.isPressed(Action::Cancel) || chosen == 0) {
            leaveMenu();
        } else if (chosen == 1) {
            openSaveLoad(SheetTab::LoadMenu, MenuOrigin::InGame);
        } else if (chosen == 2) {
            if (canSave()) openSaveLoad(SheetTab::SaveMenu, MenuOrigin::InGame);
        } else if (chosen == 3) {
            openSaveLoad(SheetTab::SettingsGameplay, MenuOrigin::InGame);
        } else if (chosen == 4) {
            addPopUpQuitGame();
        }
    } else {
        // IntroMenuState.update
        if (chosen == 0) {
            loadLast(false);
        } else if (chosen == 1) {
            // PopUpVisualStyle -> IntroMenuState.beginCharacterCreations
            addPopUp(std::make_unique<PopUpVisualStyle>(
                assets_, data_, [this] { settingsChanged(); },
                [this](bool start) {
                    if (!start) return;
                    gui_.setMenuBackground(nullptr);
                    beginCharacterCreation();
                }));
        } else if (chosen == 2) {
            openSaveLoad(SheetTab::LoadMenu, MenuOrigin::Title);
        } else if (chosen == 3) {
            addPopUpNotPorted("Start Module");
        } else if (chosen == 4) {
            openSaveLoad(SheetTab::SettingsGameplay, MenuOrigin::Title);
        } else if (chosen == 5) {
            openSaveLoad(SheetTab::Credits, MenuOrigin::Title);  // CreditsState
        } else if (chosen == 6) {
            addPopUpQuitGame();
        }
    }
    gui_.bake();
}

void Game::openInGameMenu() {
    // OverlandState / SceneState / CombatPlanningState: Esc (○) o el botón "Main Menu" -> SkaldStates.Menu.
    enterMenu(MenuKind::InGame);
}

void Game::leaveMenu() {
    // setTargetState(Overland) y MainControl.adjustTargetState: a la escena si hay una y al turno si hay combate.
    gui_.setMenuBackground(nullptr);
    gui_.setSheet(nullptr);
    sheet_.reset();
    if (combat_) {
        enterCombatState(State::CombatPlanning);
        return;
    }
    if (scene_) {
        enterSceneState();
        return;
    }
    enterOverlandState();
}

void Game::openSaveLoad(SheetTab tab, MenuOrigin origin) {
    // LoadSaveBaseMenuState() / SettingsBaseState(): BaseMenuState (togglePan y un tick del fondo); las de
    // guardar y cargar, otro setGUIData.
    saveLoadOrigin_ = origin;
    menuBackground().togglePan();
    tickMenuBackground();
    if (tab == SheetTab::SaveMenu || tab == SheetTab::LoadMenu) tickMenuBackground();
    enterSheetState(tab);
}

void Game::settingsChanged() {
    // Lo que se ve con los ajustes nuevos: el color de las citas, el contorno de las letras, el marco y la caja
    // marrón (lo demás lee los ajustes al crearse, como en el original).
    textstyle::applyToInterface(data_);
    gui_.applyTextStyle();
}

void Game::closeSaveLoad() {
    // NestedMenuState.exit: a explorar (MainControl.setState: sin partida empezada, al menú principal; con el
    // grupo muerto, otra vez el fin de la partida).
    gui_.setSheet(nullptr);
    sheet_.reset();
    if (saveLoadOrigin_ == MenuOrigin::Title) {
        enterMenu(MenuKind::Intro);
    } else if (saveLoadOrigin_ == MenuOrigin::GameOver) {
        gui_.setMenuBackground(nullptr);
        enterGameOver();
    } else {
        leaveMenu();
    }
}

void Game::loadLast(bool orLoadMenu) {
    // DataControl.loadLast: la última partida guardada (LastSave.txt). Si no existe, el original solo lo apunta
    // en la caja de texto ("Could not load"); desde el fin de la partida, abre la lista de partidas.
    if (saves::isLastSaveCached(saveDir_)) {
        requestLoad(saves::lastSaved(saveDir_));
    } else if (orLoadMenu) {
        openSaveLoad(SheetTab::LoadMenu, MenuOrigin::GameOver);
    }
}

void Game::addPopUpQuitGame() {
    // PopUpQuitGame
    addPopUp(std::make_unique<PopUpYesNo>(assets_, data_, "Do you really want to quit the game?\n\nUnsaved progress will be lost.",
                                          [this](bool yes) {
                                              if (yes) quitRequested_ = true;  // Application.Quit
                                          }));
}

void Game::addPopUpNotPorted(const std::string& what) {
    addPopUpOK("[Port] \"" + what + "\" is not available yet.");
}

}  // namespace skald
