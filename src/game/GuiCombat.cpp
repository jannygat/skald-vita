// La interfaz de combate (GUIControlCombat / ButtonRowClass): rótulo grande, fila de órdenes, contador de
// acciones, lista de iniciativa, botón contextual, cambio de arma y textos tácticos (HoverElementControl).
#include <algorithm>

#include "game/AbilityGrid.h"
#include "game/Character.h"
#include "game/Gui.h"

namespace skald {

namespace {

Color32 paletteColor(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

constexpr int kInitiativeRestingX = -41;  // UIInitiativeList.restingX

}  // namespace

void Gui::setBigHeader(const std::string& text) {
    // GUIControl.setBigHeader: un LargeHeader nuevo (62, 141, 300, 10, BigFont) que se descubre poco a poco.
    if (text.empty()) {
        if (bigHeader_) {
            bigHeader_.reset();
            topDirty_ = true;
        }
        return;
    }
    bigHeader_ = std::make_unique<ui::UITextBlock>(assets_, 62, 141, 300, 10, kTransparent, data_.font("FON_BigFont"));
    bigHeader_->alignments.horizontal = ui::HAlign::Center;
    const Color32 black = paletteColor(data_, "COL_Black", kBlack);
    bigHeader_->foregroundColors.outlineMain = black;
    bigHeader_->foregroundColors.shadowMain = black;
    bigHeader_->setContent(text);
    bigHeader_->setReveal(false);
    topDirty_ = true;
}

void Gui::setTargetingHeader(const std::string& text) {
    // GUIControlCombatEffectTargeting.setBigHeader: UITextBlock(188, 40, 0, 50, blanco, MediumFont), centrado.
    if (text.empty()) {
        setBigHeader("");
        return;
    }
    const ColorDef* white = data_.color("COL_White");
    bigHeader_ = std::make_unique<ui::UITextBlock>(assets_, 188, 40, 0, 50, white ? white->color : kWhite, data_.font("FON_MediumFont"));
    bigHeader_->stretchHorizontal = true;
    bigHeader_->alignments.vertical = ui::VAlign::Top;
    bigHeader_->alignments.horizontal = ui::HAlign::Center;
    bigHeader_->setContent(text);
    bigHeader_->setLetterShadowColor(paletteColor(data_, "COL_Black", kBlack));
    topDirty_ = true;
}

void Gui::setAbilitySelectorGrid(std::unique_ptr<CombatAbilityGrid> grid) {
    if (!grid && !abilityGrid_) return;
    abilityGrid_ = std::move(grid);
    abilityGridHover_ = -1;
    topDirty_ = true;
}

void Gui::updateAbilitySelectorGrid() {
    if (!abilityGrid_) return;
    abilityGrid_->update();
    if (abilityGrid_->hoverIndex() != abilityGridHover_ || abilityGrid_->leftClickIndex() != -1) {
        abilityGridHover_ = abilityGrid_->hoverIndex();
        topDirty_ = true;
    }
}

void Gui::setAbilitySelectorGridText(const std::string& text) {
    if (!abilityGrid_ || abilityGrid_->text() == text) return;
    abilityGrid_->setTextBlock(text);
    topDirty_ = true;
}

void Gui::resetCombatButtons() {
    if (!combatRow_) return;
    combatRow_.reset();
    combatButtons_.clear();
    combatHoverTexts_.clear();
    topDirty_ = true;
}

void Gui::setCombatButtons(const std::vector<ActionButton>& list) {
    // ButtonRowClass.setCombatOrderButtonRow: UIImageCombatButtonControl(107, 200, 16, 9), siempre 9 botones.
    constexpr int kButtons = 9;
    if (!combatRow_) {
        combatRow_ = std::make_unique<ui::UICanvasHorizontal>(107, 19, 200, 16);
        combatButtons_.clear();
        combatButtons_.resize(kButtons);
        combatHoverTexts_.assign(kButtons, "An option!");
        for (int i = 0; i < kButtons; ++i) {
            auto button = std::make_unique<ui::UIImage>(100, 250, 19, 0);
            button->padding.left = 0;
            button->padding.top = 8;
            button->alignments.horizontal = ui::HAlign::Center;
            button->alignments.vertical = ui::VAlign::Center;
            button->backgroundTexture = assets_.image("images/guiicons/combatmenubuttons/menubarbox");
            button->backgroundTextureHover = assets_.image("images/guiicons/combatmenubuttons/menubarboxhover");
            ButtonSlot& slot = combatButtons_[static_cast<size_t>(i)];
            // setData(): el fondo con el número y sin icono.
            const Image* base = assets_.image("images/guiicons/combatmenubuttons/menubarbackground");
            slot.foreground = std::make_unique<Image>(base ? *base : Image(20, 20));
            if (const Image* digit = assets_.image("images/guiicons/combatmenubuttons/digits/" + std::to_string(i + 1))) {
                digit->drawOnto(*slot.foreground, 2, 11);
            }
            button->foregroundTexture = slot.foreground.get();
            slot.element = combatRow_->addNew(std::move(button));
        }
        combatRow_->alignElements();
        topDirty_ = true;
    }
    for (size_t i = 0; i < list.size() && i < combatButtons_.size(); ++i) {
        ButtonSlot& slot = combatButtons_[i];
        combatHoverTexts_[i] = list[i].hoverText;
        if (slot.icon == list[i].icon) continue;
        // UIImageButton.setData: el icono se pinta encima (en (2,2)) y luego el número.
        if (const Image* icon = assets_.image("images/guiicons/combatmenubuttons/" + list[i].icon)) icon->drawOnto(*slot.foreground, 2, 2);
        if (const Image* digit = assets_.image("images/guiicons/combatmenubuttons/digits/" + std::to_string(i + 1))) {
            digit->drawOnto(*slot.foreground, 2, 11);
        }
        slot.icon = list[i].icon;
        topDirty_ = true;
    }
}

int Gui::updateCombatButtons() {
    if (!combatRow_ || ui::mouse().x < 0) return -1;
    int clicked = -1;
    auto& list = combatRow_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        const bool wasHover = list[i]->isHover(), wasDown = list[i]->getLeftDown();
        list[i]->updateMouseInteraction();
        if (list[i]->isHover() != wasHover || list[i]->getLeftDown() != wasDown) topDirty_ = true;
        if (list[i]->getLeftUp()) clicked = static_cast<int>(i);
    }
    return clicked;
}

std::string Gui::combatButtonHoverText() const {
    // UIButtonControlBase.getHoverText
    if (!combatRow_) return "";
    auto& list = combatRow_->elements();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i]->isHover()) return combatHoverTexts_[i];
    }
    return "";
}

