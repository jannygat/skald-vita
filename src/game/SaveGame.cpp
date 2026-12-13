// Partidas guardadas: el estado del juego a JSON y de vuelta (DataControl.gameSave / gameLoad con su
// LocalSaveDataContainer), y los archivos de la carpeta de partidas (SkaldSaveControl).
//
// Se guarda lo que cambia al jugar: el registro de personajes (con su estado y su equipo), el grupo y su
// inventario, cada mapa cargado (props, casillas vistas y visitadas, objetos del suelo y de los cofres), las
// variables, el calendario, las facciones, los sucesos, las misiones, el diario y los logros. Al cargar se crea un
// juego nuevo, se cargan los mapas sin poblarlos y se les pone encima lo guardado.

#include "game/SaveGame.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <unordered_map>

#include "core/Files.h"
#include "core/Log.h"
#include "game/Game.h"
#include "game/TextTools.h"

namespace skald {

// ---------------------------------------------------------------------------------------------
// Archivos (SkaldSaveControl)

namespace saves {

namespace {
std::string lastSavedPath(const std::string& dir) { return files::join(dir, "LastSave.txt"); }
}  // namespace

std::string path(const std::string& dir, const std::string& name) { return files::join(dir, name + kExtension); }

std::vector<Slot> list(const std::string& dir) {
    std::vector<Slot> slots;
    const std::string ext = kExtension;
    for (const std::string& file : files::list(dir, ext)) {
        Slot s;
        s.name = file.substr(0, file.size() - ext.size());
        std::string text;
        if (files::readText(files::join(dir, file), text)) {
            const size_t end = text.find(kHeaderEnd);
            s.header = end == std::string::npos ? "A save file!" : text.substr(0, end);
        } else {
            s.header = "Could not load header for " + s.name;
        }
        slots.push_back(std::move(s));
    }
    return slots;
}

std::string lastSaved(const std::string& dir) {
    std::string text;
    if (!files::readText(lastSavedPath(dir), text)) return "";
    const size_t end = text.find_first_of("\r\n");
    return end == std::string::npos ? text : text.substr(0, end);
}

void setLastSaved(const std::string& dir, const std::string& name) { files::writeText(lastSavedPath(dir), name); }

bool isLastSaveCached(const std::string& dir) {
    const std::string last = lastSaved(dir);
    return !last.empty() && files::exists(path(dir, last));
}

bool remove(const std::string& dir, const std::string& name) { return files::remove(path(dir, name)); }

std::string safeName(const std::string& dir, std::string name) {
    while (files::exists(path(dir, name))) name += "_copy";
    return name;
}

bool copy(const std::string& dir, const std::string& name) { return files::copy(path(dir, name), path(dir, safeName(dir, name))); }

bool rename(const std::string& dir, const std::string& name, const std::string& newName) {
    const std::string target = name == newName ? newName : safeName(dir, newName);
    return files::rename(path(dir, name), path(dir, target));
}

bool isValidName(const std::string& name) {
    // Path.GetInvalidFileNameChars (los de Windows, que también valen para la tarjeta de la Vita).
    if (name.empty()) return false;
    for (unsigned char c : name) {
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') {
            return false;
        }
    }
    return true;
}

}  // namespace saves

// ---------------------------------------------------------------------------------------------
// Estado de cada clase (amiga de todas: lee y escribe sus campos privados)

class SaveData {
public:
    using CharIndex = std::unordered_map<const Character*, int>;

    // --- Objetos e inventarios: [id, cantidad, usuario (índice en el registro o -1), robado, nuevo] ---
    static Json item(const Item& it, const CharIndex& index) {
        auto user = index.find(it.user_);
        return Json::array({it.isMoney() ? std::string("Money") : it.id_, it.count_, user == index.end() ? -1 : user->second,
                            it.stolen_, it.newAddition_});
    }
    static std::unique_ptr<Item> item(const Json& j, const GameData& data, const std::vector<Character*>& registry, std::string& error) {
        const std::string id = j.at(0).get<std::string>();
        std::unique_ptr<Item> it;
        if (id == "Money") {
            it = Item::makeMoney(data);
        } else {
            const ItemDef* def = data.item(id);
            if (!def) {
                error = "Unknown item " + id;
                return nullptr;
            }
            it = std::make_unique<Item>(data, def);
        }
        it->count_ = j.at(1).get<int>();
        const int user = j.at(2).get<int>();
        it->user_ = user >= 0 && user < static_cast<int>(registry.size()) ? registry[static_cast<size_t>(user)] : nullptr;
        it->stolen_ = j.at(3).get<bool>();
        it->newAddition_ = j.at(4).get<bool>();
        return it;
    }
    static Json inventory(const Inventory& inv, const CharIndex& index) {
        Json items = Json::array();
        for (const auto& it : inv.items_) items.push_back(item(*it, index));
        return Json{{"name", inv.name_}, {"items", items}};
    }
    static bool inventory(const Json& j, Inventory& inv, const GameData& data, const std::vector<Character*>& registry, std::string& error) {
        inv.items_.clear();
        inv.current_ = nullptr;
        inv.name_ = j.value("name", inv.name_);
        for (const Json& e : j.at("items")) {
            std::unique_ptr<Item> it = item(e, data, registry, error);
            if (!it) return false;
            inv.items_.push_back(std::move(it));
        }
        return true;
    }

