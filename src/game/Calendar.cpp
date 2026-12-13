#include "game/Calendar.h"

namespace skald {

namespace {
constexpr uint64_t kSecondsInYear = 33696000;  // 390 días
constexpr const char* kYellowTag = "<color=#EDF171>";  // C64Color.YELLOW_TAG
constexpr const char* kWhiteTag = "<color=#ffffff>";   // C64Color.ATTRIBUTE_VALUE_TAG (WHITE_TAG)

std::string twoDigits(int value) {
    std::string s = std::to_string(value);
    return s.size() == 1 ? "0" + s : s;
}
}  // namespace

std::string formatNameValueYellow(const std::string& name, const std::string& value) {
    // TextTools.addColor(name, YELLOW_TAG) (que añade un tabulador) + ATTRIBUTE_VALUE_TAG + value + "</color>"
    return std::string(kYellowTag) + name + "</color>\t" + kWhiteTag + value + "</color>";
}

void Calendar::setNewGame() {
    addYears(2997);
    addDays(150);
    addHours(12);
    startDay_ = 150;
}

void Calendar::addSeconds(int seconds) {
    seconds_ += static_cast<uint64_t>(seconds);
    while (seconds_ >= kSecondsInYear) {
        seconds_ -= kSecondsInYear;
        addYears(1);
    }
}

void Calendar::setHour(int target) {
    if (target < 0 || target > 24) return;
    for (int i = 0; i < 48 && hour() != target; ++i) addHours(1);
}

Calendar::TimeOfDay Calendar::timeOfDay() const {
    const int h = hour();
    if (h < 19 && h >= 8) return TimeOfDay::Day;
    if (h >= 20 || h < 7) return TimeOfDay::Night;
    if (h >= 7 && h < 8) return TimeOfDay::Dawn;
    if (h >= 19 && h < 20) return TimeOfDay::Dusk;
    return TimeOfDay::Day;
}

std::string Calendar::time() const { return twoDigits(hour()) + ":" + twoDigits(minutes()); }

std::string Calendar::dayTimeString() const {
    switch (timeOfDay()) {
        case TimeOfDay::Night: return "Night";
        case TimeOfDay::Dusk: return "Dusk";
        case TimeOfDay::Dawn: return "Dawn";
        default: return "Day";
    }
}

std::string Calendar::printDayTime() const { return "Day " + std::to_string(day()) + " (" + time() + "). "; }

std::string Calendar::printDayTimeFormatted() const {
    return formatNameValueYellow("Time:", time() + "\n") + formatNameValueYellow("Day:", std::to_string(day()));
}

}  // namespace skald
