// A celebration over whatever page is on: the greeting at the day's first walk
// or the party at the goal, in the day's theme. For now a banner with two
// lines of text; the pictures of the game and the garden come later. It hides
// by itself, and taps go through it to the page below, so the remote stays at
// hand.
#pragma once

#include <lvgl.h>

#include <cstdint>

#include "celebrate.h"

namespace screen {

class Celebration {
   public:
    // Once the display is up.
    void build();
    // Shows `moment` in `theme` for `seconds`, replacing one still on screen.
    // `goalSeconds`: the daily goal, named at the goal.
    void show(celebrate::Theme theme, celebrate::Moment moment, uint32_t goalSeconds, float seconds);
    void hide();
    bool showing() const;

   private:
    static void onTimer(lv_timer_t* t);

    lv_obj_t* panel_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* detail_ = nullptr;
    lv_timer_t* timer_ = nullptr;
};

}  // namespace screen