    // --- Personajes ---
    static Json character(const Character& c) {
        Json j;
        j["id"] = c.id_;
        j["name"] = c.name_;
        j["male"] = c.male_;
        j["pc"] = c.pc_;
        j["main"] = c.mainCharacter_;
        Json attributes = Json::array();
        for (const Character::Attribute& a : c.attributes_) attributes.push_back(Json::array({a.id, a.ranks, a.drain, a.levelFactor}));
        j["attributes"] = attributes;
        j["level"] = Json::array({c.level_, c.currentXp_, c.totalXp_, c.nextLevel_, c.levelUps_, c.developmentPoints_});
        j["features"] = Json::array({c.race_ ? c.race_->id : "", c.class_ ? c.class_->id : "", c.archetype_ ? c.archetype_->id : "",
                                     c.background_ ? c.background_->id : ""});
        Json feats = Json::array();
        for (const Character::Feat& f : c.feats_) feats.push_back(Json::array({f.def->id, f.rank}));
        j["feats"] = feats;
        Json toLearn = Json::array();
        for (const Character::SpellsToLearn& s : c.spellsToLearn_) toLearn.push_back(Json::array({s.school, s.tier, s.number}));
        j["toLearn"] = toLearn;
        auto ids = [](const std::vector<const AbilityDef*>& list) {
            Json out = Json::array();
            for (const AbilityDef* a : list) out.push_back(a->id);
            return out;
        };
        j["passive"] = ids(c.passive_);
        j["other"] = ids(c.other_);
        j["spells"] = c.spells_;
        j["flags"] = c.flags_;
        const CharacterLook& l = c.look_;
        j["look"] = Json::array({l.male, l.paperDoll, l.paletteSwap, l.modelPath, l.drawClothing, l.skinColor, l.hairColor, l.mainColor,
                                 l.secondaryColor, l.tertiaryColor, l.hairModel, l.beardModel, l.baseAnimation, l.modelXOffset,
                                 l.modelYOffset, l.portraitId});
        j["portrait"] = c.portraitId_;
        j["weapon"] = Json::array({c.preferMeleeWeapon_, c.preferredAmmo_});
        j["position"] = Json::array({c.mapId_, c.tileX_, c.tileY_, c.facing_, c.facesRight_, c.toBeRemoved_});
        j["npc"] = Json::array({c.hostile_, c.afraid_, c.alert_, c.spotted_, c.hasTalkedToPlayer_, c.hasTouchedPlayer_, c.approached_,
                                c.hidden_, c.hiddenDegree_, c.alertGrace_, static_cast<int>(c.moveMode_), c.cooldown_});
        Json factions = Json::array();
        for (const FactionState* f : c.factions_) factions.push_back(f->def->id);
        j["factions"] = factions;
        Json conditions = Json::array();
        for (const ConditionDef* d : c.conditions_) conditions.push_back(d->id);
        j["conditions"] = conditions;
        j["thief"] = Json::array({c.thieverySuspicion_, c.stealLocked_});
        j["camp"] = c.preferredCampActivity_;
        return j;
    }

    // --- Tiendas con datos (la de cada vendedor): su inventario y la próxima reposición ---
    static Json store(const Store& s, const CharIndex& index) {
        return Json{{"id", s.def_->id}, {"restock", s.restockDay_}, {"inventory", inventory(*s.inventory_, index)}};
    }
    static bool store(const Json& j, Store& s, const GameData& data, const std::vector<Character*>& registry, std::string& error) {
        s.restockDay_ = j.at("restock").get<uint64_t>();
        return inventory(j.at("inventory"), *s.inventory_, data, registry, error);
    }

