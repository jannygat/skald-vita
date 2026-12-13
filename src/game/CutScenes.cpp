#include "game/CutScenes.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/Log.h"
#include "game/GameData.h"
#include "game/Parallax.h"
#include "ui/UITextBlock.h"

namespace skald {

namespace {

constexpr int kWidth = 480, kHeight = 270;

// CountDownClock
struct Clock {
    int timer = 0, maxTimer = 0;
    bool looping = true;
    Clock(int max = 0, bool loop = true) : timer(max), maxTimer(max), looping(loop) {}
    bool isZero() const { return timer <= 0; }
    void tick() {
        if (timer <= 0) {
            if (looping) timer = maxTimer;
        } else {
            --timer;
        }
    }
};

Color32 colorOf(const GameData& data, const char* id, Color32 fallback) {
    const ColorDef* c = data.color(id);
    return c ? c->color : fallback;
}

}  // namespace

// CutScene: espera 'delay' ticks y luego dura 'hangTime'.
class CutScenes::Scene {
public:
    virtual ~Scene() = default;
    virtual void draw(Image& target, const ScriptFn& process) = 0;
    bool isDead() const { return hang_.isZero(); }
    virtual std::string exitTrigger() const { return ""; }
    virtual std::string nextScene() const { return ""; }

protected:
    // CutsceneTextHeader: MediumFont blanca con sombra negra que se descubre poco a poco.
    static std::unique_ptr<ui::UITextBlock> makeHeader(Assets& assets, const GameData& data, const std::string& text, int x, int y) {
        auto header = std::make_unique<ui::UITextBlock>(assets, x, y, kWidth - (x + 20), 200, colorOf(data, "COL_White", kWhite),
                                                        data.font("FON_MediumFont"));
        header->setContent(text);
        header->setLetterShadowColor(colorOf(data, "COL_Black", kBlack));
        header->setReveal(false);
        return header;
    }
    void update() {
        if (delay()) delay_.tick();
        else updateHangTimer();
    }
    virtual void updateHangTimer() { hang_.tick(); }
    bool delay() const { return !delay_.isZero(); }

    Clock hang_{180, false};
    Clock delay_{30, false};
};

namespace {

// CutSceneTextCard: un rótulo en el centro.
class TextCard : public CutScenes::Scene {
public:
    TextCard(Assets& assets, const GameData& data, const std::string& text) : header_(makeHeader(assets, data, text, 160, 135)) {}
    void draw(Image& target, const CutScenes::ScriptFn&) override {
        update();
        if (!delay()) {
            header_->reveal();
            header_->draw(target);
        }
    }

private:
    std::unique_ptr<ui::UITextBlock> header_;
};

// CutSceneGameWin: la imagen "GameWin" arriba y el texto (MediumFont blanca centrada) en (32, 220, 416 x 300). Su
// reloj no avanza: se queda para siempre (el juego termina aquí).
class GameWin : public CutScenes::Scene {
public:
    GameWin(Assets& assets, const GameData& data, const std::string& text) {
        background_ = std::make_unique<ui::UIElement>();
        background_->backgroundTexture = assets.image("images/backgrounds/gamewin");
        if (const Image* bg = background_->backgroundTexture) background_->setDimensions(0, 270, bg->width(), bg->height());
        text_ = std::make_unique<ui::UITextBlock>(assets, 32, 220, 416, 300, colorOf(data, "COL_White", kWhite), data.font("FON_MediumFont"));
        text_->setLetterShadowColor(colorOf(data, "COL_Black", kBlack));
        text_->alignments.horizontal = ui::HAlign::Center;
        text_->setContent(text);
    }
    void draw(Image& target, const CutScenes::ScriptFn&) override {
        background_->draw(target);
        text_->draw(target);
    }

protected:
    void updateHangTimer() override {}

private:
    std::unique_ptr<ui::UIElement> background_;
    std::unique_ptr<ui::UITextBlock> text_;
};

// CutSceneAnimated: capas que se desplazan y, abajo, sus textos uno tras otro (separados por '*').
class Animated : public CutScenes::Scene {
public:
    Animated(Assets& assets, const GameData& data, const EffectColors& colors, const CutSceneDef& raw, const CutScenes::ScriptFn& process,
             std::string& music)
        : assets_(assets), data_(data), parallax_(assets, colors) {
        delayLength_ = raw.delay;
        duration_ = raw.duration;
        hang_ = Clock(duration_, false);
        delay_ = Clock(delayLength_, false);
        nextScene_ = raw.nextCutScene;
        exitTrigger_ = raw.exitTrigger;
        if (!raw.descriptionLine.empty()) {
            size_t start = 0;
            while (true) {  // string.Split('*')
                const size_t star = raw.descriptionLine.find('*', start);
                strings_.push_back(raw.descriptionLine.substr(start, star == std::string::npos ? std::string::npos : star - start));
                if (star == std::string::npos) break;
                start = star + 1;
            }
            setHeader(process);
        }
        if (!raw.musicPath.empty()) music = raw.musicPath;
        parallax_.setBasePath(raw.folderPath);
        for (const CutSceneDef::Layer& layer : raw.layers) parallax_.addLayer(layer);
        parallax_.setParallaxSpeedRatio(raw.parSpeedRatio);
        if (raw.arrivalScroll) parallax_.toggleArrivalScroll();
    }