bool Gui::hoveringOverCombatTabs() const {
    auto hovering = [](const ui::UICanvas* row) {
        if (!row) return false;
        for (const auto& e : row->elements()) {
            if (e->isHover()) return true;
        }
        return false;
    };
    return hovering(combatRow_.get()) || hovering(weaponSwap_.get()) || (abilityGrid_ && abilityGrid_->hoverIndex() != -1);
}

void Gui::setActionCounter(const Character* c, int timeCost) {
    // UIActionCounter.update: ataques gastados, ataques, movimientos y movimientos gastados, de arriba abajo.
    if (!c) {
        if (actionCounter_) {
            actionCounter_.reset();
            topDirty_ = true;
        }
        return;
    }
    if (--actionBlink_ < 0) actionBlink_ = 60;  // blinkTimer (CountDownClock(60))
    const bool flag = actionBlink_ < 30;
    const int maxAttacks = c->maxAttacks(), attacks = c->remainingAttacks(), moves = c->remainingCombatMoves(), maxMoves = c->maxMoves();
    // Lo que gastaría la habilidad elegida, parpadeando (FullRound: todo; MoveEquivalent: los movimientos, o el
    // ataque si ya no quedan).
    const bool blinkAttacks = flag && (timeCost == 2 || (timeCost == 1 && moves == 0));
    const bool blinkMoves = flag && (timeCost == 2 || timeCost == 1);
    const uint64_t key = (static_cast<uint64_t>(maxAttacks & 0xFF) << 24) | (static_cast<uint64_t>(attacks & 0xFF) << 16) |
                         (static_cast<uint64_t>(moves & 0xFF) << 8) | static_cast<uint64_t>(maxMoves & 0xFF) |
                         (static_cast<uint64_t>(blinkAttacks) << 32) | (static_cast<uint64_t>(blinkMoves) << 33);
    if (actionCounter_ && key == actionCounterKey_) return;
    actionCounterKey_ = key;
    actionCounter_ = std::make_unique<ui::UICanvasVertical>(364, 14, 11, 0);
    actionCounter_->stretchVertical = true;
    auto add = [&](const char* path, int count) {
        for (int i = 0; i < count; ++i) actionCounter_->add(std::make_unique<ui::UIImage>(assets_.image(path)));
    };
    add("images/guiicons/misccombatui/actionpointattackspent", maxAttacks - attacks);
    add(blinkAttacks ? "images/guiicons/misccombatui/actionpointattackspent" : "images/guiicons/misccombatui/actionpointattack", attacks);
    add(blinkMoves ? "images/guiicons/misccombatui/actionpointattackspent" : "images/guiicons/misccombatui/actionpointmovement", moves);
    add("images/guiicons/misccombatui/actionpointmovementspent", maxMoves - moves);
    actionCounter_->setY(14 + actionCounter_->height());
    actionCounter_->alignElements();
    topDirty_ = true;
}