    static bool character(const Json& j, Character& c, const GameData& data, const std::function<FactionState*(const std::string&)>& faction,
                          std::string& error) {
        c.name_ = j.at("name").get<std::string>();
        c.male_ = j.at("male").get<bool>();
        c.pc_ = j.at("pc").get<bool>();
        c.mainCharacter_ = j.at("main").get<bool>();
        for (const Json& a : j.at("attributes")) {
            auto it = c.attributeIndex_.find(a.at(0).get<std::string>());
            if (it == c.attributeIndex_.end()) continue;
            Character::Attribute& attr = c.attributes_[static_cast<size_t>(it->second)];
            attr.ranks = a.at(1).get<short>();
            attr.drain = a.at(2).get<short>();
            attr.levelFactor = a.at(3).get<float>();
        }
        const Json& lv = j.at("level");
        c.level_ = lv.at(0);
        c.currentXp_ = lv.at(1);
        c.totalXp_ = lv.at(2);
        c.nextLevel_ = lv.at(3);
        c.levelUps_ = lv.at(4);
        c.developmentPoints_ = lv.at(5);
        const Json& f = j.at("features");
        c.race_ = data.raceDef(f.at(0).get<std::string>());
        c.class_ = data.classDef(f.at(1).get<std::string>());
        c.archetype_ = data.classDef(f.at(2).get<std::string>());
        c.background_ = data.backgroundDef(f.at(3).get<std::string>());
        c.feats_.clear();
        for (const Json& e : j.at("feats")) {
            const FeatDef* def = data.feat(e.at(0).get<std::string>());
            if (!def) continue;
            Character::Feat feat;
            feat.def = def;
            feat.rank = e.at(1).get<int>();
            c.feats_.push_back(feat);
        }
        c.spellsToLearn_.clear();
        for (const Json& e : j.at("toLearn")) c.spellsToLearn_.push_back({e.at(0).get<std::string>(), e.at(1).get<int>(), e.at(2).get<int>()});
        auto abilities = [&](const Json& list, std::vector<const AbilityDef*>& out) {
            out.clear();
            for (const Json& id : list) {
                if (const AbilityDef* a = data.ability(id.get<std::string>())) out.push_back(a);
            }
        };
        abilities(j.at("passive"), c.passive_);
        abilities(j.at("other"), c.other_);
        c.spells_ = j.at("spells").get<std::vector<std::string>>();
        c.flags_ = j.at("flags").get<std::vector<std::string>>();
        const Json& l = j.at("look");
        CharacterLook& look = c.look_;
        look.male = l.at(0);
        look.paperDoll = l.at(1);
        look.paletteSwap = l.at(2);
        look.modelPath = l.at(3);
        look.drawClothing = l.at(4);
        look.skinColor = l.at(5);
        look.hairColor = l.at(6);
        look.mainColor = l.at(7);
        look.secondaryColor = l.at(8);
        look.tertiaryColor = l.at(9);
        look.hairModel = l.at(10);
        look.beardModel = l.at(11);
        look.baseAnimation = l.at(12);
        look.modelXOffset = l.at(13);
        look.modelYOffset = l.at(14);
        look.portraitId = l.at(15);
        c.portraitId_ = j.at("portrait").get<std::string>();
        c.preferMeleeWeapon_ = j.at("weapon").at(0).get<bool>();
        c.preferredAmmo_ = j.at("weapon").at(1).get<std::string>();
        const Json& p = j.at("position");
        c.mapId_ = p.at(0);
        c.tileX_ = p.at(1);
        c.tileY_ = p.at(2);
        c.facing_ = p.at(3);
        c.facesRight_ = p.at(4);
        c.toBeRemoved_ = p.at(5);
        const Json& n = j.at("npc");
        c.hostile_ = n.at(0);
        c.afraid_ = n.at(1);
        c.alert_ = n.at(2);
        c.spotted_ = n.at(3);
        c.hasTalkedToPlayer_ = n.at(4);
        c.hasTouchedPlayer_ = n.at(5);
        c.approached_ = n.at(6);
        c.hidden_ = n.at(7);
        c.hiddenDegree_ = n.at(8);
        c.alertGrace_ = n.at(9).get<short>();
        c.moveMode_ = static_cast<Character::MoveMode>(n.at(10).get<int>());
        c.cooldown_ = n.at(11);
        c.factions_.clear();
        for (const Json& id : j.at("factions")) {
            if (FactionState* fs = faction(id.get<std::string>())) c.factions_.push_back(fs);
        }
        c.conditions_.clear();
        for (const Json& id : j.at("conditions")) {
            if (const ConditionDef* d = data.condition(id.get<std::string>())) c.conditions_.push_back(d);
        }
        c.preferredCampActivity_ = j.value("camp", 0);
        if (j.contains("thief")) {
            c.thieverySuspicion_ = j.at("thief").at(0);
            c.stealLocked_ = j.at("thief").at(1);
        }
        // Lo que se deriva de lo anterior: animación de reposo, posición en píxeles y el muñeco (se rehace al dibujar).
        c.setBaseAnimation(c.look_.baseAnimation);
        c.snapToGrid();
        c.visual_.model.reset();
        (void)error;
        return true;
    }

