// A celebration over whatever page is on: the greeting at the day's first walk
// or the party at the goal, in the day's theme, as a picture over the whole
// screen: the pixel game (game_scene.h) or the garden (garden_scene.h).
//
// The picture dissolves in over the page, plays, and dissolves out through
// black. While it covers the screen the page under it rests (onCover) and an
// empty screen stands in for it, so nothing under the picture is redrawn and
// the frames come quickly. The garden's text is LVGL's, over the picture. A tap
// ends it early (onSkip).
#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <functional>

#include "celebrate.h"
#include "pixel_view.h"

namespace screen {

class Celebration {
   public:
    // What the pictures tell.
    struct PastDay {
        uint16_t minutes = 0;
        bool onGoal = false;
        bool tracked = false;  // within the history
        uint8_t weekday = 0;   // 0 Monday .. 6 Sunday
    };
    struct Facts {
        int day = 0;  // days since the history began, its first day being 1; 0 unknown
        uint32_t goalSeconds = 0;
        uint32_t todaySeconds = 0;
        uint32_t todaySteps = 0;
        std::array<PastDay, 13> past{};  // the 13 days before today, oldest first
        uint8_t todayWeekday = 0;
        int streak = 0;  // days on goal in a row up to yesterday
    };

    // Once the display is up.
    void build();
    // Shows `moment` in `theme` for `seconds`, replacing one still on screen.
    void show(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds);
    // The frame at `t` seconds, held still: for the simulator.
    void showFrame(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds, float t);
    void hide();
    bool showing() const { return view_.isOpen(); }

    // Called with true when a picture starts covering the screen, false once it is gone.
    void onCover(std::function<void(bool)> f) { onCover_ = std::move(f); }
    // Called when a tap ended a picture early (to stop its tune).
    void onSkip(std::function<void()> f) { onSkip_ = std::move(f); }

    // How smoothly the last picture played: frames drawn, the longest gap
    // between two of them, how long it was on.
    struct Frames {
        int count = 0;
        uint32_t slowestMs = 0;
        uint32_t ms = 0;
    };
    Frames lastFrames() const { return frameStats_; }

   private:
    bool start(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds);
    void drawFrame(float t);
    void showText(float t);
    void makeTexts();
    void deleteTexts();
    void end();
    static void onFrame(lv_timer_t* t);
    static void onTap(lv_event_t* e);

    PixelView view_;
    lv_obj_t* blank_ = nullptr;       // stands in for the page while the picture covers it
    lv_obj_t* coveredPage_ = nullptr;  // the page to bring back
    lv_timer_t* frames_ = nullptr;
    uint32_t startMs_ = 0;
    uint32_t lastFrameMs_ = 0;
    Frames frameStats_;
    float seconds_ = 0;
    celebrate::Theme theme_ = celebrate::Theme::Game;
    celebrate::Moment moment_ = celebrate::Moment::DayStart;
    Facts facts_;
    std::function<void(bool)> onCover_;
    std::function<void()> onSkip_;

    // The garden's text while it is on: a title and a line under it, the
    // weekday under each place of the bed and "today" under the last.
    lv_obj_t* title_ = nullptr;
    lv_obj_t* subtitle_ = nullptr;
    std::array<lv_obj_t*, 14> weekdays_{};
    lv_obj_t* todayLabel_ = nullptr;
    lv_opa_t textOpa_ = LV_OPA_TRANSP;
};

}  // namespace screen