    void draw(Image& target, const CutScenes::ScriptFn& process) override {
        process_ = &process;
        update();
        if (!delay()) {
            // ParallaxControl.drawAndGetOutput (su lienzo no se borra nunca) y encima el texto.
            parallax_.drawAndGetOutput().drawOnto(target, 0, 0);
            if (header_) {
                header_->reveal();
                header_->draw(target);
            }
        }
        process_ = nullptr;
    }
    std::string exitTrigger() const override { return exitTrigger_; }
    std::string nextScene() const override { return nextScene_; }

private:
    bool moreStrings() const { return stringIndex_ < strings_.size(); }
    void setHeader(const CutScenes::ScriptFn& process) {
        if (!moreStrings()) return;
        header_ = makeHeader(assets_, data_, process(strings_[stringIndex_]), 120, 40);
        ++stringIndex_;
    }
    void updateHangTimer() override {
        hang_.tick();
        if (hang_.isZero() && moreStrings()) {
            if (header_) {
                hang_ = Clock(delayLength_);
                header_.reset();
            } else {
                hang_ = Clock(duration_);
                if (process_) setHeader(*process_);
            }
        }
    }

    Assets& assets_;
    const GameData& data_;
    ParallaxControl parallax_;
    std::unique_ptr<ui::UITextBlock> header_;
    std::vector<std::string> strings_;
    size_t stringIndex_ = 0;
    int delayLength_ = 0, duration_ = 0;
    std::string nextScene_, exitTrigger_;
    const CutScenes::ScriptFn* process_ = nullptr;
};

}  // namespace

CutScenes::CutScenes(Assets& assets, const GameData& data, const EffectColors& colors)
    : assets_(assets), data_(data), colors_(colors) {}

CutScenes::~CutScenes() = default;

void CutScenes::clear() { scenes_.clear(); }

void CutScenes::addTextCard(const std::string& text) { scenes_.push_back(std::make_unique<TextCard>(assets_, data_, text)); }

void CutScenes::addGameWin(const std::string& text) { scenes_.push_back(std::make_unique<GameWin>(assets_, data_, text)); }

void CutScenes::addAnimated(const std::string& id, const ScriptFn& process) {
    if (id.empty()) return;
    const CutSceneDef* def = data_.cutScene(id);
    if (!def) {
        logError("No existe la escena animada %s", id.c_str());
        return;
    }
    scenes_.push_back(std::make_unique<Animated>(assets_, data_, colors_, *def, process, music_));
}

void CutScenes::tick(Image& target, const ScriptFn& process) {
    target.clear(kBlack);
    if (scenes_.empty()) return;
    Scene* scene = scenes_.back().get();
    scene->draw(target, process);
    if (scene->isDead()) {
        process(scene->exitTrigger());
        addAnimated(scene->nextScene(), process);
        for (auto it = scenes_.begin(); it != scenes_.end(); ++it) {
            if (it->get() == scene) {
                scenes_.erase(it);
                break;
            }
        }
    }
}

}  // namespace skald
