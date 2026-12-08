// The 800x480 RGB panel behind LVGL: panel timings, backlight, the LVGL
// display and its draw buffer.
#pragma once

#include <cstdint>

namespace display {

// Panel, backlight and LVGL. Returns false when the panel does not start.
bool begin();

// Lets LVGL redraw what changed; call often from loop().
void loop();

// Draws pending changes right away, e.g. before a long blocking call.
void refreshNow();
// Fills a rectangle of the panel straight away, past LVGL (screen::PixelView).
void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t rgb565);

}  // namespace display
