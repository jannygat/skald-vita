#pragma once

#include <memory>
#include <vector>

#include "core/Color32.h"
#include "core/Image.h"

namespace skald::ui {

// Sistema de interfaz del original (UIElement, UICanvas, UICanvasVertical/Horizontal, UIImage), portado con sus
// mismas reglas de colocación. Las coordenadas son las de Unity: (0,0) abajo a la izquierda e Y hacia ARRIBA,
// igual que nuestras Image; 'y' es el BORDE SUPERIOR del elemento, que ocupa de y - alto a y.
// El ratón (o el cursor virtual) se lee de mouse(), que el juego rellena en cada tick como SkaldIO.

// Estado del ratón en este tick (SkaldIO.getMousePosition / getMousePressed / getMouseUp / anyKeyUp).
struct MouseState {
    int x = -1, y = -1;     // píxeles del juego, Y hacia arriba; -1 si no hay puntero
    bool held[2] = {};
    bool pressed[2] = {};
    bool up[2] = {};
    bool anyKeyUp = false;  // se ha soltado cualquier tecla o botón
    int wheel = 0;
    bool overTooltip = false;  // ToolTipPrinter.isMouseOverTooltip
};
MouseState& mouse();
// AudioControl.playButtonClick: suena al pulsar un botón del ratón sobre cualquier elemento (lo pone el juego).
void setClickSound(void (*sound)());

inline bool isSet(Color32 c) { return c.r != 0 || c.g != 0 || c.b != 0 || c.a != 0; }  // != Color.clear

struct Padding {
    int top = 0, right = 0, bottom = 0, left = 0;
};

enum class VAlign { Top, Center, Bottom };
enum class HAlign { Left, Center, Right };

struct Alignments {
    VAlign vertical = VAlign::Top;
    HAlign horizontal = HAlign::Left;
};

// UIElement.BehaviourColor: un color "transparente" significa "sin color".
struct BehaviourColor {
    Color32 main{}, leftClicked{}, hover{};
    Color32 outlineMain{}, outlineClicked{}, outlineHover{};
    Color32 shadowMain{}, shadowClicked{}, shadowHover{};
};

class UIElement {
public:
    UIElement() = default;
    UIElement(int x, int y, int width, int height) : x_(x), y_(y), width_(width), height_(height) {}
    virtual ~UIElement() = default;

    virtual int width() const;
    virtual int height() const;
    int baseWidth() const { return width_; }
    int baseHeight() const { return height_; }
    virtual void setWidth(int w) { width_ = w; }
    virtual void setHeight(int h) { height_ = h; }
    int x() const { return x_; }
    int y() const { return y_; }
    virtual void setX(int x) { x_ = x; }
    virtual void setY(int y) { y_ = y; }
    void setPosition(int x, int y) {
        setX(x);
        setY(y);
    }
    void setDimensions(int x, int y, int w, int h) {
        x_ = x;
        y_ = y;
        width_ = w;
        height_ = h;
    }
    // Desplazamiento animado hasta otra posición (10 px por dibujado), como el panel de las escenas.
    void setTargetDimensions(int x, int y, int w, int h);
    bool hasArrived() const;

    virtual void reveal() { revealed = true; }
    virtual void setReveal(bool value) { revealed = value; }
    virtual bool isRevealed() const { return revealed; }
    virtual bool useableAsScrollableElement() const { return true; }

    virtual void draw(Image& target);
    virtual void alignElements() {}
    // Estado propio que cambia su dibujo y no está en los campos comunes (p. ej. la barra de desplazamiento).
    virtual uint32_t visualKey() const { return 0; }

    // --- Ratón (UIElement.updateMouseInteraction) ---
    // Mira si el puntero está encima y qué botones se pulsan o sueltan. Un clic cuenta al soltar el botón sobre
    // el elemento en el que se pulsó; dos pulsaciones en 30 ticks son un doble clic (y la segunda no da clic).
    virtual void updateMouseInteraction();
    virtual void setMouseInteraction(bool hover, bool leftDown, bool rightDown, bool leftUp, bool rightUp, bool doubleClick);
    // Resaltado puesto por el mando o el teclado (sin ratón).
    void setHover(bool value) { setMouseInteraction(value, false, false, false, false, false); }
    bool isHover() const { return hover; }
    bool getHover() const { return hover; }
    bool getLeftDown() const { return leftDown_; }
    bool getRightDown() const { return rightDown_; }
    bool getLeftUp() const { return leftUp_; }
    bool getRightUp() const { return rightUp_; }
    bool getDoubleClicked() const { return doubleClick_; }
    void setAllowDoubleClick(bool value) { allowDoubleClick_ = value; }
    bool containsPoint(int px, int py) const {  // las mismas comparaciones que el original
        return x_ <= px && x_ + width() > px && y_ >= py && y_ - height() < py;
    }

