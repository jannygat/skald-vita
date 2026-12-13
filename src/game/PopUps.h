#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Assets.h"
#include "core/Input.h"
#include "core/Random.h"
#include "game/GameData.h"
#include "game/ItemIcons.h"
#include "game/Items.h"
#include "ui/ListButtons.h"
#include "ui/UITextBlock.h"

namespace skald {

// Ventana emergente (PopUpBase del original): un panel con textos y una fila de botones. Mientras hay una
// abierta, el resto del juego no se actualiza. Se elige botón con la cruceta y se pulsa con ✕.
class PopUp {
public:
    virtual ~PopUp() = default;
    bool handled() const { return handled_; }
    void draw(Image& target) {
        if (ui_) ui_->draw(target);
    }
    // Un tick (PopUpBase.handle). Devuelve true si ha cambiado algo visible.
    virtual bool handle(const InputState& input);
    // PopUpBase.allowTooltips: si deja abrir descripciones emergentes encima.
    virtual bool allowTooltips() const { return false; }

protected:
    PopUp(Assets& assets, const GameData& data) : assets_(assets), data_(data) {}
    // PopUpUIBase: fondo y tamaño, posición y bloques de texto.
    void createFrame(int x, int y, const char* background);
    ui::UITextBlock* addText(const std::string& text, Color32 color, const Font& font, bool centered);
    void addButtons(const std::vector<std::string>& labels);
    // PopUpUIBase.createUI: los tres bloques de texto (blanco, blanco y gris claro) y los botones.
    void addStandardTexts(const std::string& main, const std::vector<std::string>& buttons);
    void setMainText(const std::string& text);
    void setSecondaryText(const std::string& text);  // con fondo "PopUpTextBackground" si no está vacío
    void setTertiaryText(const std::string& text);
    void setButtonsText(const std::vector<std::string>& labels);
    // PopUpBase.updateControllerScrolling: la cruceta cambia de botón. Devuelve true si cambió.
    bool moveSelection(const InputState& input);
    // Botones con el ratón (UIButtonControlBase.update): el puntero resalta y un clic pulsa. Devuelve el
    // índice pulsado o -1; 'changed' se pone a true si cambia el resaltado.
    int updateMouseButtons(bool& changed);
    // Qué hacer al pulsar el botón 'index' (o -1 si se pulsa ✕ en una ventana que lo admite sin botón).
    virtual void onButton(int index) = 0;
    void setHandled() { handled_ = true; }
    Color32 color(const char* id, Color32 fallback) const;

    Assets& assets_;
    const GameData& data_;
    std::unique_ptr<ui::UICanvasVertical> ui_;
    ui::UICanvasHorizontal* buttons_ = nullptr;
    ui::UITextBlock* main_ = nullptr;
    ui::UITextBlock* secondary_ = nullptr;
    ui::UITextBlock* tertiary_ = nullptr;
    int selected_ = 0;
    bool confirmClosesDirectly_ = false;  // PopUpOK: ✕ cierra aunque no haya botón resaltado

    void updateHover();
    // Todos los textos de la ventana (para saber si algo ha cambiado y hay que redibujarla).
    std::string textSnapshot() const;

private:
    bool handled_ = false;
};

// Prueba de atributo de un personaje (SkaldTest*): estática (atributo + 7 contra la dificultad) o con dados
// (atributo + 2d6, con repeticiones según la dificultad del juego: se tiran dados de más y se quitan los peores).
struct AttributeTest {
    bool success = false;
    int degree = 0;
    std::vector<int> dice;  // dados que cuentan (para dibujarlos)
    std::string text;       // getReturnString
};
AttributeTest testStatic(const std::string& attributeName, int value, int difficulty);
AttributeTest testRandom(const std::string& attributeName, int value, int difficulty, int rerolls, Random& random);

// Lo que necesita una prueba del personaje que la hace (el que lleva el grupo).
struct TestSubject {
    std::string name;
    int attributeValue = 0;
};

// PopUpSceneTestStatic: "STATIC TEST" con el resultado ya calculado y "Continue".
class PopUpSceneTestStatic : public PopUp {
public:
    PopUpSceneTestStatic(Assets& assets, const GameData& data, const TestSubject& subject, const std::string& attributeName,
                         int difficulty, std::function<void(bool)> done);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    AttributeTest test_;
    std::function<void(bool)> done_;
};

// PopUpUITest.DiceRoller: los dos dados de las ventanas de prueba. Saltan, ruedan 45-60 ticks y, si se supera la
// prueba, parpadean.
class DiceRoller {
public:
    // 'deluxe': la Deluxe usa la piel de dados de los ajustes (GamePlaySettings.getDicePath).
    DiceRoller(Assets& assets, Random& random, bool deluxe);
    // El panel con los dos dados, en (x, y), centrados en 'width' (para añadirlo a la ventana).
    std::unique_ptr<ui::UICanvasHorizontal> build(int x, int y, int width);
    void update();                          // un tick (física y fotogramas)
    void roll(const AttributeTest& test);   // Dice.roll con los dos primeros dados de la prueba
    bool rolling() const { return dice_[0].rollTicks > 0 || dice_[1].rollTicks > 0; }
    // Lo que se ve de los dados (para saber si hay que redibujar).
    std::pair<const void*, int> look(int index) const;

private:
    // PopUpUITest.DiceRoller.Dice: un dado que salta, rueda unos 45-60 ticks y parpadea si se supera la prueba.
    struct Dice {
        class DiceElement* element = nullptr;
        int target = 6;
        int rollTicks = 0;
        int flashTicks = 0;
        int frameTick = 0;  // para las animaciones de 16 y 8 fotogramas por segundo
        float y = 0.0f, speed = 0.0f;
    };
    void setTexture(Dice& d);