    // --- Mapas ---
    static Json map(const Map& m, const CharIndex& index) {
        Json j;
        j["id"] = m.id_;
        j["party"] = Json::array({m.partyX_, m.partyY_});
        const int rain = m.weather_ ? m.weather_->rainDuration() : m.rain_;
        const int fog = m.weather_ ? (m.weather_->isFoggy() ? 1 : 0) : m.fog_;
        j["flags"] = Json::array({m.firstTimeEnterPending_, m.firstTimeLeavePending_, rain, fog});
        Json props = Json::array();
        for (const MapProp& p : m.props_) {
            const int bits = (p.active ? 1 : 0) | (p.locked ? 2 : 0) | (p.impassable ? 4 : 0) | (p.noVisibility ? 8 : 0) |
                             (p.hidden ? 16 : 0) | (p.removed ? 32 : 0);
            props.push_back(Json::array({p.data->id, p.x, p.y, bits, p.trap, p.modelPath, p.hitPoints, p.dug, p.dynamicAnimationId, p.swapColors}));
        }
        j["props"] = props;
        Json cells = Json::array();  // [casilla, prop, invitado] de las que tienen alguno
        for (size_t i = 0; i < m.cells_.size(); ++i) {
            if (m.cells_[i].prop >= 0 || m.cells_[i].guestProp >= 0) cells.push_back(Json::array({i, m.cells_[i].prop, m.cells_[i].guestProp}));
        }
        j["cells"] = cells;
        // Casillas: vista (1), vista alguna vez (2), visitada (4), en tramos "<cuántas><letra>" ('a' + valor).
        std::string tiles;
        int run = 0;
        char last = 0;
        for (const TileState& t : m.states_) {
            const char v = static_cast<char>('a' + ((t.spotted ? 1 : 0) | (t.spottedOnce ? 2 : 0) | (t.visited ? 4 : 0)));
            if (run > 0 && v != last) {
                tiles += std::to_string(run) + last;
                run = 0;
            }
            last = v;
            ++run;
        }
        if (run > 0) tiles += std::to_string(run) + last;
        j["tiles"] = tiles;
        Json inventories = Json::array();
        std::vector<int> cellsWithItems;
        for (const auto& [cell, inv] : m.inventories_) {
            if (inv && !inv->items_.empty()) cellsWithItems.push_back(cell);
        }
        std::sort(cellsWithItems.begin(), cellsWithItems.end());
        for (int cell : cellsWithItems) inventories.push_back(Json::array({cell, inventory(*m.inventories_.at(cell), index)}));
        j["inventories"] = inventories;
        Json vehicles = Json::array();
        for (const auto& [cell, v] : m.vehicles_) vehicles.push_back(Json::array({cell, v->id}));
        j["vehicles"] = vehicles;
        return j;
    }

