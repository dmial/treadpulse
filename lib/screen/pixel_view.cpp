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

bool overlaps(const lv_area_t& a, const lv_area_t& b) {
    return a.x1 <= b.x2 && b.x1 <= a.x2 && a.y1 <= b.y2 && b.y1 <= a.y2;
}

void grow(lv_area_t& into, const lv_area_t& a) {
    into.x1 = std::min(into.x1, a.x1);
    into.y1 = std::min(into.y1, a.y1);
    into.x2 = std::max(into.x2, a.x2);
    into.y2 = std::max(into.y2, a.y2);
}

}  // namespace

void PixelView::create(lv_obj_t* parent) {
    obj_ = lv_obj_create(parent);
    lv_obj_remove_style_all(obj_);
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj_, 0, 0);
    lv_obj_set_size(obj_, kScreenW, kScreenH);
    lv_obj_add_event_cb(obj_, onDraw, LV_EVENT_DRAW_MAIN, this);
    // Always there, drawing nothing while closed: showing a hidden object would
    // redraw the whole page under it first. Closed, taps go through.
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
}

bool PixelView::open(int32_t scale) {
    close();
    scale_ = scale == 2 ? 2 : 4;
    w_ = kScreenW / scale_;
    h_ = kScreenH / scale_;
    // Big enough to come from PSRAM on the board.
    px_.reset(new (std::nothrow) uint8_t[w_ * h_]);
    line_.reset(new (std::nothrow) uint16_t[kScreenW]);
    if (!px_ || !line_) {
        px_.reset();
        line_.reset();
        return false;
    }
    clear();
    // All see-through: the screen stays as it is until the first commit.
    if (!s_directFill) invalidate();
    lv_obj_add_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
    return true;
}

void PixelView::close() {
    overlays_.clear();
    if (!px_) return;
    px_.reset();
    shadow_.reset();
    line_.reset();
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
    invalidate();  // LVGL draws the page again in its place
}

void PixelView::setColor(uint8_t index, uint32_t rgb) {
    if (index == kClear || index >= kColors) return;
    pal565_[index] = lv_color_to_u16(lv_color_hex(rgb));
}

void PixelView::clear(uint8_t index) { std::fill(px_.get(), px_.get() + w_ * h_, index); }

void PixelView::fill(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index) {
    const int32_t x1 = std::max<int32_t>(x, 0), x2 = std::min<int32_t>(x + w, w_);
    const int32_t y1 = std::max<int32_t>(y, 0), y2 = std::min<int32_t>(y + h, h_);
    for (int32_t r = y1; r < y2; ++r) {
        std::fill(px_.get() + r * w_ + x1, px_.get() + r * w_ + x2, index);
    }
}

void PixelView::invalidate() {
    if (obj_) lv_obj_invalidate(obj_);
}