    Assets& assets_;
    Random& random_;
    std::string diceSheet_;
    Dice dice_[2];
};

// PopUpSceneTestRandom: "DICE ROLL TEST": pulsar "Roll Dice", los dados ruedan y luego "Continue". Con 'Options' es
// también PopUpSingleAttributeTestBase con otro texto y botones (robar: "Steal / Leave"; ○ o el segundo botón salen
// sin tirar).
class PopUpSceneTestRandom : public PopUp {
public:
    struct Options {
        std::string description;           // vacío: "DICE ROLL TEST" en amarillo
        std::vector<std::string> buttons;  // vacío: "Roll Dice"
        std::function<void()> cancelled;   // si existe: ○ o el segundo botón cierran sin tirar
        // PopUpTestPropRandom: los textos del resultado (vacíos: los de siempre) y el tercer botón (el objeto que
        // ahorra la prueba: cierra sin tirar).
        std::string successText, failureText;
        std::function<void()> extra;
    };
    PopUpSceneTestRandom(Assets& assets, const GameData& data, const TestSubject& subject, const std::string& attributeName,
                         int difficulty, int rerolls, Random& random, std::function<void(bool)> done);
    PopUpSceneTestRandom(Assets& assets, const GameData& data, const TestSubject& subject, const std::string& attributeName,
                         int difficulty, int rerolls, Random& random, std::function<void(bool)> done, Options options);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    void startRoll();  // generateTest
    TestSubject subject_;
    std::string attributeName_;
    int difficulty_;
    int rerolls_;
    Random& random_;
    std::function<void(bool)> done_;
    Options options_;
    bool rolled_ = false;
    AttributeTest test_;
    DiceRoller dice_;
    int loadTicks_ = 0;
    std::string loadString_;
};

// PopUpLoot: lo que hay en un contenedor o en el suelo (rejilla de 10 x 2 iconos) y "1) Loot" (cogerlo todo),
// "2) Inv." (la pantalla del contenedor) o "3) Leave". ✕ con el primer botón elegido = coger todo, como la
// tecla de acción principal del original; ○ = salir.
class PopUpLoot : public PopUp {
public:
    struct Actions {
        std::function<void()> lootAll;                     // DataControl.getAllItemsInTargetTile
        std::function<void(Inventory&)> openContainer;     // DataControl.gotoContainerState
        std::function<void(std::unique_ptr<Item>)> take;   // un montón al inventario del grupo
    };
    PopUpLoot(Assets& assets, const GameData& data, Inventory& inventory, const std::string& propName,
              const Character* character, Actions actions);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    bool refreshGrid();  // true si ha cambiado algo