    static bool map(const Json& j, Map& m, Assets& assets, const GameData& data, const std::vector<Character*>& registry, std::string& error) {
        m.partyX_ = j.at("party").at(0);
        m.partyY_ = j.at("party").at(1);
        const Json& flags = j.at("flags");
        m.firstTimeEnterPending_ = flags.at(0);
        m.firstTimeLeavePending_ = flags.at(1);
        m.rain_ = flags.at(2);
        m.fog_ = flags.at(3);
        m.props_.clear();
        for (const Json& e : j.at("props")) {
            const std::string id = e.at(0).get<std::string>();
            const PropData* pd = data.prop(id);
            if (!pd) {
                error = "Unknown prop " + id + " on map " + m.id_;
                return false;
            }
            MapProp p = m.makeProp(pd, e.at(1).get<int>(), e.at(2).get<int>(), assets);
            const int bits = e.at(3).get<int>();
            p.active = (bits & 1) != 0;
            p.locked = (bits & 2) != 0;
            p.impassable = (bits & 4) != 0;
            p.noVisibility = (bits & 8) != 0;
            p.hidden = (bits & 16) != 0;
            p.removed = (bits & 32) != 0;
            p.trap = e.at(4).get<std::string>();
            p.modelPath = e.at(5).get<std::string>();
            if (e.size() > 6) p.hitPoints = e.at(6).get<int>();
            if (e.size() > 7) p.dug = e.at(7).get<bool>();
            if (e.size() > 9) p.swapColors = e.at(9).get<std::vector<std::string>>();
            if (e.size() > 8 && !e.at(8).get<std::string>().empty()) {
                Map::setPropDynamicAnimation(p, e.at(8).get<std::string>(), data, assets);
            }
            p.image = p.modelPath.empty() ? nullptr : assets.image("images/props/" + p.modelPath);
            m.props_.push_back(std::move(p));
        }
        for (MapCell& c : m.cells_) c.prop = c.guestProp = -1;
        for (const Json& e : j.at("cells")) {
            const size_t i = e.at(0).get<size_t>();
            if (i >= m.cells_.size()) continue;
            m.cells_[i].prop = e.at(1).get<int>();
            m.cells_[i].guestProp = e.at(2).get<int>();
        }
        const std::string tiles = j.at("tiles").get<std::string>();
        size_t cell = 0;
        int count = 0;
        for (char ch : tiles) {
            if (ch >= '0' && ch <= '9') {
                count = count * 10 + (ch - '0');
                continue;
            }
            const int v = ch - 'a';
            for (int k = 0; k < count && cell < m.states_.size(); ++k, ++cell) {
                m.states_[cell].spotted = (v & 1) != 0;
                m.states_[cell].spottedOnce = (v & 2) != 0;
                m.states_[cell].visited = (v & 4) != 0;
            }
            count = 0;
        }
        m.inventories_.clear();
        if (m.items_) {
            for (const Json& e : j.at("inventories")) {
                auto inv = m.items_->makeInventory();
                if (!inventory(e.at(1), *inv, data, registry, error)) return false;
                m.inventories_[e.at(0).get<int>()] = std::move(inv);
            }
        }
        m.vehicles_.clear();
        if (j.contains("vehicles")) {
            for (const Json& e : j.at("vehicles")) {
                if (const VehicleDef* v = data.vehicle(e.at(1).get<std::string>())) m.vehicles_[e.at(0).get<int>()] = v;
            }
        }
        m.lightProps_.clear();
        return true;
    }

    // --- Misiones, diario, logros, calendario y objetos únicos ---
    static Json quests(const QuestControl& q) {
        Json states = Json::array();
        for (const QuestControl::Quest& s : q.quests_) {
            if (!(s.opened || s.about || s.begun || s.completed || s.terminated || s.failed || s.rewarded) && !s.def->open) continue;
            states.push_back(Json::array({s.def->id, s.opened, s.about, s.begun, s.completed, s.terminated, s.failed, s.rewarded}));
        }
        Json begun = Json::array();
        for (const QuestControl::Quest* s : q.begun_) begun.push_back(s->def->id);
        return Json{{"states", states}, {"begun", begun}};
    }
    static void quests(const Json& j, QuestControl& q) {
        for (QuestControl::Quest& s : q.quests_) {  // las que no se guardan, como al empezar
            s.opened = s.def->open;
            s.about = s.begun = s.completed = s.terminated = s.failed = s.rewarded = false;
        }
        for (const Json& e : j.at("states")) {
            QuestControl::Quest* s = q.get(e.at(0).get<std::string>());
            if (!s) continue;
            s->opened = e.at(1);
            s->about = e.at(2);
            s->begun = e.at(3);
            s->completed = e.at(4);
            s->terminated = e.at(5);
            s->failed = e.at(6);
            s->rewarded = e.at(7);
        }
        q.begun_.clear();
        for (const Json& id : j.at("begun")) {
            if (QuestControl::Quest* s = q.get(id.get<std::string>())) q.begun_.push_back(s);
        }
    }
    static Json journal(const Journal& jn) {
        Json entries = Json::array();
        for (const Journal::Entry& e : jn.entries_) entries.push_back(Json::array({e.id, e.date, e.chapter}));
        return Json{{"chapter", jn.chapter_}, {"entries", entries}};
    }
    static void journal(const Json& j, Journal& jn) {
        jn.chapter_ = j.at("chapter");
        jn.entries_.clear();
        for (const Json& e : j.at("entries")) jn.entries_.push_back({e.at(0).get<std::string>(), e.at(1).get<std::string>(), e.at(2).get<std::string>()});
    }
    static Json achievements(const Achievements& a) {
        Json list = Json::array();
        for (const Achievements::Achievement& e : a.list_) list.push_back(Json::array({e.id, e.progress, e.locked, e.fired}));
        return list;
    }
    static void achievements(const Json& j, Achievements& a) {
        a.list_.clear();
        for (const Json& e : j) a.list_.push_back({e.at(0).get<std::string>(), e.at(1).get<int>(), e.at(2).get<bool>(), e.at(3).get<bool>()});
    }
    static Json calendar(const Calendar& c) { return Json::array({c.seconds_, c.year_, c.startDay_}); }
    static void calendar(const Json& j, Calendar& c) {
        c.seconds_ = j.at(0).get<uint64_t>();
        c.year_ = j.at(1).get<int>();
        c.startDay_ = j.at(2).get<uint64_t>();
    }
    static Json uniques(const ItemFactory& f) {
        std::vector<std::string> list(f.uniques_.begin(), f.uniques_.end());
        std::sort(list.begin(), list.end());
        return list;
    }
    static void uniques(const Json& j, ItemFactory& f) {
        f.uniques_.clear();
        for (const Json& id : j) f.uniques_.insert(id.get<std::string>());
    }
    static void activateNewAdditionTagging(Inventory& inv) { inv.tagNewAdditions_ = true; }
};

