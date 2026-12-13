#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/Image.h"
#include "game/DataList.h"
#include "game/GameData.h"
#include "game/SheetScreen.h"

namespace skald {

// CharacterBuilderBaseState: lo común de los pasos de la creación de personaje (dificultad, clase, trasfondo,
// atributos, dotes y aspecto). Las pestañas solo indican el paso (no se pueden pulsar); se avanza con el primer
// botón ("Continue") y "Abort" pregunta si se quiere abandonar. A la izquierda, una lista de hasta 20 entradas
// (la elegida en amarillo) y a la derecha la descripción de la elegida.
class CreationScreen : public SheetScreen {
public:
    // Los pasos, en orden (setStateSelector) y sus nombres en las pestañas.
    const std::vector<SheetTab>& steps() const;
    const std::vector<std::string>& stepNames() const;
    bool characterSwapAllowed() override { return false; }  // disableCharacterSwap / disableClickablePortraits

protected:
    CreationScreen(Game& game, SheetTab id);
    // CharacterBuilderBaseState.update: la respuesta de "¿abandonar?", la cruceta, los botones y la lista.
    // Devuelve false si la creación termina (con 'result' ya puesto).
    bool updateCreation(const InputState& input, Result& result);
    // updateButtonPressIndex: el segundo botón es "Abort" (el aspecto lo cambia).
    virtual void handleButtons();
    void abort();  // exit(): PopUpYesNo "Are you sure you want to abort?"
    // CharacterBuilderBaseState.setButtons: las opciones + "Abort", la lista, las cabeceras y las pestañas.
    void setCreationButtons(const std::vector<std::string>& options);
    // CharacterBuilderBaseState.setGUIData: la caja marrón (sin mapa, no cambia) y los retratos.
    void setCreationGuiData();
    virtual std::string sheetName() const = 0;
    Result nextStep() const;  // setNextState(1)
    // addIntroPopUp: el texto en la caja marrón y en una ventana.
    void addIntroPopUp(const std::string& message);
    Character* character();
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    void rebuildVisual(Character& character);  // el muñeco con el aspecto nuevo

    // La lista del paso (SkaldObjectList): texto de su botón, descripción completa y si se puede elegir.
    struct Entry {
        std::string id, listName, description;
        bool selectable = true;
    };
    std::vector<std::string> scrolledList() const;  // getScrolledStringList: la elegida en amarillo
    std::vector<Entry> list_;
    int current_ = -1;
    std::string mainText_;
    std::shared_ptr<int> abortAnswer_ = std::make_shared<int>(-1);  // -1 sin respuesta, 1 sí, 0 no
};

// DifficultySelectorState: arriba las 4 dificultades; la lista muestra lo que cambia cada una.
class DifficultyScreen : public CreationScreen {
public:
    explicit DifficultyScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    std::string sheetName() const override { return "Pick a Difficulty"; }
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;

private:
    void setData();
    void setGuiData();
};

// CharacterCreationClassState / CharacterCreationBackgroundState: elegir clase o trasfondo de una lista.
class FeatureChoiceScreen : public CreationScreen {
public:
    FeatureChoiceScreen(Game& game, SheetTab id);
    Result update(const InputState& input) override;

protected:
    std::string sheetName() const override;

private:
    void setGuiData();
};

class CharacterSheetPanel;
class FeatTreeView;
class TextSlider;

// CharacterCreationStatsState: repartir 5 puntos entre los atributos principales (empiezan en 1) y 6 entre las
// habilidades (empiezan en 0), con un máximo de 4 rangos; flechas "−" y "+" junto a cada uno.
class StatsScreen : public CreationScreen {
public:
    explicit StatsScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    // (El original pone primero el nombre del paso y luego este; aquí directamente este para no recomponer
    // la cabecera dos veces por tick.)
    std::string sheetName() const override { return "Primary Attributes and Skills"; }
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    void controllerSideways(int direction) override;

private:
    void resetCharacter();
    void updatePointButtons();
    bool isDone() const { return attributePoints_ == 0 && skillPoints_ == 0; }
    DataList decorate(DataList list, int rankLimit);  // decorateDataList
    void setGuiData();

    static constexpr int kMaxAttributePoints = 5, kMaxSkillPoints = 6, kMaxRanks = 4;
    CharacterSheetPanel* panel_ = nullptr;
    int attributePoints_ = 0, skillPoints_ = 0;
    std::vector<DataList> lists_;
    bool dirty_ = true;
};

// CharacterCreationFeatsState: el árbol de dotes de la clase para repartir los puntos de desarrollo iniciales
// (hay que gastarlos todos para seguir).
class FeatsCreationScreen : public CreationScreen {
public:
    explicit FeatsCreationScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    std::string sheetName() const override;
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    void controllerSideways(int direction) override;

private:
    bool readyToProceed() const;
    void setGuiData();

    FeatTreeView* tree_ = nullptr;
    bool terminate_ = false;
    const void* describedFeat_ = nullptr;
    int describedRank_ = -1;
};

// CharacterCreationApperanceState: el aspecto (sexo, retrato, peinado, barba y colores) con deslizadores, el
// muñeco y el retrato a la derecha, y "Continue" (pide el nombre y empieza la partida) / "Randomize" / "Abort"
// (✕ □ ○: AXBY del original).
class AppearanceScreen : public CreationScreen {
public:
    explicit AppearanceScreen(Game& game);
    Result update(const InputState& input) override;

protected:
    std::string sheetName() const override { return "Customize Appearance"; }
    void handleButtons() override;
    void collectControllerElements(std::vector<ui::UIElement*>& out) override;
    void controllerSideways(int direction) override;

private:
    TextSlider* addSlider(const std::string& title, std::vector<std::string> values, const std::string& prefix, int start);
    void applyAppearance();  // applyApperanceData
    void setGuiData();

    ui::UICanvasVertical* sliders_ = nullptr;  // UITextSliderControl
    std::vector<TextSlider*> sliderList_;
    TextSlider* gender_ = nullptr;
    TextSlider* portrait_ = nullptr;
    TextSlider* hair_ = nullptr;
    TextSlider* beard_ = nullptr;
    TextSlider* hairColor_ = nullptr;
    TextSlider* skin_ = nullptr;
    TextSlider* mainColor_ = nullptr;
    TextSlider* secondaryColor_ = nullptr;
    TextSlider* tertiaryColor_ = nullptr;
    std::vector<GameData::AppearanceChoice> hairStyles_, beardStyles_, portraits_;
    Image portraitImage_;
    std::string portraitKey_;
    const void* modelKey_ = nullptr;
    int modelVersion_ = -1;
    bool done_ = false;
};

}  // namespace skald
