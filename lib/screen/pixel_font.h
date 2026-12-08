// Letters for the pixel pictures: our own 5x7 glyphs on the PixelView grid, one
// grid pixel (4x4 on screen) a dot, so text has the same big pixels as the
// rest of the picture. Capitals, digits, space and ! : . - only.
#pragma once

#include <cstdint>

#include "pixel_view.h"

namespace screen {
namespace pixelfont {

constexpr int32_t kGlyphW = 5, kGlyphH = 7, kAdvance = 6;

// Width of `text` in grid pixels, without the gap after the last letter.
int32_t width(const char* text);

// Draws `text` with its top left at (x, y) in palette color `color`; with a
// `shadow` color, a shadow one pixel down and right first.
void draw(PixelView& v, int32_t x, int32_t y, const char* text, uint8_t color, uint8_t shadow = PixelView::kClear);

// The same, centred on x.
void drawCentered(PixelView& v, int32_t centerX, int32_t y, const char* text, uint8_t color,
                  uint8_t shadow = PixelView::kClear);

}  // namespace pixelfont
}  // namespace screen