void Gui::clearInitiativeList() {
    if (!initiativeList_) return;
    initiativeList_.reset();
    initiativeShown_.clear();
    initiativeHover_ = nullptr;
    topDirty_ = true;
}

void Gui::setInitiativeList(const std::vector<Character*>& list, const Character* current) {
    // UIInitiativeList.setButtons: un botón por personaje (60x12) con el nombre (9 letras como mucho).
    const std::vector<const Character*> shown(list.begin(), list.end());
    if (!initiativeList_ || shown != initiativeShown_ || current != initiativeCurrent_) {
        initiativeShown_ = shown;
        initiativeCurrent_ = current;
        initiativeList_ = std::make_unique<ui::UICanvasVertical>(initiativeX_, 100, 0, 0);
        initiativeList_->stretchHorizontal = true;
        initiativeList_->stretchVertical = true;
        const Color32 grayLight = paletteColor(data_, "COL_GrayLight", Color32{178, 178, 178, 255});
        for (const Character* c : shown) {
            const bool isCurrent = c == current;
            auto button = std::make_unique<ui::UITextBlock>(assets_, 0, 0, 60, 12, grayLight, data_.font("FON_TinyFont"));
            std::string bg;
            if (c->isHostile()) bg = isCurrent ? "initiativeenemyselected" : "initiativeenemy";
            else if (c->isPC()) bg = isCurrent ? "initiativepcselected" : "initiativepc";
            else bg = isCurrent ? "initiativeallyselected" : "initiativeally";
            button->backgroundTexture = assets_.image("images/guiicons/misccombatui/" + bg);
            if (c->isHostile()) button->foregroundColors.hover = paletteColor(data_, "COL_RedLight", Color32{187, 119, 109, 255});
            else if (c->isPC()) button->foregroundColors.hover = paletteColor(data_, "COL_GreenLight", Color32{169, 255, 159, 255});
            else button->foregroundColors.hover = paletteColor(data_, "COL_Cyan", Color32{117, 206, 200, 255});
            button->padding.top = 3;
            button->padding.left = 2;
            std::string name = c->name();
            if (name.size() > 9) name = name.substr(0, 9) + ".";  // TextTools.adjustStringLength
            button->setContent(name);
            initiativeList_->add(std::move(button));
        }
        topDirty_ = true;
    }
    initiativeList_->setPosition(initiativeX_, 135 + initiativeList_->height() / 2);
    initiativeList_->alignElements();
    // setHover: el que está bajo el ratón (y la lista asoma entera).
    const Character* hovered = nullptr;
    auto& elements = initiativeList_->elements();
    for (size_t i = 0; i < elements.size(); ++i) {
        const bool wasHover = elements[i]->isHover();
        elements[i]->updateMouseInteraction();
        if (elements[i]->isHover() != wasHover) topDirty_ = true;
        if (elements[i]->isHover() && !hovered) hovered = initiativeShown_[i];
    }
    initiativeHover_ = hovered;
    // setTargetDimensions + UIElement.arrive: 10 px por tick hacia 0 (asomada) o hacia -41.
    const int target = hovered ? 0 : kInitiativeRestingX;
    if (initiativeX_ != target) {
        initiativeX_ += initiativeX_ < target ? 10 : -10;
        if (initiativeX_ >= target - 10 && initiativeX_ <= target + 10) initiativeX_ = target;
        initiativeList_->setPosition(initiativeX_, 135 + initiativeList_->height() / 2);
        initiativeList_->alignElements();
        topDirty_ = true;
    }
}

