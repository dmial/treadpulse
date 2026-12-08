// The pixel game's pictures, frame by frame, on the PixelView grid: the day as
// a level. Its own walker, sky and ground; nothing here comes from a game.
//
// Day start (4.8 s): the walker runs in and jumps, "DAY n" (days since the
// history began), a blinking "START!".
// Goal (7 s): "LEVEL" and "COMPLETE" drop in, today's minutes and steps count
// up, three stars light, coloured pixels rain, the walker jumps for joy.
// Timed to the tunes in lib/celebrate/tunes.cpp.
#pragma once

#include <cstdint>

#include "pixel_view.h"

namespace screen {
namespace game {

struct Facts {
    int day = 0;  // DAY n; 0 leaves the line out (no clock)
    uint32_t minutes = 0;
    uint32_t steps = 0;
};

// The colors of both pictures, set once before drawing.
void setPalette(PixelView& v);
// The color a picture fades out through.
uint8_t black();

// Draws the whole frame at `t` seconds (opaque, every grid pixel set).
void drawDayStart(PixelView& v, float t, const Facts& f);
void drawGoal(PixelView& v, float t, const Facts& f);

}  // namespace game
}  // namespace screen
