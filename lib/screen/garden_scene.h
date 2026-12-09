// The garden's pictures, frame by frame, on a fine PixelView grid (scale 2,
// 400x240): the last two weeks as a flower bed, one place a day, today last.
// A day on goal is a flower as tall as its minutes, a day short of it a shoot,
// a day without walking bare soil (a mound).
//
// Day start (5.2 s): a seed falls on today's place and sprouts; birds sing.
// Goal (7.5 s): today's shoot grows and opens into a gold flower with a glow,
// a gust sways the bed, pollen rises.
// Shapes are drawn in screen pixels and land on the grid; text (the title and
// the weekdays) is LVGL's, over the picture (celebration.cpp). Timed to the
// tunes in lib/celebrate/tunes.cpp.
#pragma once

#include <array>
#include <cstdint>

#include "celebrate.h"
#include "pixel_view.h"

namespace screen {
namespace garden {

constexpr int32_t kScale = 2;
constexpr int kPastDays = 13;  // the bed's places before today's
constexpr int kPlaces = kPastDays + 1;
constexpr float kGround = 372;  // the soil's top, in screen pixels

struct Day {
    uint16_t minutes = 0;
    bool onGoal = false;
    bool tracked = false;  // within the history; before it, nothing grows
};

struct Facts {
    std::array<Day, kPastDays> past{};  // oldest first
    uint16_t todayMinutes = 0;
};

// The centre of place `i` (0..kPlaces-1, today last), in screen pixels.
float placeX(int i);

// The colors of `moment`'s picture (its sky differs), set before drawing it.
void setPalette(PixelView& v, celebrate::Moment moment);
// The color the picture fades out through.
uint8_t black();

// Draws the whole frame at `t` seconds (opaque, every grid pixel set).
void drawDayStart(PixelView& v, float t, const Facts& f);
void drawGoal(PixelView& v, float t, const Facts& f);

}  // namespace garden
}  // namespace screen
