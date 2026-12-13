#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/Random.h"
#include "game/TextTools.h"

namespace skald {

// DicePoolBase del original: se tiran poolSize + |repeticiones| dados y se quitan los peores (repeticiones
// positivas) o los mejores (negativas). DicePoolStandard = 2d6 + modificador; DicePoolVariable = un dado de
// min a max; DicePoolPercentile = 1d100.
struct DiceRoll {
    std::vector<int> dice;
    int modifier = 0;
    int unmodified() const {
        int sum = 0;
        for (int d : dice) sum += d;
        return sum;
    }
    int result() const { return unmodified() + modifier; }
    // getResultString: siempre dice "2d6", también en los dados variables (como el original).
    std::string resultString() const {
        return "(" + std::to_string(modifier) + ") + 2d6 (" + std::to_string(unmodified()) + ") = " + tags::kWhite +
               std::to_string(result()) + tags::kClose;
    }
};

inline DiceRoll rollDice(Random& random, int poolSize, int rerolls, int modifier, int minFace, int maxFace) {
    DiceRoll roll;
    roll.modifier = modifier;
    const int extra = rerolls < 0 ? -rerolls : rerolls;
    for (int i = 0; i < poolSize + extra; ++i) roll.dice.push_back(random.range(minFace, maxFace + 1));  // DiceBase.roll
    for (int i = 0; i < extra; ++i) {
        size_t pick = 0;
        for (size_t k = 1; k < roll.dice.size(); ++k) {
            if (rerolls > 0 ? roll.dice[k] < roll.dice[pick] : roll.dice[k] > roll.dice[pick]) pick = k;
        }
        roll.dice.erase(roll.dice.begin() + static_cast<long>(pick));
    }
    return roll;
}
inline DiceRoll rollStandard(Random& random, int rerolls, int modifier) { return rollDice(random, 2, rerolls, modifier, 1, 6); }
inline int rollVariable(Random& random, int min, int max, int rerolls = 0) { return rollDice(random, 1, rerolls, 0, min, max).result(); }
inline int rollPercentile(Random& random) { return rollVariable(random, 1, 100); }

// SkaldNumericContainer: una suma con sus partes, que el registro de combate enseña ("Nombre  valor" y "TOTAL").
struct NumericContainer {
    std::vector<std::pair<std::string, int>> entries;
    void add(const std::string& name, int value) {
        if (value != 0) entries.emplace_back(name, value);  // addEntryButIgnoreZero
    }
    int total() const {
        int t = 0;
        for (const auto& e : entries) t += e.second;
        return t;
    }
    std::string print() const {
        std::string s;
        for (const auto& e : entries) s += text::nameValuePair(e.first, std::to_string(e.second)) + "\n";
        return s + text::nameValuePair("TOTAL", std::to_string(total()));
    }
};

// SkaldTestBase y sus derivados: resultado de una prueba y su texto (getReturnString).
struct SkaldTest {
    bool success = false;
    std::string header;
    std::string body;  // lo que va tras "SUCCESS: " o "FAILURE: "
    std::string returnString() const {
        std::string s = header.empty() ? "" : header + "\n\n";
        s += success ? std::string(tags::kGreenLight) + "SUCCESS" + tags::kClose : std::string(tags::kRedLight) + "FAILURE" + tags::kClose;
        return s + ": " + body;
    }
};

// SkaldTestRandomBase.getReturnString: "Atributo (mod) + 2d6 (n) = r beats Objetivo …".
inline std::string testRollText(const std::string& attribute, const DiceRoll& roll, bool success, const std::string& target,
                                const std::string& targetResult) {
    std::string s = attribute.empty() ? "" : attribute + " ";
    s += roll.resultString() + (success ? " beats " : " does not beat ") + (target.empty() ? "Difficulty" : target) + " " + targetResult;
    return s;
}

// SkaldTestRandomVsRandom: 2d6 + habilidad (con repeticiones) contra 2d6 + dificultad.
inline SkaldTest testRandomVsRandom(Random& random, int ability, const std::string& attribute, int difficulty, const std::string& target,
                                    int rerolls = 1) {
    const DiceRoll mine = rollStandard(random, rerolls, ability);
    const DiceRoll theirs = rollStandard(random, 0, difficulty);
    SkaldTest t;
    t.success = mine.result() >= theirs.result();
    t.body = testRollText(attribute, mine, t.success, target, theirs.resultString());
    return t;
}

// SkaldTestRandomVsStatic: 2d6 + atributo (con repeticiones, 1 por defecto) contra un número fijo.
inline SkaldTest testRandomVsStatic(Random& random, int value, const std::string& attribute, int difficulty, int rerolls = 1) {
    const DiceRoll roll = rollStandard(random, rerolls, value);
    SkaldTest t;
    t.success = roll.result() >= difficulty;
    t.body = testRollText(attribute, roll, t.success, "Difficulty", std::string(tags::kWhite) + std::to_string(difficulty) + tags::kClose);
    return t;
}

// SkaldTestPercentile: (rareza del original) 2d6 + porcentaje (con 1 repetición) contra 1d100.
inline bool testPercentile(Random& random, int target, int rerolls = 1) {
    const int roll = rollStandard(random, rerolls, target).result();
    return roll > rollPercentile(random);
}

}  // namespace skald