void Gui::setContextualButton(const std::string& text, int y) {
    setContextualButton(text);
    if (contextualButton_ && contextualButton_->y() != y) {
        contextualButton_->setPosition(contextualButton_->x(), y);  // UIContextualButton.setY
        contextualButton_->alignElements();                         // (las letras van con él)
        topDirty_ = true;
    }
}

void Gui::setEffectSelector(const std::vector<Image>& portraits, bool allowFullParty) {
    // UIPartyEffectSelector: fondo "EffectSelector" en (33, 200), cabecera blanca y la fila de retratos centrada.
    const Image* bg = assets_.image("images/guiicons/effectselector");
    auto root = std::make_unique<ui::UICanvasVertical>();
    root->backgroundTexture = bg;
    root->setPosition(33, 200);
    root->setWidth(bg ? bg->width() : 200);
    root->setHeight(bg ? bg->height() : 80);
    auto header = std::make_unique<ui::UITextBlock>(assets_, 0, 0, root->width(), 16, paletteColor(data_, "COL_White", kWhite),
                                                    data_.font("FON_MediumFont"));
    header->padding.top = 8;
    header->padding.bottom = 8;
    header->setLetterShadowColor(paletteColor(data_, "COL_Black", kBlack));
    header->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    header->setContent("Select a target!");
    root->add(std::move(header));
    auto row = std::make_unique<ui::UICanvasHorizontal>();
    row->setWidth(root->width());
    row->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
    effectPortraits_.clear();
    const Image* overlay = assets_.image("images/portraits/selectorfull");
    for (size_t i = 0; i < portraits.size(); ++i) {
        EffectPortrait p;
        p.notSelected = Image(40, 40);
        portraits[i].drawOnto(p.notSelected, 0, 0);
        p.selected = p.notSelected;
        if (overlay) overlay->drawOnto(p.selected, 0, 0);
        p.toggled = i == 0 || allowFullParty;
        auto element = std::make_unique<ui::UIElement>();
        element->padding.left = 4;
        element->padding.right = 4;
        element->stretchHorizontal = element->stretchVertical = true;
        p.element = row->addNew(std::move(element));
        effectPortraits_.push_back(std::move(p));
    }
    for (EffectPortrait& p : effectPortraits_) p.element->backgroundTexture = p.toggled ? &p.selected : &p.notSelected;
    root->add(std::move(row));
    root->alignElements();
    effectSelector_ = std::move(root);
    effectAllowFull_ = allowFullParty;
    topDirty_ = true;
}

void Gui::clearEffectSelector() {
    if (!effectSelector_) return;
    effectSelector_.reset();
    effectPortraits_.clear();
    topDirty_ = true;
}

void Gui::updateEffectSelector(int step) {
    // PortraitRow.update: un clic alterna el retrato; si solo se puede uno, los demás se desmarcan.
    if (!effectSelector_) return;
    for (EffectPortrait& p : effectPortraits_) p.element->updateMouseInteraction();
    bool changed = false;
    for (EffectPortrait& p : effectPortraits_) {
        if (p.element->getLeftUp()) {
            p.toggled = !p.toggled;
            changed = true;
        }
        if (!p.toggled || effectAllowFull_) continue;
        for (EffectPortrait& other : effectPortraits_) {
            if (&other != &p && other.toggled) {
                other.toggled = false;
                changed = true;
            }
        }
    }
    // Añadido nuestro (mando): en los de uno, la cruceta pasa al anterior o al siguiente.
    if (step != 0 && !effectAllowFull_ && !effectPortraits_.empty()) {
        const int n = static_cast<int>(effectPortraits_.size());
        int index = 0;
        for (int i = 0; i < n; ++i) {
            if (effectPortraits_[static_cast<size_t>(i)].toggled) index = i;
        }
        index = (index + step + n) % n;
        for (int i = 0; i < n; ++i) effectPortraits_[static_cast<size_t>(i)].toggled = i == index;
        changed = true;
    }
    if (!changed) return;
    for (EffectPortrait& p : effectPortraits_) p.element->backgroundTexture = p.toggled ? &p.selected : &p.notSelected;
    topDirty_ = true;
}