// ---------------------------------------------------------------------------------------------
// Game: guardar y cargar

bool Game::canSave() const { return !combat_ && !scene_; }

std::string Game::saveHeader() {
    // DataControl.gameSave: fecha y hora reales, protagonista, mapa, fecha del juego, versión y módulo.
    char date[16] = {}, time[16] = {};
    const std::time_t now = std::time(nullptr);
    if (const std::tm* t = std::localtime(&now)) {
        std::strftime(date, sizeof(date), "%m/%d/%y", t);
        std::strftime(time, sizeof(time), "%I:%M:%S", t);
    }
    std::string s;
    s += text::nameValuePair("Save Date", date) + "\n";
    s += text::nameValuePair("Save Time", time) + "\n";
    s += "\n";
    if (const Character* main = party_.mainCharacter()) {
        s += text::nameValuePair("Main Char.", main->name() + ", Level " + std::to_string(main->level()) + " " + main->className()) + "\n";
    }
    s += text::nameValuePair("Map", map_ && map_->meta() ? map_->meta()->title : (map_ ? map_->id() : "")) + "\n";
    s += text::nameValuePair("Game Date", calendar_.printDayTime()) + "\n";
    s += "\n";
    std::string version = data_.gameVersion();
    if (data_.isDeluxeEdition()) version += " - DELUXE EDITION";
    s += text::nameValuePair("Version", version) + "\n";
    s += text::nameValuePair("Module", data_.moduleTitle()) + "\n";
    return s;
}

