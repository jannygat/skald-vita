#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace skald {

// Damage del original: una cantidad de daño con sus tipos, que se reduce con la armadura ("soak") y se ajusta con
// las resistencias del que lo recibe. Guarda los textos que se muestran como textos flotantes y en el registro.
class Damage {
public:
    explicit Damage(int amount) : amount_(amount) { addVerbose("Incoming damage: " + std::to_string(amount)); }
    Damage(int amount, const std::vector<std::string>& types) : Damage(amount) { addTypes(types); }
    // Damage(amount, types, target, source): el registro dice quién lo recibe y de quién viene.
    Damage(int amount, const std::vector<std::string>& types, const std::string& targetName, const std::string& sourceName)
        : amount_(amount) {
        addTypes(types);
        if (!targetName.empty() && !sourceName.empty()) {
            addVerbose(targetName + " takes takes damage from " + sourceName + ". Incoming amount: " + std::to_string(amount));
        } else if (!targetName.empty()) {
            addVerbose(targetName + " has incoming Damage: " + std::to_string(amount));
        } else {
            addVerbose("Incoming damage: " + std::to_string(amount));
        }
    }

    void addTypes(const std::vector<std::string>& types) {
        for (const std::string& t : types) addType(t);
    }
    void addType(const std::string& type) {
        if (type == "Magical") {
            magical_ = true;
        } else if (type == "Energy") {
            physical_ = false;
        } else {
            for (const std::string& t : types_) {
                if (t == type) return;
            }
            types_.push_back(type);
        }
    }
    bool isSlashing() const {
        for (const std::string& t : types_) {
            if (t == "Slashing") return true;
        }
        return false;
    }
    bool isPhysical() const { return physical_; }
    bool isMagical() const { return magical_; }
    const std::vector<std::string>& types() const { return types_; }

    void add(int amount, const std::string& description) {
        addVerbose(description + std::to_string(amount));
        amount_ += amount;
    }
    // applySoak: la armadura resta, pero el daño nunca baja de 1.
    void applySoak(int soak) {
        if (soak <= 0) return;
        soaked_ = true;
        addResult("Soak: -" + std::to_string(soak));
        addVerbose("Armor Soak reduced damage by " + std::to_string(soak) + ".");
        amount_ -= soak;
        if (amount_ < 1) amount_ = 1;
    }
    bool hasSoaked() const { return soaked_; }
    void multiply(float scale, const std::string& message) {
        amount_ = static_cast<int>(std::nearbyint(static_cast<float>(amount_) * scale));
        addVerbose(message + floatText(scale) + " to " + std::to_string(amount_));
    }
    int amount() const { return amount_ < 0 ? 0 : amount_; }
    // modulateDamage: la resistencia (en %) de un tipo. (Tal cual el original: entre 0 y 100, el daño pasa a ser
    // ese porcentaje.)
    void modulate(int resistance, const std::string& damageType) {
        if (amount_ == 0 || resistance == 0) return;
        const int before = amount_;
        if (resistance >= 100) {
            amount_ = 0;
            addResult("Immune: " + damageType);
            addVerbose("Immune to " + damageType + " Damage. Damage reduced to 0.");
        } else if (resistance > 0) {
            amount_ = static_cast<int>(std::ceil(static_cast<float>(amount_) * (static_cast<float>(resistance) / 100.0f)));
            addResult("Resistant: " + damageType);
            addVerbose(std::to_string(resistance) + "% Resistant to " + damageType + " Damage. Damage reduced by " +
                       std::to_string(before - amount_));
        } else {
            amount_ = static_cast<int>(std::ceil(static_cast<float>(amount_) * (1.0f + static_cast<float>(-resistance) / 100.0f)));
            addResult("Vulnerable: " + damageType);
            addVerbose("Vulnerable to " + damageType + " Damage. Damage increased by " + std::to_string(amount_ - before));
        }
    }
    // getResultString: los avisos y, si hay daño, "N Tipo, Tipo Damage".
    std::vector<std::string> resultStrings() const {
        std::vector<std::string> list = results_;
        if (amount_ <= 0) return list;
        list.push_back(std::to_string(amount_) + " " + printTypes() + " Damage");
        return list;
    }
    std::string verbose() const { return verbose_ + "Damage Taken: " + std::to_string(amount()) + " " + printTypes(); }
    void addVerbose(const std::string& s) { verbose_ += s + "\n\n"; }

private:
    static std::string floatText(float v) {
        // float.ToString() de C#: sin ceros de más.
        char buf[32];
        std::snprintf(buf, sizeof buf, "%g", static_cast<double>(v));
        return buf;
    }
    std::string printTypes() const {
        std::string s;
        for (size_t i = 0; i < types_.size(); ++i) s += (i ? ", " : "") + types_[i];
        return s;
    }
    void addResult(const std::string& s) {
        for (const std::string& r : results_) {
            if (r == s) return;
        }
        results_.push_back(s);
    }

    int amount_ = 0;
    bool soaked_ = false;
    bool magical_ = false;
    bool physical_ = true;
    std::vector<std::string> types_;
    std::vector<std::string> results_;
    std::string verbose_;
};

}  // namespace skald
