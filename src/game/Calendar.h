#pragma once

#include <cstdint>
#include <string>

namespace skald {

class SaveData;

// Calendar del original: segundos desde el inicio del año y el año. Días de 24 h, años de 390 días (13 meses
// de 30). Una partida nueva empieza el año 2997, día 150, a las 12:00 (Calendar.setCalendar).
class Calendar {
    friend class SaveData;  // partidas guardadas (SaveGame.cpp)

public:
    enum class TimeOfDay { Night, Dawn, Day, Dusk };

    void setNewGame();
    void addSeconds(int seconds);
    void addMinutes(int minutes) { addSeconds(minutes * 60); }
    void addHours(int hours) { addMinutes(hours * 60); }
    void addDays(int days) { addHours(days * 24); }
    void addYears(int years) { year_ += years; }
    void setHour(int hour);  // avanza hasta esa hora

    int hour() const { return static_cast<int>(seconds_ / 3600 % 24); }
    int minutes() const { return static_cast<int>(seconds_ / 60 % 60); }
    uint64_t day() const { return seconds_ / 86400; }
    int year() const { return year_; }
    uint64_t dayTotal() const { return static_cast<uint64_t>(year_) * 390 + day(); }
    uint64_t daysSinceStart() const { return day() - startDay_; }

    TimeOfDay timeOfDay() const;
    bool isDay() const { return timeOfDay() == TimeOfDay::Day; }
    bool isNight() const { return timeOfDay() == TimeOfDay::Night; }
    bool isDawn() const { return timeOfDay() == TimeOfDay::Dawn; }
    bool isDusk() const { return timeOfDay() == TimeOfDay::Dusk; }
    float hourInMinuteProgression() const { return static_cast<float>(minutes()) / 60.0f; }

    std::string time() const;                  // "12:05"
    std::string dayTimeString() const;         // "Day", "Night", "Dawn", "Dusk"
    std::string printDayTime() const;          // "Day 150 (12:05). "
    std::string printDayTimeFormatted() const; // "Time: 12:05\nDay: 150" con colores

private:
    uint64_t seconds_ = 0;
    int year_ = 0;
    uint64_t startDay_ = 0;
};

// TextTools.formateNameValuePairYellow: nombre en amarillo y valor en blanco.
std::string formatNameValueYellow(const std::string& name, const std::string& value);

}  // namespace skald