    Inventory& inventory_;
    const Character* character_;
    Actions actions_;
    std::vector<ui::UIElement*> cells_;
    std::vector<Image> cellImages_;
    std::vector<std::pair<const Item*, int>> shown_;
    std::vector<int> shownCells_;  // resaltado/pulsado de cada casilla la última vez
    const Item* shownCurrent_ = nullptr;
};

// PopUpOK: un aviso con "Continue".
class PopUpOK : public PopUp {
public:
    PopUpOK(Assets& assets, const GameData& data, const std::string& text);

protected:
    void onButton(int index) override;
};

// PopUpYesNo: una pregunta con "Yes / No". Como en el original, ✕ (la tecla de acción) dice que sí y ○ que no;
// con el ratón, el botón pulsado. 'done' recibe la respuesta.
class PopUpYesNo : public PopUp {
public:
    PopUpYesNo(Assets& assets, const GameData& data, const std::string& text, std::function<void(bool)> done,
               std::vector<std::string> buttons = {"Yes", "No"});
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    std::function<void(bool)> done_;
};

// PopUpVisualStyle (PopUpUIVisualStyle, en (90, 210) sobre "TextBoxPopupOptions"): al empezar una partida nueva,
// el texto con la letra elegida y tres deslizadores (fuente, color del texto y fondo del texto; el del filtro CRT
// no está portado). "Default" (o ✕ sin mover nada) vuelve a la letra de fábrica y sigue, "Continue" sigue con la
// elegida y "Cancel" (u ○) cierra. Con la cruceta: arriba/abajo entre los deslizadores y los botones, y
// izquierda/derecha cambian el valor (añadido nuestro; el original movía el ratón virtual a las flechas).
class PopUpVisualStyle : public PopUp {
public:
    // 'changed': tras cambiar un ajuste (el juego aplica el estilo); 'done': true si se empieza la partida.
    PopUpVisualStyle(Assets& assets, const GameData& data, std::function<void()> changed, std::function<void(bool)> done);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    struct Slider {
        class TextSlider* slider = nullptr;
        std::function<std::string()> print;
        std::function<void(int)> increment;
    };
    void applyStyle();  // PopUpUIVisualStyle.update: el texto con la letra y el fondo de los ajustes
    std::vector<Slider> sliders_;
    int focus_ = -1;  // deslizador elegido con la cruceta (-1: los botones)
    std::function<void()> changed_;
    std::function<void(bool)> done_;
    std::string styleKey_;
};

// PopUpBook: un libro abierto (PopUpUIBook: dos páginas en "PopUpBook", 67, 225). El texto del libro se
// parte por "*" en páginas; "Prev." / "Leave" / "Next" (✕ = siguiente, ○ = salir).
class PopUpBook : public PopUp {
public:
    PopUpBook(Assets& assets, const GameData& data, const std::string& content);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    void refresh();
    std::vector<std::string> pages_;
    int page_ = 0;
    ui::UITextBlock* left_ = nullptr;
    ui::UITextBlock* right_ = nullptr;
};

// PopUpName: escribir el nombre del personaje (de 3 a 10 letras de la A a la Z) y "Continue". En la Vita se
// abre el teclado en pantalla del sistema (y se vuelve a abrir si el nombre no vale).
class PopUpName : public PopUp {
public:
    struct Hooks {
        std::function<void(const std::string&)> popUpOK;
        std::function<void(bool)> textInput;  // SkaldIO.openVirtualKeyboard
        bool screenKeyboard = false;          // el texto llega de un teclado en pantalla (Vita): el nombre entero
    };
    PopUpName(Assets& assets, const GameData& data, Character& character, Hooks hooks);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    bool isNameValid() const;
    void tryConfirm();

    Character& character_;
    Hooks hooks_;
    std::string input_;
    std::string caution_;
    int blink_ = 30;  // CountDownClock(30): el cursor "_" parpadea
    bool cursorVisible_ = true;
    bool reopenKeyboard_ = false;  // nombre no válido: volver a abrir el teclado al cerrarse el aviso
};

// PopUpLock: forzar o abrir con ganzúas una cerradura ("1) Pick", "2) Force", "3) Leave"). Muestra el prop con su
// vida y una barra, lo que hace falta para cada cosa, los dados de la última tirada y las ganzúas que quedan; se
// puede repetir hasta que la cerradura cede (y entonces se cierra sola).
class PopUpLock : public PopUp {
public:
    struct Hooks {
        std::function<std::string()> description, lockDescription, lockpickCount;
        std::function<AttributeTest()> pick, force;
        std::function<bool()> locked;
        std::function<std::pair<int, int>()> health;  // vida actual y máxima de la cerradura
    };
    PopUpLock(Assets& assets, const GameData& data, Random& random, Hooks hooks);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    void run(AttributeTest test);  // PopUpLock.handle(SkaldTestBase): la tirada y los dados
    void drawHealth();

