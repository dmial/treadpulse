// A full-screen picture of big square pixels, for the celebrations: a 200x120
// grid of palette colors, each shown as a 4x4 block of the 800x480 screen. It
// writes straight into LVGL's draw buffer while the screen is drawn, so a frame
// costs one pass over the screen and needs no full-size picture in memory.
// Palette index 0 is see-through: what is under it stays on screen.
#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <memory>

namespace screen {

class PixelView {
   public:
    static constexpr int32_t kW = 200, kH = 120, kScale = 4;
    static constexpr uint8_t kClear = 0;
    static constexpr int kColors = 64;

    // Fills a rectangle of the panel with one color, past LVGL. Given one, a
    // commit draws only the grid pixels that changed, straight onto the panel:
    // scattered changes (stars, rain) cost next to nothing, where LVGL would
    // redraw the whole screen. Without one (the simulator) LVGL draws them.
    using DirectFill = void (*)(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t rgb565);
    static void setDirectFill(DirectFill fill) { s_directFill = fill; }

    // A full-screen object on `parent`, empty until open().
    void create(lv_obj_t* parent);
    // Takes the grid's memory (24 KB, PSRAM on the board), all see-through,
    // and catches taps; close() gives the memory back, lets taps through and
    // has LVGL redraw what was under the picture.
    bool open();
    void close();
    bool isOpen() const { return px_ != nullptr; }
    lv_obj_t* obj() const { return obj_; }

    // Palette entry `index` (1..kColors-1) as 0xRRGGBB.
    void setColor(uint8_t index, uint32_t rgb);
    void clear(uint8_t index = kClear);
    void set(int32_t x, int32_t y, uint8_t index) {
        if (x >= 0 && x < kW && y >= 0 && y < kH) px_[y * kW + x] = index;
    }
    uint8_t get(int32_t x, int32_t y) const {
        return x >= 0 && x < kW && y >= 0 && y < kH ? px_[y * kW + x] : kClear;
    }
    void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index);

    // Redraws on screen all of it, or a part in grid coordinates.
    void invalidate();
    void invalidate(int32_t x, int32_t y, int32_t w, int32_t h);
    // Redraws on screen only what changed since the last commit (all of it the
    // first time): the way to show a new frame.
    void commit();

    // Microseconds spent writing pixels since the last call (for measuring).
    uint32_t takeDrawMicros();

   private:
    static void onDraw(lv_event_t* e);
    void draw(lv_layer_t* layer);
    void commitDirect();

    static DirectFill s_directFill;

    lv_obj_t* obj_ = nullptr;
    std::unique_ptr<uint8_t[]> px_;
    std::unique_ptr<uint8_t[]> shadow_;  // the grid as last committed
    std::unique_ptr<uint16_t[]> line_;  // a grid row spread out to screen pixels
    std::array<uint16_t, kColors> pal565_{};
    uint32_t drawMicros_ = 0;
};

}  // namespace screen
