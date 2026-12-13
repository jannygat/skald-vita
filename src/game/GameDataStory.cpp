// GameData: misiones (QuestControl), diario (Journal), logros (AchievementControl) y escenas animadas
// (CutSceneControl). Son datos que solo se leen.

#include "core/Log.h"
#include "game/GameData.h"

namespace skald {

namespace {

std::vector<std::string> strings(const Json& j, const char* key) {
    std::vector<std::string> out;
    if (j.contains(key) && j[key].is_array()) {
        for (const Json& v : j[key]) {
            if (v.is_string()) out.push_back(v.get<std::string>());
        }
    }
    return out;
}

QuestDef readQuest(const Json& j) {
    QuestDef q;
    q.id = j.value("id", "");
    q.title = j.value("title", "");
    q.open = j.value("open", false);
    q.main = j.value("main", false);
    q.hidden = j.value("hidden", false);
    q.completesParent = j.value("completesParent", false);
    q.optional = j.value("optional", false);
    q.rewardXP = j.value("rewardXP", 0);
    q.rewardXPPercentage = j.value("rewardXPPercentage", 0);
    q.rewardGold = j.value("rewardGold", 0);
    q.begunDescription = j.value("begunDescription", "");
    q.completedDescription = j.value("completedDescription", "");
    q.failedDescription = j.value("failedDescription", "");
    q.rewardDescription = j.value("rewardDescription", "");
    q.aboutDescription = j.value("aboutDescription", "");
    q.begunLogString = j.value("begunLogString", "");
    q.completedLogString = j.value("completedLogString", "");
    q.failedLogString = j.value("failedLogString", "");
    q.rewardLogString = j.value("rewardLogString", "");
    q.openTrigger = j.value("openTrigger", "");
    q.begunTrigger = j.value("begunTrigger", "");
    q.completedTrigger = j.value("completedTrigger", "");
    q.failedTrigger = j.value("failedTrigger", "");
    q.rewardTrigger = j.value("rewardTrigger", "");
    q.startsSubQuests = strings(j, "startsSubQuestsList");
    q.prerequisiteQuests = strings(j, "prerequisiteQuestsList");
    q.nextQuests = strings(j, "nextQuestList");
    q.parentQuest = j.value("parentQuest", "");
    q.successCriteria = j.value("successCriteria", "");
    q.rewardLoadout = j.value("rewardLoadout", "");
    return q;
}

// QuestData.getBaseList: las hijas y, después, lo mismo de cada hija (todas las descendientes; ella no).
void collectDescendants(const Json& quest, std::vector<const Json*>& out) {
    if (!quest.contains("list") || !quest["list"].is_array()) return;
    for (const Json& child : quest["list"]) out.push_back(&child);
    for (const Json& child : quest["list"]) collectDescendants(child, out);
}

}  // namespace

void GameData::loadStoryData(Assets& assets) {
    // GameData.getQuestList: por cada lista (sideQuests, mainQuests), cada misión y luego sus descendientes.
    for (const char* list : {"sideQuests", "mainQuests"}) {
        Json quests = assets.readJson(std::string("data/questContainers/") + list + ".json");
        if (!quests.is_array()) continue;
        for (const Json& top : quests) {
            std::vector<const Json*> entries{&top};
            collectDescendants(top, entries);
            for (const Json* j : entries) {
                QuestDef q = readQuest(*j);
                if (q.id.empty() || questIndex_.count(q.id)) continue;
                if (j->contains("list") && (*j)["list"].is_array()) {
                    for (const Json& child : (*j)["list"]) q.children.push_back(child.value("id", ""));
                }
                std::vector<const Json*> descendants;
                collectDescendants(*j, descendants);
                for (const Json* d : descendants) q.descendants.push_back(d->value("id", ""));
                questIndex_.emplace(q.id, quests_.size());
                quests_.push_back(std::move(q));
            }
        }
    }

    for (const char* list : {"chapter0Container", "chapter1Container", "chapter2Container", "chapter3Container",
                             "chapter4Container", "chapter5Container", "chapter6Container", "chapter7Container",
                             "chapter8Container", "chapter9Container", "charactersContainer", "miscContainer"}) {
        Json entries = assets.readJson(std::string("data/journalContainers/") + list + ".json");
        if (!entries.is_array()) continue;
        for (const Json& j : entries) {
            JournalEntryDef e;
            e.id = j.value("id", "");
            if (e.id.empty() || journal_.count(e.id)) continue;
            e.title = j.value("title", "");
            e.description = j.value("description", "");
            journalIds_.push_back(e.id);
            journal_.emplace(e.id, std::move(e));
        }
    }

    Json achievements = assets.readJson("data/achievementContainers/steamAchievementData.json");
    if (achievements.is_array()) {
        for (const Json& j : achievements) {
            AchievementDef a;
            a.id = j.value("id", "");
            a.title = j.value("title", "");
            a.description = j.value("description", "");
            a.addedTrigger = j.value("addedTrigger", "");
            a.requiredAmount = j.value("requiredAmount", 0);
            a.conferredAbilities = strings(j, "conferredAbilitites");  // (sic)
            achievements_.emplace(a.id, std::move(a));
        }
    }

    Json cutScenes = assets.readJson("data/cutsceneContainers/cutScenes.json");
    if (cutScenes.is_array()) {
        for (const Json& j : cutScenes) {
            CutSceneDef c;
            c.id = j.value("id", "");
            c.folderPath = j.value("folderPath", "");
            c.descriptionLine = j.value("descriptionLine", "");
            c.exitTrigger = j.value("exitTrigger", "");
            c.nextCutScene = j.value("nextCutScene", "");
            c.musicPath = j.value("musicPath", "");
            c.duration = j.value("duration", 0);
            c.delay = j.value("delay", 0);
            c.parSpeedRatio = j.value("parSpeedRatio", 100);
            c.arrivalScroll = j.value("arrivalScroll", false);
            if (j.contains("list") && j["list"].is_array()) {
                for (const Json& l : j["list"]) {
                    CutSceneDef::Layer layer;
                    layer.imagePath = l.value("imagePath", "");
                    layer.homingSpeed = l.value("homingSpeed", 0.0f);
                    layer.xBase = l.value("xBasePosition", 0);
                    layer.yBase = l.value("yBasePosition", 0);
                    layer.xTarget = l.value("xTargetPosition", 0);
                    layer.yTarget = l.value("yTargetPosition", 0);
                    layer.xDegree = l.value("xDegree", 0);
                    layer.yDegree = l.value("yDegree", 0);
                    c.layers.push_back(std::move(layer));
                }
            }
            cutScenes_.emplace(c.id, std::move(c));
        }
    }
    logInfo("Historia: %u misiones, %u entradas del diario, %u logros, %u escenas animadas",
            static_cast<unsigned>(quests_.size()), static_cast<unsigned>(journal_.size()),
            static_cast<unsigned>(achievements_.size()), static_cast<unsigned>(cutScenes_.size()));
}

const QuestDef* GameData::quest(const std::string& id) const {
    auto it = questIndex_.find(id);
    return it == questIndex_.end() ? nullptr : &quests_[it->second];
}

const JournalEntryDef* GameData::journalEntry(const std::string& id) const {
    auto it = journal_.find(id);
    return it == journal_.end() ? nullptr : &it->second;
}

const AchievementDef* GameData::achievement(const std::string& id) const {
    auto it = achievements_.find(id);
    return it == achievements_.end() ? nullptr : &it->second;
}

const CutSceneDef* GameData::cutScene(const std::string& id) const {
    auto it = cutScenes_.find(id);
    return it == cutScenes_.end() ? nullptr : &it->second;
}

}  // namespace skald
