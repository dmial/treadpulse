// A full-screen picture of square pixels, for the celebrations: a grid of
// palette colors, each grid pixel a 4x4 block of the 800x480 screen (200x120,
// the game's big pixels) or a 2x2 one (400x240, finer, the garden's). It
// writes straight into LVGL's draw buffer while the screen is drawn, so a frame
// costs one pass over the screen and needs no full-size picture in memory.
// Palette index 0 is see-through: what is under it stays on screen.
#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace screen {

class PixelView {
   public:
    static constexpr int32_t kScreenW = 800, kScreenH = 480;
    static constexpr uint8_t kClear = 0;
    static constexpr int kColors = 64;

    // Fills a rectangle of the panel with one color, past LVGL. Given one, a
    // commit draws only the grid pixels that changed, straight onto the panel:
    // scattered changes (stars, rain, swaying flowers) cost next to nothing,
    // where LVGL would redraw the whole screen. Without one (the simulator)
    // LVGL draws them.
    using DirectFill = void (*)(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t rgb565);
    static void setDirectFill(DirectFill fill) { s_directFill = fill; }

    // A full-screen object on `parent`, empty until open().
    void create(lv_obj_t* parent);
    // Takes the grid's memory (PSRAM on the board) for screen pixels `scale`
    // (2 or 4) to a grid pixel, all see-through, and catches taps; close()
    // gives the memory back, lets taps through and has LVGL redraw what was
    // under the picture.
    bool open(int32_t scale);
    void close();
    bool isOpen() const { return px_ != nullptr; }
    lv_obj_t* obj() const { return obj_; }
    int32_t width() const { return w_; }
    int32_t height() const { return h_; }
    int32_t scale() const { return scale_; }

    // Palette entry `index` (1..kColors-1) as 0xRRGGBB.
    void setColor(uint8_t index, uint32_t rgb);
    void clear(uint8_t index = kClear);
    void set(int32_t x, int32_t y, uint8_t index) {
        if (x >= 0 && x < w_ && y >= 0 && y < h_) px_[y * w_ + x] = index;
    }
    uint8_t get(int32_t x, int32_t y) const {
        return x >= 0 && x < w_ && y >= 0 && y < h_ ? px_[y * w_ + x] : kClear;
    }
    void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index);

    // LVGL objects drawn over the picture (its text): what changes under them
    // goes through LVGL, so they stay on top.
    void setOverlays(std::vector<lv_obj_t*> objs) { overlays_ = std::move(objs); }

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
    void commitLvgl();
    void commitDirect();

    static DirectFill s_directFill;

    lv_obj_t* obj_ = nullptr;
    int32_t scale_ = 4, w_ = kScreenW / 4, h_ = kScreenH / 4;
    std::unique_ptr<uint8_t[]> px_;
    std::unique_ptr<uint8_t[]> shadow_;  // the grid as last committed
    std::unique_ptr<uint16_t[]> line_;   // a grid row spread out to screen pixels
    std::array<uint16_t, kColors> pal565_{};
    std::vector<lv_obj_t*> overlays_;
    uint32_t drawMicros_ = 0;
};

}  // namespace screen
