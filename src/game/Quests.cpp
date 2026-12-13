#include "game/Quests.h"

#include <algorithm>

#include "core/Log.h"
#include "game/GameData.h"
#include "game/TextTools.h"

namespace skald {

namespace {

// SkaldBaseObject.isId: sin distinguir mayúsculas.
bool sameId(const std::string& a, const std::string& b) { return text::upper(a) == text::upper(b); }

bool containsTrue(const std::string& s) { return text::upper(s).find("TRUE") != std::string::npos; }

}  // namespace

// ---------------------------------------------------------------------------------------------
// QuestControl

QuestControl::QuestControl(const GameData& data, StoryServices& services) : data_(data), services_(services) {
    // populateQuestList: una por id (en mayúsculas) y, después, cada misión es la madre de sus descendientes
    // (como se recorren de arriba abajo, al final cada una queda con su madre directa).
    const std::vector<QuestDef>& list = data.quests();
    quests_.reserve(list.size());  // (begun_ guarda punteros)
    for (const QuestDef& def : list) {
        const std::string key = text::upper(def.id);
        if (index_.count(key)) continue;
        Quest q;
        q.def = &def;
        q.opened = def.open;
        index_.emplace(key, quests_.size());
        quests_.push_back(q);
    }
    for (const QuestDef& def : list) {
        for (const std::string& id : def.descendants) {
            if (Quest* q = get(id)) q->parent = def.id;
        }
    }
    for (const Quest& q : quests_) {  // validateParent
        if (!q.def->parentQuest.empty() && q.parent != q.def->parentQuest) {
            logError("Faulty parent for %s. Parent set to %s. Expected is %s", q.def->id.c_str(), q.parent.c_str(),
                     q.def->parentQuest.c_str());
        }
    }
}

QuestControl::Quest* QuestControl::get(const std::string& id) {
    if (id.empty()) {
        logError("Searching for quest with blank ID.");
        return nullptr;
    }
    auto it = index_.find(text::upper(id));
    if (it == index_.end()) {
        logError("Could not find Quest with ID: %s", text::upper(id).c_str());
        return nullptr;
    }
    return &quests_[it->second];
}

std::string QuestControl::name(const Quest& q) const { return q.def->title.empty() ? q.def->id : q.def->title; }

int QuestControl::subquestDepth(const Quest& q) {
    if (!q.isSubquest()) return 0;
    std::string parent = q.parent;
    int depth = 0;
    while (!parent.empty() && depth < 6) {
        ++depth;
        const Quest* p = get(parent);
        if (!p) return depth;
        parent = p->parent;
    }
    return depth;
}

std::string QuestControl::listName(const Quest& q) {
    // Quest.getListName: las submisiones van sangradas con "~", "*" o "-" y, al terminar, [C], [S] o [F].
    std::string s = name(q);
    if (q.isSubquest()) {
        const int depth = subquestDepth(q);
        s = (depth == 1 ? "~ " : depth == 2 ? "* " : "- ") + s;
        for (int i = 0; i < depth; ++i) s = " " + s;
        if (q.isFinished()) s += q.terminated ? " [C]" : !q.failed ? " [S]" : " [F]";
    }
    return s;
}

std::string QuestControl::description(const Quest& q) {
    // Quest.getDescription: el registro de lo que ha pasado con la misión.
    const QuestDef& d = *q.def;
    std::string s;
    if (q.failed && !d.failedLogString.empty()) {
        s += d.failedLogString;
    } else {
        if (q.begun) s += d.begunLogString.empty() ? std::string("Quest begun.") : process(d.begunLogString);
        if (q.completed) {
            s += "\n\n";
            s += d.completedLogString.empty() ? std::string("Quest Completed.") : process(d.completedLogString);
        }
        if (q.rewarded && !d.rewardLogString.empty()) s += "\n\n" + process(d.rewardLogString);
    }
    if (q.isFinished()) s = (q.terminated ? "[Closed]\n\n" : !q.failed ? "[Success]\n\n" : "[Failed]\n\n") + s;
    else if (d.optional) s = "[Optional]\n\n" + s;
    return s;
}

bool QuestControl::isStateOpen(const std::string& id) {
    const Quest* q = get(id);
    return q && q->opened && !q->begun && !q->isFinished();
}
bool QuestControl::isStateBegun(const std::string& id) {
    const Quest* q = get(id);
    return q && q->begun && !q->completed;
}
bool QuestControl::isStateCompleted(const std::string& id) {
    const Quest* q = get(id);
    return q && q->completed && !q->rewarded;
}
bool QuestControl::isStateFailed(const std::string& id) {
    const Quest* q = get(id);
    return q && q->failed;
}
bool QuestControl::isStateRewarded(const std::string& id) {
    const Quest* q = get(id);
    return q && q->rewarded;
}
bool QuestControl::isActive(const std::string& id) {
    const Quest* q = get(id);
    return q && q->isActive();
}
bool QuestControl::isOpen(const std::string& id) {
    const Quest* q = get(id);
    return q && q->opened;
}
bool QuestControl::isBegun(const std::string& id) {
    const Quest* q = get(id);
    return q && q->begun;
}
bool QuestControl::isCompleted(const std::string& id) {
    const Quest* q = get(id);
    return q && q->completed;
}
bool QuestControl::isFailed(const std::string& id) {
    const Quest* q = get(id);
    return q && q->failed;
}
bool QuestControl::isRewarded(const std::string& id) {
    const Quest* q = get(id);
    return q && q->rewarded;
}

bool QuestControl::evaluateSuccess(const std::string& id) {
    // Quest.evaluateQuestSuccess: en curso, con las previas recompensadas y su condición (si tiene) cumplida.
    Quest* q = get(id);
    if (!q || !q->isActive()) return false;
    for (const std::string& pre : q->def->prerequisiteQuests) {
        if (!isRewarded(pre)) return false;
    }
    if (q->def->successCriteria.empty()) return true;
    return containsTrue(process(q->def->successCriteria));
}

std::string QuestControl::open(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    if (!q->opened && !q->isFinished()) {
        q->opened = true;
        process(q->def->openTrigger);
        return "Quest opened: " + q->def->id;
    }
    return "Cannot open quest: " + q->def->id;
}

std::string QuestControl::begin(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    if (!q->begun) begun_.push_back(q);  // (aunque luego no se pueda empezar, como el original)
    if (q->opened && !q->begun && !q->isFinished()) {
        q->begun = true;
        process(q->def->begunTrigger);
        services_.addHoverText(std::string(q->isSubquest() ? "Sub-Quest" : "Quest") + " Started:", name(*q));
        for (const std::string& sub : q->def->startsSubQuests) begin(sub);
        return process(q->def->begunDescription);
    }
    return "Cannot begin quest: " + q->def->id;
}

std::string QuestControl::fail(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    if (q->isActive()) {
        q->failed = true;
        for (const std::string& pre : q->def->prerequisiteQuests) fail(pre);
        process(q->def->failedTrigger);
        services_.addHoverText(std::string(q->isSubquest() ? "Sub-Quest" : "Quest") + " Failed:", name(*q));
        return process(q->def->failedDescription);
    }
    return "Cannot fail quest: " + q->def->id;
}

std::string QuestControl::complete(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    if (q->isActive() && !q->completed) {
        q->completed = true;
        process(q->def->completedTrigger);
        return process(q->def->completedDescription);
    }
    return "Cannot complete quest: " + q->def->id;
}

std::string QuestControl::seal(const std::string& id) {
    // Quest.sealQuest: se cierra (sin éxito ni fracaso) con todas sus submisiones.
    Quest* q = get(id);
    if (!q) return "";
    if (q->isFinished()) return "Quest was already finished " + q->def->id;
    q->terminated = true;
    std::string s = "Sealed Quest " + q->def->id;
    for (const std::string& sub : q->def->descendants) s += "\n" + seal(sub);
    return s;
}

std::string QuestControl::reward(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    if (q->isActive() && !q->rewarded) {
        const QuestDef& d = *q->def;
        q->rewarded = true;
        services_.addHoverText(std::string(q->isSubquest() ? "Sub-Quest" : "Quest") + " Completed:", name(*q));
        services_.giveQuestReward(d.rewardLoadout, d.rewardGold, d.rewardXP, d.rewardXPPercentage);
        process(d.rewardTrigger);
        for (const std::string& next : d.nextQuests) begin(next);
        if (d.completesParent && evaluateSuccess(q->parent)) completeAndReward(q->parent);
        return process(d.rewardDescription);
    }
    return "Cannot reward quest: " + q->def->id;
}

std::string QuestControl::completeAndReward(const std::string& id) {
    const std::string a = complete(id);
    const std::string b = reward(id);
    if (!a.empty() && !b.empty()) return a + "\n\n" + b;
    return !a.empty() ? a : b;
}

std::string QuestControl::aboutDescription(const std::string& id) {
    Quest* q = get(id);
    if (!q) return "";
    q->about = true;
    return q->def->aboutDescription;
}

void QuestControl::beginAll() {
    for (Quest& q : quests_) begin(q.def->id);
}

void QuestControl::appendQuestAndSubQuests(const std::vector<Quest*>& subquests, std::vector<Quest*>& target, Quest* current) {
    if (current->terminated) return;
    target.push_back(current);
    for (Quest* sub : subquests) {
        if (sub->parent == current->def->id && (current->isActive() || (current->isFinished() && sub->isFinished()))) {
            appendQuestAndSubQuests(subquests, target, sub);
        }
    }
}

StoryList QuestControl::questList() {
    std::vector<Quest*> mains, subs;
    for (Quest* q : begun_) (q->isSubquest() ? subs : mains).push_back(q);
    std::reverse(mains.begin(), mains.end());
    std::vector<Quest*> mainActive, sideActive, completed, failed;
    for (Quest* q : mains) {
        if (q->isActive()) appendQuestAndSubQuests(subs, q->def->main ? mainActive : sideActive, q);
        else if (q->isFinished()) appendQuestAndSubQuests(subs, q->failed ? failed : completed, q);
    }
    StoryList result;
    result.name = "Quests";
    int lastReal = -1;
    bool saveLastReal = true;
    auto group = [&](const char* header, const char* headerDescription, const std::vector<Quest*>& quests) {
        if (quests.empty()) return;  // (addHeaderListAndSpace solo si hay alguna)
        result.list.addHeader(header, headerDescription);
        for (Quest* q : quests) {
            result.list.addCustom(q->def->id, listName(*q), DataList::fullDescription(name(*q), description(*q)));
            if (saveLastReal) lastReal = static_cast<int>(result.list.size()) - 1;
        }
        result.list.addSpace();
    };
    group("MAIN QUESTS", "Main quests that have not yet been completed.", mainActive);
    group("SIDE QUESTS", "Side-quests that have not yet been completed.", sideActive);
    saveLastReal = false;  // deactivateSaveLastRealEntry
    group("COMPLETED", "Quests that have been completed.", completed);
    group("FAILED", "Quests that have failed.", failed);
    // Cada add deja elegida la primera; setLastObjectAsCurrentObject elige la última en curso (sin mover la página).
    result.setFirstObjectAsCurrentObject();
    if (lastReal >= 0) result.current = lastReal;
    return result;
}

// ---------------------------------------------------------------------------------------------
// Journal

bool Journal::contains(const std::string& id) const {
    for (const Entry& e : entries_) {
        if (sameId(e.id, id)) return true;
    }
    return false;
}

void Journal::addEntry(const std::string& id) {
    if (contains(id)) return;
    const JournalEntryDef* def = data_.journalEntry(id);
    if (!def) {
        for (const std::string& other : data_.journalEntryIds()) {
            if (sameId(other, id)) def = data_.journalEntry(other);
        }
    }
    if (!def) return;
    entries_.push_back({def->id, services_.printDayTime(), currentChapterString()});
    services_.addHoverText("Updated Journal:", def->title);
}

void Journal::addAllEntries() {
    for (const std::string& id : data_.journalEntryIds()) addEntry(id);
}

std::string Journal::currentChapterString() const {
    if (chapter_ <= 0) return "Prologue";
    return "Chapter " + std::to_string(chapter_);
}

StoryList Journal::journalList() const {
    StoryList result;
    result.name = name();
    // Por capítulos, en el orden en que salen al recorrer las entradas de la más nueva a la más vieja.
    std::vector<std::string> chapters;
    std::vector<std::vector<const Entry*>> groups;
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        auto found = std::find(chapters.begin(), chapters.end(), it->chapter);
        if (found == chapters.end()) {
            chapters.push_back(it->chapter);
            groups.emplace_back();
            found = chapters.end() - 1;
        }
        groups[static_cast<size_t>(found - chapters.begin())].push_back(&*it);
    }
    int firstWithDescription = -1;
    for (size_t g = 0; g < chapters.size(); ++g) {
        result.list.addHeader(text::upper(chapters[g]), "");
        for (const Entry* e : groups[g]) {
            const JournalEntryDef* def = data_.journalEntry(e->id);
            const std::string title = def ? def->title : "";
            const std::string body = e->date + "\n" + e->chapter + "\n\n" + (def ? def->description : "");
            result.list.addCustom(e->id, title, DataList::fullDescription(title, body));
            if (firstWithDescription < 0) firstWithDescription = static_cast<int>(result.list.size()) - 1;
        }
        result.list.addSpace();
    }
    result.setFirstObjectAsCurrentObject();
    if (firstWithDescription >= 0) result.current = firstWithDescription;  // setFirstObjectWithADescription
    return result;
}

// ---------------------------------------------------------------------------------------------
// Achievements

Achievements::Achievement* Achievements::get(const std::string& id) {
    for (Achievement& a : list_) {
        if (sameId(a.id, id)) return &a;
    }
    const AchievementDef* def = data_.achievement(id);
    if (!def) return nullptr;
    list_.push_back({def->id});
    return &list_.back();
}

void Achievements::set(const std::string& id) {
    // Achievement.updateProgress: con el número pedido (0 = ya está), el aviso, su script y sus habilidades.
    Achievement* a = get(id);
    if (!a || a->locked) return;
    const AchievementDef* def = data_.achievement(a->id);
    if (!def) return;
    if (a->progress < def->requiredAmount) ++a->progress;
    if (a->progress >= def->requiredAmount && !a->fired) {
        a->fired = true;
        services_.addHoverText("Achievement Unlocked", def->title);
        if (!def->addedTrigger.empty()) services_.processStoryString(def->addedTrigger);
        services_.conferAbilitiesToMainCharacter(def->conferredAbilities);
    }
}

void Achievements::lock(const std::string& id) {
    if (Achievement* a = get(id)) a->locked = true;
}

}  // namespace skald