std::vector<int> Gui::effectSelectorSelection() const {
    std::vector<int> list;
    for (size_t i = 0; i < effectPortraits_.size(); ++i) {
        if (effectPortraits_[i].toggled) list.push_back(static_cast<int>(i));
    }
    return list;
}

void Gui::setContextualButton(const std::string& text) {
    if (text.empty()) {
        if (contextualButton_) {
            contextualButton_.reset();
            topDirty_ = true;
        }
        return;
    }
    if (!contextualButton_) {
        // UIContextualButton: UITextBlock(133, 20, 100, 0, Yellow, MediumFont) sobre "ContextualButton".
        contextualButton_ = std::make_unique<ui::UITextBlock>(assets_, 133, 20, 100, 0,
                                                              paletteColor(data_, "COL_Yellow", Color32{237, 241, 113, 255}),
                                                              data_.font("FON_MediumFont"));
        contextualButton_->backgroundTexture = assets_.image("images/guiicons/contextualbutton");
        contextualButton_->foregroundColors.hover = paletteColor(data_, "COL_White", kWhite);
        contextualButton_->foregroundColors.leftClicked = paletteColor(data_, "COL_Cyan", Color32{117, 206, 200, 255});
        contextualButton_->foregroundColors.shadowMain = paletteColor(data_, "COL_Black", kBlack);
        if (contextualButton_->backgroundTexture) contextualButton_->setWidth(contextualButton_->backgroundTexture->width());
        contextualButton_->padding.top = 2;
        contextualButton_->alignments = ui::Alignments{ui::VAlign::Top, ui::HAlign::Center};
        topDirty_ = true;
    }
    if (contextualButton_->content() != text) {
        contextualButton_->setContent(text);
        topDirty_ = true;
    }
}

bool Gui::updateContextualButton() {
    if (!contextualButton_) return false;
    const bool wasHover = contextualButton_->isHover(), wasDown = contextualButton_->getLeftDown();
    contextualButton_->updateMouseInteraction();
    if (contextualButton_->isHover() != wasHover || contextualButton_->getLeftDown() != wasDown) topDirty_ = true;
    return contextualButton_->getLeftUp();
}

bool Gui::contextualButtonHover() const { return contextualButton_ && contextualButton_->isHover(); }

bool Gui::pointerOverOverlandControls() const {
    if (buttonRow_) {
        for (const auto& e : buttonRow_->elements()) {
            if (e->isHover()) return true;
        }
    }
    if (mainMenuVisible_ && mainMenuButton_ && mainMenuButton_->isHover()) return true;
    return contextualButtonHover();
}