    Hooks hooks_;
    DiceRoller dice_;
    bool hasTest_ = false;
    AttributeTest test_;
    int loadTicks_ = 0;
    std::string loadString_;
    ui::UIElement* healthBar_ = nullptr;
    Image healthImage_;
    std::pair<int, int> shownHealth_{-1, -1};
};

// PopUpRest: descansando. La imagen del campamento (Images/SceneImages/…) y, una tras otra (cada 76 ticks), las líneas
// del resumen del descanso; sin botones: al acabar se cierra sola y avisa ('done').
class PopUpRest : public PopUp {
public:
    PopUpRest(Assets& assets, const GameData& data, const std::string& imagePath, std::vector<std::string> summary,
              std::function<void()> done);
    bool handle(const InputState& input) override;

protected:
    void onButton(int) override {}

private:
    std::vector<std::string> summary_;
    std::function<void()> done_;
    int clock_ = 75;  // CountDownClock(75)
    int seconds_ = 0;
};

// PopUpCreateSave / PopUpSaveRename: escribir el nombre de una partida (3-60 caracteres que valgan para un nombre
// de archivo). Crear: "Save" / "Cancel" y el primer borrado quita el nombre propuesto entero; renombrar: "OK".
class PopUpSaveName : public PopUp {
public:
    struct Hooks {
        std::function<void(const std::string&)> popUpOK;
        std::function<void(bool)> textInput;  // SkaldIO.openVirtualKeyboard
        bool screenKeyboard = false;
        std::function<bool(const std::string&)> validName;  // SkaldSaveControl.isNameAValidFileName
        std::function<void(const std::string&)> done;       // nombre aceptado
    };
    PopUpSaveName(Assets& assets, const GameData& data, const std::string& name, bool rename, Hooks hooks);
    bool handle(const InputState& input) override;

protected:
    void onButton(int index) override;

private:
    bool isNameValid() const;
    void tryConfirm();
    void close();

    Hooks hooks_;
    bool rename_;
    std::string input_;
    std::string caution_;
    int blink_ = 30;
    bool cursorVisible_ = true;
    bool eraseAll_;
    bool reopenKeyboard_ = false;
};

// PopUpLevelUp: el personaje sube de nivel al abrirse (Character.levelUp) y lo cuenta: "X reaches Level N" en
// amarillo y lo que gana debajo, con "Continue".
class PopUpLevelUp : public PopUp {
public:
    PopUpLevelUp(Assets& assets, const GameData& data, Character& character);

protected:
    void onButton(int index) override;
};

// PopUpSpellSelector: elegir N hechizos nuevos de una escuela (los de más nivel del permitido salen con
// candado). Clic = elegir o soltar; clic derecho = examinarlo; "Confirm" (o ✕) cuando estén todos.
// Con mando, la cruceta va por la rejilla y el botón, colocando el cursor (L hace clic).
class PopUpSpellSelector : public PopUp {
public:
    struct Hooks {
        std::function<void(const std::string&)> examine;  // ToolTipPrinter.setToolTipWithRules
        std::function<void(const std::string&)> popUpOK;   // PopUpControl.addPopUpOK
        std::function<void(int, int)> warpPointer;         // SkaldIO.setVirtualMousePosition (con mando)
    };
    PopUpSpellSelector(Assets& assets, const GameData& data, Character& character, const std::string& school, int tier,
                       int number, bool controller, Hooks hooks);
    bool handle(const InputState& input) override;
    bool allowTooltips() const override { return true; }

protected:
    void onButton(int index) override;

private:
    void initialize();
    std::vector<const AbilityDef*> legalSpells() const;
    std::vector<Image> icons(const std::vector<const AbilityDef*>& spells) const;
    void updateText();
    void select(const AbilityDef& spell);  // addSpellIdToSelectedList
    void confirm();
    // PopUpUISpellSelector: la cruceta entre la rejilla y el botón.
    void navigate(int dRow, int dColumn);
    std::vector<ui::UIElement*> buttonElements() const;

    Character& character_;
    std::string school_;
    int tier_;
    int number_;
    bool controller_;
    Hooks hooks_;
    class AbilityGrid* grid_ = nullptr;
    std::vector<std::string> selected_;
    bool inGrid_ = false;  // currentControllerScrollableUICanvas: la rejilla o los botones
    ui::ControllerSelection gridSelection_, buttonSelection_;
    uint64_t shownSignature_ = 0;
};

// PopUpTutorial: título, texto, imagen opcional y "Continue / Skip / Disable".
class PopUpTutorial : public PopUp {
public:
    // 'next': abre el siguiente tutorial; 'disable': desactiva los tutoriales (avisa con otro PopUpOK).
    // 'controller': usar los textos para mando si los hay (como el original con un mando conectado).
    PopUpTutorial(Assets& assets, const GameData& data, const TutorialData& tutorial, bool controller,
                  std::function<void(const std::string&)> next, std::function<void()> disable);

protected:
    void onButton(int index) override;

private:
    std::string nextTutorial_;
    std::function<void(const std::string&)> next_;
    std::function<void()> disable_;
};

// PopUpControl: pila de ventanas; se muestra y atiende la última.
class PopUpQueue {
public:
    void add(std::unique_ptr<PopUp> popUp);
    bool hasPopUp() const { return !popUps_.empty(); }
    bool allowTooltips() const { return popUps_.empty() || popUps_.back()->allowTooltips(); }
    // PopUpControl.testHandlePopUp. Devuelve true si ha cambiado algo visible.
    bool handle(const InputState& input);
    void draw(Image& target);

private:
    void popHandled();
    std::vector<std::unique_ptr<PopUp>> popUps_;
};

}  // namespace skald