    int horizontalPadding() const { return padding.left + padding.right; }
    int verticalPadding() const { return padding.top + padding.bottom; }

    Padding padding;
    Alignments alignments;
    bool stretchVertical = false;
    bool stretchHorizontal = false;
    bool fixedPosition = false;
    bool revealed = true;
    bool hidden = false;
    bool yieldToTooltips = true;  // con el puntero sobre una descripción emergente, este elemento no lo ve
    BehaviourColor backgroundColors;
    BehaviourColor foregroundColors;
    // Imágenes: no son del elemento (vienen de la caché de Assets o de quien crea el elemento).
    const Image* backgroundTexture = nullptr;
    const Image* backgroundTextureHover = nullptr;
    const Image* backgroundTexturePressed = nullptr;
    const Image* foregroundTexture = nullptr;

protected:
    virtual void drawForegroundShadow(Image& target, int x, int y);
    bool hover = false;
    bool leftDown_ = false, rightDown_ = false, leftUp_ = false, rightUp_ = false, doubleClick_ = false;
    bool focus_ = false;
    bool allowDoubleClick_ = true;
    bool doubleClickCooldown_ = false;
    int mouseTimer_ = -1;  // CountDownClock(30) del doble clic; -1 = sin empezar

private:
    void arrive();
    void drawColorBackground(Color32 color, Image& target);

    int x_ = 0, y_ = 0, width_ = 0, height_ = 0;
    bool hasTarget_ = false;
    int targetX_ = 0, targetY_ = 0;
    std::unique_ptr<Image> colorBackground_;
};

// UICanvas: un elemento que contiene otros (es su dueño).
class UICanvas : public UIElement {
public:
    using UIElement::UIElement;

    UIElement* add(std::unique_ptr<UIElement> element);
    template <class T>
    T* addNew(std::unique_ptr<T> element) {
        T* raw = element.get();
        add(std::move(element));
        return raw;
    }
    std::vector<std::unique_ptr<UIElement>>& elements() { return elements_; }
    const std::vector<std::unique_ptr<UIElement>>& elements() const { return elements_; }
    virtual void clearElements() { elements_.clear(); }
    void removeLastElement();

    void draw(Image& target) override;
    void reveal() override;
    void setReveal(bool value) override;
    bool isRevealed() const override;
    void alignElements() override;
    void setMouseInteraction(bool hover, bool leftDown, bool rightDown, bool leftUp, bool rightUp, bool doubleClick) override;

protected:
    int drawXAnchor() const;

private:
    std::vector<std::unique_ptr<UIElement>> elements_;
};

class UICanvasVertical : public UICanvas {
public:
    using UICanvas::UICanvas;
    int width() const override;
    int height() const override;
    void alignElements() override;
};

class UICanvasHorizontal : public UICanvas {
public:
    using UICanvas::UICanvas;
    int width() const override;
    int height() const override;
    void alignElements() override;
};

// Firma de todo lo que cambia el dibujo de un elemento y sus hijos (posición, tamaño, resaltado, pulsado,
// imágenes, colores…). Si no cambia, volver a dibujarlo daría lo mismo: sirve para no recomponer sin motivo.
// (Si una imagen cambia de contenido sin cambiar de dirección, quien la cambia debe tenerlo en cuenta.)
uint64_t visualSignature(const UIElement& element);

// UIImage: un elemento cuyo primer plano es una imagen.
class UIImage : public UIElement {
public:
    using UIElement::UIElement;
    explicit UIImage(const Image* image) {
        foregroundTexture = image;
        if (image) setDimensions(0, 0, image->width(), image->height());
    }
};

}  // namespace skald::ui