int Gui::updateWeaponSwap(Character* c) {
    // ButtonRowClass.setAndUpdateWeaponSwapControl -> UIWeaponSwapControl(60, 19, 40, 16) con 2 botones.
    if (!c) {
        if (weaponSwap_) {
            weaponSwap_.reset();
            weaponIconKey_.clear();
            topDirty_ = true;
        }
        return -1;
    }
    if (!weaponSwap_) {
        weaponSwap_ = std::make_unique<ui::UICanvasHorizontal>(60, 19, 40, 16);
        for (int i = 0; i < 2; ++i) {
            auto button = std::make_unique<ui::UIImage>(100, 250, 19, 0);
            button->padding.left = 2;
            button->padding.top = 8;
            button->alignments.horizontal = ui::HAlign::Center;
            button->alignments.vertical = ui::VAlign::Center;
            weaponSwap_->add(std::move(button));
        }
        weaponSwap_->alignElements();
        topDirty_ = true;
    }
    int pressed = -1;
    auto& buttons = weaponSwap_->elements();
    if (ui::mouse().x >= 0) {
        for (size_t i = 0; i < buttons.size(); ++i) {
            const bool wasHover = buttons[i]->isHover();
            buttons[i]->updateMouseInteraction();
            if (buttons[i]->isHover() != wasHover) topDirty_ = true;
            if (buttons[i]->getLeftUp()) pressed = static_cast<int>(i);
        }
    }
    if (pressed == 0) c->toggleMeleeWeapon();
    else if (pressed == 1) c->toggleRangedWeapon();
    // Iconos: solo si tiene un arma a distancia; el del arma en uso, con contorno amarillo.
    const Item* melee = c->currentMeleeWeapon();
    const Item* ranged = c->currentRangedWeapon();
    const Item* current = c->currentWeapon();
    int ammo = 0;
    if (const Item* a = c->currentAmmo(); a && c->inventory() && c->inventory()->itemCount(a->id()) > 0) ammo = a->count();
    const bool meleeCurrent = !current || !current->isRangedWeapon();
    const std::string key = ranged ? (melee ? melee->id() : "-") + "|" + ranged->id() + "|" + std::to_string(ammo) + "|" + (meleeCurrent ? "m" : "r") : "";
    if (key != weaponIconKey_) {
        weaponIconKey_ = key;
        topDirty_ = true;
        for (int i = 0; i < 2; ++i) weaponIcons_[i].reset();
        if (ranged) {
            const Color32 yellow = paletteColor(data_, "COL_Yellow", Color32{237, 241, 113, 255});
            auto make = [&](const Item* item, bool isCurrent, bool showAmmo) {
                const Image* base = assets_.image("images/guiicons/combatmenubuttons/itembutton");
                auto out = std::make_unique<Image>(base ? *base : Image(19, 16));
                const Image* src = item ? assets_.image(item->iconPath()) : assets_.image("images/inventoryicons/fist");
                if (!src) src = assets_.image("images/inventoryicons/generic");
                if (!src) return out;
                Image icon = *src;
                if (showAmmo) {
                    if (ammo < 10) {
                        if (const Image* d = assets_.image("images/guiicons/combatmenubuttons/digits/" + std::to_string(ammo))) d->drawOnto(icon, 10, 0);
                    } else if (const Image* plus = assets_.image("images/guiicons/inventoryui/pluss")) {
                        plus->drawOnto(icon, 0, 0);
                    }
                }
                icon.drawOnto(*out, 3, 3);
                if (isCurrent) icon.outline(yellow).drawOnto(*out, 2, 2);
                return out;
            };
            weaponIcons_[0] = make(melee, meleeCurrent, false);
            weaponIcons_[1] = make(ranged, current && current->isRangedWeapon(), true);
        }
        for (int i = 0; i < 2; ++i) buttons[static_cast<size_t>(i)]->foregroundTexture = weaponIcons_[i].get();
    }
    return pressed;
}

namespace {

// HoverText.HoverTextElement: una línea que se estira a lo ancho (alto 16) con sombra.
std::unique_ptr<ui::UITextBlock> hoverTextElement(Assets& assets, const std::string& content, const Font& font, Color32 color,
                                                  Color32 shadow) {
    auto block = std::make_unique<ui::UITextBlock>(assets, 0, 0, 0, 16, color, font);
    block->stretchHorizontal = true;
    block->setReveal(false);
    block->foregroundColors.shadowMain = shadow;
    block->setContent(content);
    return block;
}

}  // namespace

void Gui::addHoverText(const std::string& header, const std::string& description, bool red) {
    // HoverText (blanca, sombra gris oscura) y HoverTextRed (roja, sombra negra, 240 ticks): el título con
    // MediumFont y debajo el texto con TinyFont. Al añadirlas al panel ya salen enteras.
    HoverElement e;
    e.hangtime = red ? 240 : 180;
    e.canvas = std::make_unique<ui::UICanvasVertical>();
    const Color32 color = red ? paletteColor(data_, "COL_RedLight", kWhite) : paletteColor(data_, "COL_White", kWhite);
    const Color32 shadow = red ? paletteColor(data_, "COL_Black", kBlack) : paletteColor(data_, "COL_GrayDark", kBlack);
    e.canvas->setPosition(16, 250);
    e.canvas->add(hoverTextElement(assets_, header, data_.font("FON_MediumFont"), color, shadow));
    e.canvas->add(hoverTextElement(assets_, description, data_.font("FON_TinyFont"), color, shadow));
    hoverLists_[kHoverPrimary].push_back(std::move(e));
    popupDirty_ = true;
}