void PixelView::invalidate(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (!obj_) return;
    lv_area_t a;
    a.x1 = x * scale_;
    a.y1 = y * scale_;
    a.x2 = (x + w) * scale_ - 1;
    a.y2 = (y + h) * scale_ - 1;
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
// a line of screen pixels, then copied into its screen rows, around the
// see-through runs.
void PixelView::draw(lv_layer_t* layer) {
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
    const int32_t sx0 = (a.x1 - ox) / scale_, sx1 = (a.x2 - ox) / scale_;
    int32_t lastSy = -1;
    bool holes = false;
    for (int32_t y = a.y1; y <= a.y2; ++y) {
        const int32_t sy = (y - oy) / scale_;
        const uint8_t* src = &px_[static_cast<size_t>(sy) * w_];
        if (sy != lastSy) {
            holes = false;
            for (int32_t sx = sx0; sx <= sx1; ++sx) {
                const uint8_t i = src[sx];
                holes |= i == kClear;
                const uint16_t v = pal565_[i];
                uint16_t* l = &line_[sx * scale_];
                for (int32_t k = 0; k < scale_; ++k) l[k] = v;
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
            const int32_t x1 = std::max(a.x1, ox + sx * scale_), x2 = std::min(a.x2, ox + (e + 1) * scale_ - 1);
            std::memcpy(dst + (x1 - a.x1), &line_[x1 - ox], static_cast<size_t>(x2 - x1 + 1) * sizeof(uint16_t));
            sx = e + 1;
        }
    }
    drawMicros_ += nowMicros() - start;
}

void PixelView::commit() {
    if (!px_) return;
    if (s_directFill) {
        commitDirect();
    } else {
        commitLvgl();
    }
}

// What changed since the last commit, as few rectangles for LVGL: band by band
// of grid rows (about one LVGL draw chunk), the changed columns grouped where
// they lie close together. Too many groups and the whole picture is redrawn.
void PixelView::commitLvgl() {
    const size_t cells = static_cast<size_t>(w_ * h_);
    if (!shadow_) {
        shadow_.reset(new (std::nothrow) uint8_t[cells]);
        invalidate();
        if (shadow_) std::memcpy(shadow_.get(), px_.get(), cells);
        return;
    }
    const int32_t band = 24 / scale_, gap = 24 / scale_;
    constexpr int kMaxRects = 24;
    struct Rect {
        int32_t x1, y1, x2, y2;
    };
    Rect rects[kMaxRects];
    int n = 0;
    bool tooMany = false;
    for (int32_t b = 0; b < h_ && !tooMany; b += band) {
        const int32_t rows = std::min(band, h_ - b);
        if (std::memcmp(&px_[b * w_], &shadow_[b * w_], static_cast<size_t>(rows * w_)) == 0) continue;
        int32_t runStart = -1, runEnd = -1, top = h_, bottom = -1;
        for (int32_t x = 0; x <= w_; ++x) {
            bool changed = false;
            if (x < w_) {
                for (int32_t r = b; r < b + rows; ++r) {
                    if (px_[r * w_ + x] != shadow_[r * w_ + x]) {
                        changed = true;
                        top = std::min(top, r);
                        bottom = std::max(bottom, r);
                    }
                }
            }
            if (changed) {
                if (runStart < 0) runStart = x;
                runEnd = x;
            } else if (runStart >= 0 && (x == w_ || x - runEnd > gap)) {
                if (n == kMaxRects) {
                    tooMany = true;
                    break;
                }
                rects[n++] = {runStart, top, runEnd, bottom};
                runStart = -1;
                top = h_;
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
    std::memcpy(shadow_.get(), px_.get(), cells);
}

// The same, straight onto the panel: each run of changed grid pixels of one
// color is one rectangle. The grid starts see-through (what LVGL drew). A run
// that turns see-through again, or lies under an overlay, is left to LVGL,
// which knows what is under it and draws the overlay over it.
void PixelView::commitDirect() {
    const size_t cells = static_cast<size_t>(w_ * h_);
    if (!shadow_) {
        shadow_.reset(new (std::nothrow) uint8_t[cells]);
        if (!shadow_) {
            invalidate();
            return;
        }
        std::fill(shadow_.get(), shadow_.get() + cells, kClear);
    }
    lv_area_t coords;
    lv_obj_get_coords(obj_, &coords);
    // The overlays on screen now, and what changed under each.
    constexpr size_t kMaxOverlays = 24;
    lv_area_t over[kMaxOverlays], dirty[kMaxOverlays];
    bool touched[kMaxOverlays] = {};
    size_t overCount = 0;
    for (lv_obj_t* o : overlays_) {
        if (overCount == kMaxOverlays) break;
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_obj_get_coords(o, &over[overCount++]);
    }
    for (int32_t y = 0; y < h_; ++y) {
        const uint8_t* now = &px_[y * w_];
        uint8_t* was = &shadow_[y * w_];
        if (std::memcmp(now, was, static_cast<size_t>(w_)) == 0) continue;
        for (int32_t x = 0; x < w_;) {
            if (now[x] == was[x]) {
                ++x;
                continue;
            }
            const uint8_t c = now[x];
            int32_t e = x;
            while (e + 1 < w_ && now[e + 1] != was[e + 1] && now[e + 1] == c) ++e;
            const lv_area_t run{coords.x1 + x * scale_, coords.y1 + y * scale_, coords.x1 + (e + 1) * scale_ - 1,
                                coords.y1 + (y + 1) * scale_ - 1};
            bool underOverlay = false;
            for (size_t i = 0; i < overCount; ++i) {
                if (!overlaps(run, over[i])) continue;
                if (touched[i]) {
                    grow(dirty[i], run);
                } else {
                    dirty[i] = run;
                    touched[i] = true;
                }
                underOverlay = true;
            }
            if (underOverlay) {
                // redrawn by LVGL below, overlay and all
            } else if (c == kClear) {
                lv_obj_invalidate_area(obj_, &run);
            } else {
                s_directFill(run.x1, run.y1, run.x2 - run.x1 + 1, scale_, pal565_[c]);
            }
            x = e + 1;
        }
        std::memcpy(was, now, static_cast<size_t>(w_));
    }
    for (size_t i = 0; i < overCount; ++i) {
        if (touched[i]) lv_obj_invalidate_area(obj_, &dirty[i]);
    }
}

PixelView::DirectFill PixelView::s_directFill = nullptr;

}  // namespace screen
