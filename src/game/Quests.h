#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "game/DataList.h"

namespace skald {

class SaveData;

class GameData;
struct QuestDef;

// Lo que necesitan las misiones, el diario y los logros del resto del juego (DataControl).
class StoryServices {
public:
    virtual ~StoryServices() = default;
    // TextParser.processString sin "caller" (los textos y scripts de las misiones).
    virtual std::string processStoryString(const std::string& script) = 0;
    // HoverElementControl.addHoverText: aviso en la esquina del mapa ("Quest Started:", "Updated Journal:"…).
    virtual void addHoverText(const std::string& header, const std::string& description) = 0;
    // Quest.rewardQuest: equipo al inventario del grupo, oro (con "+N Gold"), experiencia y % del siguiente nivel.
    virtual void giveQuestReward(const std::string& loadout, int gold, int xp, int xpPercentage) = 0;
    virtual std::string printDayTime() = 0;  // Calendar.printDayTime
    // AchievementControl: habilidades que da un logro al protagonista.
    virtual void conferAbilitiesToMainCharacter(const std::vector<std::string>& abilityIds) = 0;
};

// Lo que enseñan las listas del diario, las misiones y las facciones (SkaldDataList / SkaldObjectList): las
// entradas con su texto, la elegida y la página.
struct StoryList {
    std::string name;
    DataList list;
    int current = -1;  // SkaldObjectList.currentObject (-1: getCurrentObject da la primera)
    int scroll = 0;    // SkaldObjectList.scrollIndex

    int count() const { return static_cast<int>(list.size()); }
    int currentIndex() const { return current < 0 && count() > 0 ? 0 : current; }
    void setScrollIndex(int index) {  // SkaldObjectList.setScrollIndex
        scroll = index;
        if (scroll < 0) scroll = 0;
        else if (scroll >= count()) scroll = count() - 1;
    }
    void setFirstObjectAsCurrentObject() {
        if (count() == 0) return;
        current = 0;
        setScrollIndex(0);
    }
};

// QuestControl: el estado de cada misión (abierta, empezada, completada, fallada, recompensada, cerrada) y la
// lista de las empezadas, en el orden en que se empezaron.
class QuestControl {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    QuestControl(const GameData& data, StoryServices& services);

    bool isStateOpen(const std::string& id);       // isCurrentQuestStateOpen
    bool isStateBegun(const std::string& id);      // isCurrentQuestStateBegun
    bool isStateCompleted(const std::string& id);  // isCurrentQuestStateCompleted
    bool isStateFailed(const std::string& id);
    bool isStateRewarded(const std::string& id);
    bool isActive(const std::string& id);
    bool isOpen(const std::string& id);
    bool isBegun(const std::string& id);
    bool isCompleted(const std::string& id);
    bool isFailed(const std::string& id);
    bool isRewarded(const std::string& id);
    bool evaluateSuccess(const std::string& id);

    std::string open(const std::string& id);
    std::string begin(const std::string& id);
    std::string fail(const std::string& id);
    std::string complete(const std::string& id);
    std::string seal(const std::string& id);
    std::string reward(const std::string& id);
    std::string completeAndReward(const std::string& id);  // DataControl.completeAndRewardQuest
    std::string aboutDescription(const std::string& id);
    void beginAll();

    // QuestControl.getQuestList: misiones principales y secundarias en curso (las últimas empezadas primero, con
    // sus submisiones debajo), completadas y falladas; elegida, la última en curso.
    StoryList questList();

private:
    struct Quest {
        const QuestDef* def = nullptr;
        std::string parent;  // setParent
        bool opened = false, about = false, begun = false, completed = false, terminated = false, failed = false,
             rewarded = false;

        bool isActive() const { return begun && !isFinished(); }
        bool isFinished() const { return rewarded || failed || terminated; }
        bool isSubquest() const { return !parent.empty(); }
    };

    Quest* get(const std::string& id);  // getQuest (sin distinguir mayúsculas)
    std::string name(const Quest& q) const;
    std::string listName(const Quest& q);
    std::string description(const Quest& q);
    int subquestDepth(const Quest& q);
    std::string process(const std::string& s) { return s.empty() ? "" : services_.processStoryString(s); }
    void appendQuestAndSubQuests(const std::vector<Quest*>& subquests, std::vector<Quest*>& target, Quest* current);

    const GameData& data_;
    StoryServices& services_;
    std::vector<Quest> quests_;
    std::unordered_map<std::string, size_t> index_;  // id en mayúsculas
    std::vector<Quest*> begun_;  // begunQuestsList (puede repetir: el original añade antes de mirar si se puede)
};

// Journal: las entradas del diario con su fecha y capítulo, y el capítulo actual.
class Journal {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    Journal(const GameData& data, StoryServices& services) : data_(data), services_(services) {}

    void addEntry(const std::string& id);
    bool contains(const std::string& id) const;
    void addAllEntries();
    void advanceChapter() { ++chapter_; }
    std::string currentChapterString() const;  // printCurrentChapterString: "Prologue" / "Chapter N"
    std::string name() const { return "Journal: " + currentChapterString(); }
    // getJournalDataList: por capítulos (el último primero), las entradas más nuevas arriba.
    StoryList journalList() const;

private:
    struct Entry {
        std::string id, date, chapter;
    };
    const GameData& data_;
    StoryServices& services_;
    std::vector<Entry> entries_;
    int chapter_ = -1;
};

// AchievementControl (sin Steam): el progreso de cada logro de esta partida; al completarse, el aviso, su script y
// sus habilidades.
class Achievements {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    Achievements(const GameData& data, StoryServices& services) : data_(data), services_(services) {}
    void set(const std::string& id);   // setAchievement
    void lock(const std::string& id);  // lockAchievement

private:
    struct Achievement {
        std::string id;
        int progress = 0;
        bool locked = false, fired = false;
    };
    Achievement* get(const std::string& id);  // tryToGetAchievement

    const GameData& data_;
    StoryServices& services_;
    std::vector<Achievement> list_;
};

}  // namespace skald
