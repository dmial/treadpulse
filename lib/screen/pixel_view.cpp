#include "pixel_view.h"

#include <algorithm>
#include <cstring>
#include <new>

#ifdef ARDUINO
#include <Arduino.h>
#else
#include <chrono>
#endif

namespace screen {

namespace {

uint32_t nowMicros() {
#ifdef ARDUINO
    return micros();
#else
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

}  // namespace

void PixelView::create(lv_obj_t* parent) {
    obj_ = lv_obj_create(parent);
    lv_obj_remove_style_all(obj_);
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj_, 0, 0);
    lv_obj_set_size(obj_, kW * kScale, kH * kScale);
    lv_obj_add_event_cb(obj_, onDraw, LV_EVENT_DRAW_MAIN, this);
    // Always there, drawing nothing while closed: showing a hidden object would
    // redraw the whole page under it first. Closed, taps go through.
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
}

bool PixelView::open() {
    if (!px_) {
        // Big enough to come from PSRAM on the board.
        px_.reset(new (std::nothrow) uint8_t[kW * kH]);
        line_.reset(new (std::nothrow) uint16_t[kW * kScale]);
        if (!px_ || !line_) {
            px_.reset();
            line_.reset();
            return false;
        }
        clear();
        // All see-through: the screen stays as it is until the first commit.
        if (!s_directFill) invalidate();
    }
    lv_obj_add_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
    return true;
}

void PixelView::close() {
    if (!px_) return;
    px_.reset();
    shadow_.reset();
    line_.reset();
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
    invalidate();  // LVGL draws the page again in its place
}

void PixelView::setColor(uint8_t index, uint32_t rgb) {
    if (index == kClear || index >= kColors) return;
    const lv_color_t c = lv_color_hex(rgb);
    pal565_[index] = lv_color_to_u16(c);
}

void PixelView::clear(uint8_t index) { std::fill(px_.get(), px_.get() + kW * kH, index); }

void PixelView::fill(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index) {
    const int32_t x1 = std::max<int32_t>(x, 0), x2 = std::min<int32_t>(x + w, kW);
    const int32_t y1 = std::max<int32_t>(y, 0), y2 = std::min<int32_t>(y + h, kH);
    for (int32_t r = y1; r < y2; ++r) {
        std::fill(px_.get() + r * kW + x1, px_.get() + r * kW + x2, index);
    }
}

void PixelView::invalidate() {
    if (obj_) lv_obj_invalidate(obj_);
}

void PixelView::invalidate(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (!obj_) return;
    lv_area_t a;
    a.x1 = x * kScale;
    a.y1 = y * kScale;
    a.x2 = (x + w) * kScale - 1;
    a.y2 = (y + h) * kScale - 1;
    lv_obj_invalidate_area(obj_, &a);
}

uint32_t PixelView::takeDrawMicros() {
    const uint32_t us = drawMicros_;
    drawMicros_ = 0;
    return us;
}

void PixelView::onDraw(lv_event_t* e) {
    auto* self = static_cast<PixelView*>(lv_event_get_user_data(e));
    if (self->px_) self->draw(lv_event_get_layer(e));
}

// By the time an object's draw event comes, LVGL (one software draw unit, no
// OS) has finished everything under it in this part of the screen, so the
// pixels can go straight into the buffer: each grid row is spread out once into
// a line of screen pixels, then copied into its four screen rows, around the
// see-through runs.
void PixelView::draw(lv_layer_t* layer) {
    static_assert(kScale == 4, "the line is spread four pixels at a time");
    const uint32_t start = nowMicros();
    lv_area_t coords, a;
    lv_obj_get_coords(obj_, &coords);
    const lv_area_t& clip = layer->_clip_area;
    a.x1 = std::max(clip.x1, coords.x1);
    a.y1 = std::max(clip.y1, coords.y1);
    a.x2 = std::min(clip.x2, coords.x2);
    a.y2 = std::min(clip.y2, coords.y2);
    if (a.x1 > a.x2 || a.y1 > a.y2) return;
    lv_draw_buf_t* buf = layer->draw_buf;
    if (buf->header.cf != LV_COLOR_FORMAT_RGB565) return;  // the display's own format only

    const int32_t ox = coords.x1, oy = coords.y1;
    const int32_t sx0 = (a.x1 - ox) / kScale, sx1 = (a.x2 - ox) / kScale;
    int32_t lastSy = -1;
    bool holes = false;
    for (int32_t y = a.y1; y <= a.y2; ++y) {
        const int32_t sy = (y - oy) / kScale;
        const uint8_t* src = &px_[static_cast<size_t>(sy) * kW];
        if (sy != lastSy) {
            holes = false;
            for (int32_t sx = sx0; sx <= sx1; ++sx) {
                const uint8_t i = src[sx];
                holes |= i == kClear;
                const uint16_t v = pal565_[i];
                uint16_t* l = &line_[sx * kScale];
                l[0] = l[1] = l[2] = l[3] = v;
            }
            lastSy = sy;
        }
        auto* dst = static_cast<uint16_t*>(lv_draw_buf_goto_xy(buf, a.x1 - layer->buf_area.x1,
                                                               y - layer->buf_area.y1));
        if (!holes) {
            std::memcpy(dst, &line_[a.x1 - ox], static_cast<size_t>(a.x2 - a.x1 + 1) * sizeof(uint16_t));
            continue;
        }
        for (int32_t sx = sx0; sx <= sx1;) {
            if (src[sx] == kClear) {
                ++sx;
                continue;
            }
            int32_t e = sx;
            while (e < sx1 && src[e + 1] != kClear) ++e;
            const int32_t x1 = std::max(a.x1, ox + sx * kScale), x2 = std::min(a.x2, ox + (e + 1) * kScale - 1);
            std::memcpy(dst + (x1 - a.x1), &line_[x1 - ox], static_cast<size_t>(x2 - x1 + 1) * sizeof(uint16_t));
            sx = e + 1;
        }
    }
    drawMicros_ += nowMicros() - start;
}

// What changed since the last commit, as few rectangles: band by band of
// kBand grid rows (one LVGL draw chunk), the changed columns grouped where they
// lie close together. Too many groups and each band becomes one rectangle.
void PixelView::commit() {
    if (!px_) return;
    if (s_directFill) {
        commitDirect();
        return;
    }
    if (!shadow_) {
        shadow_.reset(new (std::nothrow) uint8_t[kW * kH]);
        invalidate();
        if (shadow_) std::memcpy(shadow_.get(), px_.get(), kW * kH);
        return;
    }
    constexpr int32_t kBand = 6, kGap = 6, kMaxRects = 24;
    struct Rect {
        int32_t x1, y1, x2, y2;
    };
    Rect rects[kMaxRects];
    int n = 0;
    bool tooMany = false;
    for (int32_t b = 0; b < kH && !tooMany; b += kBand) {
        const int32_t rows = std::min(kBand, kH - b);
        if (std::memcmp(&px_[b * kW], &shadow_[b * kW], static_cast<size_t>(rows * kW)) == 0) continue;
        int32_t runStart = -1, runEnd = -1, top = kH, bottom = -1;
        for (int32_t x = 0; x <= kW; ++x) {
            bool changed = false;
            if (x < kW) {
                for (int32_t r = b; r < b + rows; ++r) {
                    if (px_[r * kW + x] != shadow_[r * kW + x]) {
                        changed = true;
                        top = std::min(top, r);
                        bottom = std::max(bottom, r);
                    }
                }
            }
            if (changed) {
                if (runStart < 0) runStart = x;
                runEnd = x;
            } else if (runStart >= 0 && (x == kW || x - runEnd > kGap)) {
                if (n == kMaxRects) {
                    tooMany = true;
                    break;
                }
                rects[n++] = {runStart, top, runEnd, bottom};
                runStart = -1;
                top = kH;
                bottom = -1;
            }
        }
    }
    if (tooMany) {
        invalidate();
    } else {
        for (int i = 0; i < n; ++i) {
            invalidate(rects[i].x1, rects[i].y1, rects[i].x2 - rects[i].x1 + 1, rects[i].y2 - rects[i].y1 + 1);
        }
    }
    std::memcpy(shadow_.get(), px_.get(), kW * kH);
}

// The same, straight onto the panel: each run of changed grid pixels of one
// color is one rectangle. The grid starts see-through (what LVGL drew), and a
// pixel turning see-through again is left to LVGL, which knows what is under it.
void PixelView::commitDirect() {
    if (!shadow_) {
        shadow_.reset(new (std::nothrow) uint8_t[kW * kH]);
        if (!shadow_) {
            invalidate();
            return;
        }
        std::fill(shadow_.get(), shadow_.get() + kW * kH, kClear);
    }
    lv_area_t coords;
    lv_obj_get_coords(obj_, &coords);
    for (int32_t y = 0; y < kH; ++y) {
        const uint8_t* now = &px_[y * kW];
        uint8_t* was = &shadow_[y * kW];
        if (std::memcmp(now, was, kW) == 0) continue;
        for (int32_t x = 0; x < kW;) {
            if (now[x] == was[x]) {
                ++x;
                continue;
            }
            const uint8_t c = now[x];
            int32_t e = x;
            while (e + 1 < kW && now[e + 1] != was[e + 1] && now[e + 1] == c) ++e;
            if (c == kClear) {
                invalidate(x, y, e - x + 1, 1);
            } else {
                s_directFill(coords.x1 + x * kScale, coords.y1 + y * kScale, (e - x + 1) * kScale, kScale,
                             pal565_[c]);
            }
            x = e + 1;
        }
        std::memcpy(was, now, kW);
    }
}

PixelView::DirectFill PixelView::s_directFill = nullptr;

}  // namespace screen