Json Game::buildSaveJson() {
    SaveData::CharIndex index;
    for (size_t i = 0; i < characters_.size(); ++i) index[characters_[i].get()] = static_cast<int>(i);
    Json j;
    j["format"] = saves::kFormatVersion;
    j["version"] = data_.gameVersion();
    j["map"] = map_ ? map_->id() : "";
    j["calendar"] = SaveData::calendar(calendar_);
    j["variables"] = variables_;
    j["breath"] = breath_;
    Json hostile = Json::array();
    for (const FactionState& f : factions_) {
        if (f.hostile) hostile.push_back(f.def->id);
    }
    j["hostileFactions"] = hostile;
    Json events = Json::array();
    for (const EventState& e : events_) events.push_back(Json::array({e.def->id, e.active, e.deleted}));
    j["events"] = Json{{"counter", eventCounter_}, {"list", events}};
    Json known = Json::array();
    for (const RecipeState& r : recipes_) {
        if (r.known) known.push_back(r.def->id);
    }
    j["knownRecipes"] = known;
    Json encounters = Json::array();
    for (const EncounterState& e : encounters_) encounters.push_back(Json::array({e.def->event.id, e.active, e.deleted}));
    j["encounters"] = Json{{"counter", encounterCounter_}, {"list", encounters}};
    j["quests"] = SaveData::quests(*quests_);
    j["journal"] = SaveData::journal(*journal_);
    j["achievements"] = SaveData::achievements(*achievements_);
    j["uniques"] = SaveData::uniques(itemFactory_);
    Json characters = Json::array();
    for (const auto& c : characters_) {
        Json cj = SaveData::character(*c);
        // Los del grupo comparten el inventario del grupo; el de los demás va con ellos.
        if (c->inventory() && c->inventory() != party_.inventory.get()) cj["inventory"] = SaveData::inventory(*c->inventory(), index);
        if (const Store* store = c->store(); store && store->def()) cj["store"] = SaveData::store(*store, index);
        characters.push_back(std::move(cj));
    }
    j["characters"] = characters;
    Json members = Json::array();
    for (const Character* m : party_.members) members.push_back(index.count(m) ? index[m] : -1);
    j["party"] = Json{{"members", members},
                      {"current", party_.currentIndex},
                      {"inventory", party_.inventory ? SaveData::inventory(*party_.inventory, index) : Json()},
                      {"vehicle", party_.vehicle ? party_.vehicle->id : std::string()}};
    Json bench = Json::array();
    for (const Character* c : sideBench_) {
        if (auto it = index.find(c); it != index.end()) bench.push_back(it->second);
    }
    j["sideBench"] = bench;
    Json maps = Json::array();
    for (const std::string& id : world_.loadedIds()) {
        if (const Map* m = world_.map(id)) maps.push_back(SaveData::map(*m, index));
    }
    j["maps"] = maps;
    return j;
}

