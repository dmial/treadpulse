// When the screen celebrates, and in which theme: a greeting at the first belt
// start of the day, a party when today's walking reaches the daily goal.
//
// One theme holds for the whole day, as the two moments tell one story: the
// garden's seed of the morning blooms at the goal, the game's START leads to
// LEVEL COMPLETE. The settings page picks it: the garden and the game day by
// day, or always one of them.
// Pure C++, no Arduino dependencies, so it can be unit-tested on the host.
#pragma once

#include <cstdint>
#include <optional>

namespace celebrate {

enum class Theme : uint8_t { Garden, Game };
enum class Choice : uint8_t { Alternate, Garden, Game };
enum class Moment : uint8_t { DayStart, Goal };

// Days since 1970-01-01 of a local day given as yyyymmdd.
int64_t dayNumber(int dayKey);

// The theme of the day `dayNumber` (see above): the one chosen, or for
// Alternate the garden on even days and the game on odd ones, so it changes
// every day and a restart keeps it.
Theme themeOfDay(Choice choice, int64_t dayNumber);
// The same for a day given as yyyymmdd.
Theme themeOf(Choice choice, int dayKey);

// The choice as kept in flash; a number it does not know reads as Alternate.
uint8_t toCode(Choice c);
Choice fromCode(uint8_t code);

// A day this short when the belt starts still counts as not begun: what a walk
// too short to keep, or a quick stop and go, may leave.
constexpr uint32_t kStartGraceS = 60;

// Watches today's walking for the two moments, each at most once a day.
// Whatever a day already had when the watcher first saw it (the board
// restarted, the clock just got set) is not celebrated afterwards.
class Watcher {
   public:
    // `dayKey`: today as yyyymmdd, 0 without a clock (nothing is celebrated
    // then); `todaySeconds`: today's walking, the walk in progress included;
    // `moving`: the belt moves now. Call it every tick; returns the moment to
    // celebrate now, if any.
    std::optional<Moment> update(int dayKey, uint32_t todaySeconds, uint32_t goalSeconds, bool moving);

   private:
    int dayKey_ = 0;         // the day the two flags are for
    bool started_ = false;   // its start greeted, or it had begun when first seen
    bool goalDone_ = false;  // its goal celebrated, or reached when first seen
    bool wasMoving_ = false;
};

}  // namespace celebrate