void Gui::addHoverImage(const std::string& path) {
    const Image* source = assets_.image("images/guiicons/" + path);
    if (!source) return;
    HoverElement e;
    e.hangtime = 240;
    e.fadeThreshold = 60;
    e.flashTimer = 30;  // CountDownClock(30)
    e.image = std::make_unique<Image>(*source);
    e.canvas = std::make_unique<ui::UICanvasVertical>();
    e.canvas->backgroundTexture = e.image.get();
    e.canvas->setDimensions(16, 16 + source->height(), source->width(), source->height());
    hoverLists_[kHoverSecondary].push_back(std::move(e));
    popupDirty_ = true;
}

void Gui::addTacticalText(const std::string& text, int x, int y) {
    // TacticalHoverTextFlashing: MediumFont blanca con sombra negra que cambia de color cada 3 ticks, 60 ticks
    // (la línea de debajo va vacía).
    HoverElement e;
    e.hangtime = 60;
    e.flashing = true;
    e.canvas = std::make_unique<ui::UICanvasVertical>();
    const Color32 white = paletteColor(data_, "COL_White", kWhite), black = paletteColor(data_, "COL_Black", kBlack);
    e.canvas->add(hoverTextElement(assets_, text, data_.font("FON_MediumFont"), white, black));
    e.canvas->add(hoverTextElement(assets_, "", data_.font("FON_TinyFont"), white, black));
    e.canvas->setPosition(x, y);
    e.canvas->alignElements();
    hoverLists_[kHoverTactical].push_back(std::move(e));
    popupDirty_ = true;
}

void Gui::tickHoverElements() {
    // HoverElementControl.draw (solo si no hay imagen de escena): de cada lista, el primero se descubre, gasta un
    // tick de vida y se dibuja (si no ha llegado a su umbral de desvanecerse); el que muere se quita tras dibujarlo.
    if (mainImage_) {
        if (hoverDrawn_) popupDirty_ = true;  // (que desaparezcan de la capa)
        return;
    }
    for (auto& list : hoverLists_) {
        if (list.empty()) continue;
        HoverElement& e = list.front();
        if (e.image) {  // HoverImage.draw: CountDownClock(30) y alterna blanco / gris claro
            if (e.flashTimer <= 0) e.flashTimer = 30;
            else --e.flashTimer;
            if (e.flashTimer <= 0) {
                e.colorIndex = (e.colorIndex + 1) % 2;
                const Color32 c = e.colorIndex == 0 ? paletteColor(data_, "COL_White", kWhite)
                                                    : paletteColor(data_, "COL_GrayLight", Color32{178, 178, 178, 255});
                Color32* px = e.image->data();
                for (int i = 0, n = e.image->width() * e.image->height(); i < n; ++i) {
                    if (px[i].a != 0 && (px[i].r | px[i].g | px[i].b) != 0) px[i] = c;  // clearToColorIfNotBlack
                }
            }
        }
        e.canvas->reveal();
        if (e.hangtime > 0) --e.hangtime;
        if (e.flashing && --e.flashTimer <= 0) {
            e.flashTimer = 3;
            static const char* const kColors[4] = {"COL_White", "COL_Cyan", "COL_Yellow", "COL_GreenLight"};
            e.colorIndex = (e.colorIndex + 1) % 4;
            const Color32 c = paletteColor(data_, kColors[e.colorIndex], kWhite);
            for (auto& element : e.canvas->elements()) static_cast<ui::UITextBlock*>(element.get())->setLetterMainColor(c);
        }
        popupDirty_ = true;
    }
}

void Gui::drawCombat(Image& target) {
    // GUIControl.bakeOutputTexture: bigHeader, combatButtonRow, actionCounter, initiativeList, abilitySelectorGrid,
    // weaponSwapControl, contextualButton (en este orden).
    if (bigHeader_) bigHeader_->draw(target);
    if (combatRow_) combatRow_->draw(target);
    if (actionCounter_) actionCounter_->draw(target);
    if (initiativeList_) initiativeList_->draw(target);
    if (abilityGrid_) abilityGrid_->draw(target);
    if (weaponSwap_) weaponSwap_->draw(target);
    if (effectSelector_) effectSelector_->draw(target);
    if (contextualButton_) contextualButton_->draw(target);
}

}  // namespace skald