bool Game::saveGame(const std::string& name) {
    // DataControl.gameSave
    if (!map_ || party_.isEmpty()) return false;
    const auto start = std::chrono::steady_clock::now();
    bool ok = files::makeDirectory(saveDir_);
    std::string text;
    if (ok) {
        text = saveHeader() + saves::kHeaderEnd + "\n" + buildSaveJson().dump();
        ok = files::writeText(saves::path(saveDir_, name), text);
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    if (ok) {
        saves::setLastSaved(saveDir_, name);
        gui_.addHoverText("Game Saved", "");
        logInfo("Partida guardada: %s (%u KB, %u ms)", name.c_str(), static_cast<unsigned>(text.size() / 1024), static_cast<unsigned>(ms));
    } else {
        gui_.addHoverText("Error:", "Failed to save game!");
        logError("No se pudo guardar la partida %s en %s", name.c_str(), saveDir_.c_str());
    }
    return ok;
}

bool Game::applySaveJson(const Json& j, std::string& error) {
    if (j.value("format", 0) != saves::kFormatVersion) {
        error = "Save format not supported";
        return false;
    }
    SaveData::calendar(j.at("calendar"), calendar_);
    variables_ = j.at("variables").get<std::unordered_map<std::string, std::string>>();
    breath_ = j.value("breath", 0);
    for (FactionState& f : factions_) f.hostile = false;
    for (const Json& id : j.at("hostileFactions")) {
        if (FactionState* f = factionState(id.get<std::string>())) f->hostile = true;
    }
    eventCounter_ = j.at("events").at("counter");
    for (const Json& e : j.at("events").at("list")) {
        if (EventState* s = findEvent(e.at(0).get<std::string>())) {
            s->active = e.at(1);
            s->deleted = e.at(2);
        }
    }
    if (j.contains("knownRecipes")) {
        for (RecipeState& r : recipes_) r.known = false;
        for (const Json& id : j.at("knownRecipes")) {
            if (RecipeState* r = findRecipe(id.get<std::string>())) r->known = true;
        }
    }
    if (j.contains("encounters")) {
        encounterCounter_ = j.at("encounters").at("counter");
        for (const Json& e : j.at("encounters").at("list")) {
            if (EncounterState* s = findEncounter(e.at(0).get<std::string>())) {
                s->active = e.at(1);
                s->deleted = e.at(2);
            }
        }
    }
    SaveData::quests(j.at("quests"), *quests_);
    SaveData::journal(j.at("journal"), *journal_);
    SaveData::achievements(j.at("achievements"), *achievements_);

    // Personajes: cada uno se crea con sus datos y luego se le pone su estado (sin su equipo, que va después:
    // los objetos apuntan a sus usuarios por su número en el registro).
    characters_.clear();
    std::vector<Character*> registry;
    for (const Json& cj : j.at("characters")) {
        const std::string id = cj.at("id").get<std::string>();
        const CharacterDef* def = data_.character(id);
        if (!def) {
            error = "Unknown character " + id;
            return false;
        }
        characters_.push_back(std::make_unique<Character>(data_, *this, *def));
        Character& c = *characters_.back();
        if (!SaveData::character(cj, c, data_, [this](const std::string& f) { return factionState(f); }, error)) return false;
        registry.push_back(&c);
    }
    // Mapas: cargados sin poblar y con lo guardado encima.
    for (const Json& mj : j.at("maps")) {
        const std::string id = mj.at("id").get<std::string>();
        Map* m = world_.map(id, false);
        if (!m) {
            error = "Unknown map " + id;
            return false;
        }
        if (!SaveData::map(mj, *m, assets_, data_, registry, error)) return false;
    }
    // El grupo y su inventario.
    party_.members.clear();
    party_.inventory = itemFactory_.makeInventory();
    const Json& pj = j.at("party");
    if (!pj.at("inventory").is_null() && !SaveData::inventory(pj.at("inventory"), *party_.inventory, data_, registry, error)) return false;
    for (const Json& index : pj.at("members")) {
        const int i = index.get<int>();
        if (i < 0 || i >= static_cast<int>(registry.size())) continue;
        Character* c = registry[static_cast<size_t>(i)];
        c->setMainParty(&party_);
        c->setInventory(party_.inventory.get());
        party_.members.push_back(c);
    }
    party_.currentIndex = pj.at("current");
    party_.vehicle = pj.contains("vehicle") ? data_.vehicle(pj.at("vehicle").get<std::string>()) : nullptr;
    if (party_.currentIndex < 0 || party_.currentIndex >= static_cast<int>(party_.members.size())) party_.currentIndex = 0;
    if (party_.members.empty()) {
        error = "The party is empty";
        return false;
    }
    SaveData::activateNewAdditionTagging(*party_.inventory);
    // El equipo de los demás.
    for (size_t i = 0; i < registry.size(); ++i) {
        const Json& cj = j.at("characters")[i];
        if (!cj.contains("inventory")) continue;
        Character* c = registry[i];
        if (Inventory* inv = c->inventory(); inv && inv != party_.inventory.get()) {
            if (!SaveData::inventory(cj.at("inventory"), *inv, data_, registry, error)) return false;
        }
    }
    // Las tiendas de los vendedores (sin reponerlas: lo que tenían).
    for (size_t i = 0; i < registry.size(); ++i) {
        const Json& cj = j.at("characters")[i];
        if (!cj.contains("store")) continue;
        const StoreDef* def = data_.store(cj.at("store").at("id").get<std::string>());
        if (!def) continue;
        auto store = std::make_unique<Store>(*this, def, registry[i], false);
        if (!SaveData::store(cj.at("store"), *store, data_, registry, error)) return false;
        registry[i]->setStore(std::move(store));
    }
    for (Character* c : registry) c->updateItemSlot();
    sideBench_.clear();
    if (j.contains("sideBench")) {
        for (const Json& e : j.at("sideBench")) {
            const int i = e.get<int>();
            if (i >= 0 && i < static_cast<int>(registry.size())) sideBench_.push_back(registry[static_cast<size_t>(i)]);
        }
    }
    SaveData::uniques(j.at("uniques"), itemFactory_);
    return true;
}

bool Game::initFromSave(const std::string& name, std::string& error) {
    // DataControl.gameLoad sobre un juego recién creado.
    if (!initCommon()) {
        error = "Could not load the game data";
        return false;
    }
    std::string text;
    if (!files::readText(saves::path(saveDir_, name), text)) {
        error = "Could not load: " + name;
        return false;
    }
    const size_t end = text.find(saves::kHeaderEnd);
    const size_t start = end == std::string::npos ? 0 : text.find('\n', end);
    Json j = Json::parse(start == std::string::npos ? std::string() : text.substr(start), nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = "Save file is corrupt: " + name;
        return false;
    }
    try {
        if (!applySaveJson(j, error)) return false;
    } catch (const std::exception& e) {
        error = std::string("Save file is corrupt: ") + e.what();
        return false;
    }
    for (Character* m : party_.members) setupCharacterVisual(*m);
    updatePortraits();
    if (!mountMap(j.at("map").get<std::string>(), false)) {
        error = "Could not mount the map";
        return false;
    }
    moveOverland(0, 0);
    setDescription("Game Loaded!");
    saves::setLastSaved(saveDir_, name);
    logInfo("Partida cargada: %s", name.c_str());
    return true;
}

}  // namespace skald
