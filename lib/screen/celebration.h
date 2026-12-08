// A celebration over whatever page is on: the greeting at the day's first walk
// or the party at the goal, in the day's theme.
//
// The game is a picture of big pixels over the whole screen (game_scene.h):
// it dissolves in over the page, plays, and dissolves out through black. While
// it covers the screen the page under it can rest (onCover), so nothing under
// it is redrawn and the frames come quickly. A tap ends it early (onSkip).
// The garden is for now a banner with two lines of text, which taps go through.
#pragma once

#include <lvgl.h>

#include <cstdint>
#include <functional>

#include "celebrate.h"
#include "pixel_view.h"

namespace screen {

class Celebration {
   public:
    // What the pictures tell.
    struct Facts {
        int day = 0;  // days since the history began, its first day being 1; 0 unknown
        uint32_t goalSeconds = 0;
        uint32_t todaySeconds = 0;
        uint32_t todaySteps = 0;
    };

    // Once the display is up.
    void build();
    // Shows `moment` in `theme` for `seconds`, replacing one still on screen.
    void show(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds);
    // The frame at `t` seconds, held still: for the simulator.
    void showFrame(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds, float t);
    void hide();
    bool showing() const;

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
    bool startPicture(celebrate::Moment moment, const Facts& facts, float seconds);
    void drawPicture(float t);
    void endPicture();
    void showBanner(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds);
    void hideBanner();
    static void onFrame(lv_timer_t* t);
    static void onBannerTimer(lv_timer_t* t);
    static void onTap(lv_event_t* e);

    // The game's picture.
    PixelView view_;
    lv_timer_t* frames_ = nullptr;
    uint32_t startMs_ = 0;
    uint32_t lastFrameMs_ = 0;
    Frames frameStats_;
    float seconds_ = 0;
    celebrate::Moment moment_ = celebrate::Moment::DayStart;
    Facts facts_;
    std::function<void(bool)> onCover_;
    std::function<void()> onSkip_;

    // The garden's banner, for now.
    lv_obj_t* panel_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* detail_ = nullptr;
    lv_timer_t* bannerTimer_ = nullptr;
};

}  // namespace screen
