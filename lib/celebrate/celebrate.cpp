#include "celebrate.h"

namespace celebrate {

int64_t dayNumber(int dayKey) {
    // days_from_civil (Howard Hinnant): the proleptic Gregorian calendar.
    int y = dayKey / 10000;
    const unsigned m = static_cast<unsigned>(dayKey / 100 % 100);
    const unsigned d = static_cast<unsigned>(dayKey % 100);
    if (m <= 2) --y;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned mp = m > 2 ? m - 3 : m + 9;  // March first
    const unsigned doy = (153 * mp + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

Theme themeOfDay(Choice choice, int64_t day) {
    switch (choice) {
        case Choice::Garden:
            return Theme::Garden;
        case Choice::Game:
            return Theme::Game;
        case Choice::Alternate:
            break;
    }
    return day % 2 == 0 ? Theme::Garden : Theme::Game;
}

Theme themeOf(Choice choice, int dayKey) { return themeOfDay(choice, dayNumber(dayKey)); }

uint8_t toCode(Choice c) { return static_cast<uint8_t>(c); }

Choice fromCode(uint8_t code) {
    switch (code) {
        case static_cast<uint8_t>(Choice::Garden):
            return Choice::Garden;
        case static_cast<uint8_t>(Choice::Game):
            return Choice::Game;
        default:
            return Choice::Alternate;
    }
}

std::optional<Moment> Watcher::update(int dayKey, uint32_t todaySeconds, uint32_t goalSeconds, bool moving) {
    const bool startsMoving = moving && !wasMoving_;
    wasMoving_ = moving;
    if (dayKey == 0) return std::nullopt;
    if (dayKey != dayKey_) {
        // A day seen for the first time: what it already has is no news.
        dayKey_ = dayKey;
        started_ = todaySeconds > kStartGraceS;
        goalDone_ = goalSeconds == 0 || todaySeconds >= goalSeconds;
    }
    if (!goalDone_ && todaySeconds >= goalSeconds) {
        goalDone_ = true;
        started_ = true;
        return Moment::Goal;
    }
    if (!started_ && startsMoving) {
        started_ = true;
        if (todaySeconds <= kStartGraceS) return Moment::DayStart;
    }
    return std::nullopt;
}

}  // namespace celebrate
