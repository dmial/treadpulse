#include "celebration.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "game_scene.h"
#include "garden_scene.h"

LV_FONT_DECLARE(geo_16)
LV_FONT_DECLARE(geo_18)
LV_FONT_DECLARE(geo_40)

namespace screen {

namespace {

constexpr uint32_t kFrameMs = 16;
// The picture dissolves in over the page, and out through black.
constexpr float kInS = 0.3f, kOutS = 0.35f;

// The order in which the picture's blocks (8x8 screen pixels) dissolve:
// scattered, the same every time.
float blockOrder(int32_t bx, int32_t by) {
    uint32_t h = static_cast<uint32_t>(bx) * 73856093u ^ static_cast<uint32_t>(by) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffff) / 65536.0f;
}

float ease(float t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

// A label whose text stands on `baseline`, centred on x.
lv_obj_t* makeText(const lv_font_t* font, uint32_t color, int32_t centerX, int32_t baseline, int32_t width) {
    lv_obj_t* l = lv_label_create(lv_layer_top());
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_width(l, width);
    lv_obj_set_pos(l, centerX - width / 2, baseline - (font->line_height - font->base_line));
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return l;
}

void setVisible(lv_obj_t* o, bool on) {
    if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) {
        if (on) {
            lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

std::string inARow(int days) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d day%s in a row", days, days == 1 ? "" : "s");
    return buf;
}

}  // namespace

void Celebration::build() {
    view_.create(lv_layer_top());
    lv_obj_add_event_cb(view_.obj(), onTap, LV_EVENT_CLICKED, this);
}

// The garden's text, over the picture (created after it, so drawn on top).
// Only while a picture is on: internal memory is short.
void Celebration::makeTexts() {
    title_ = makeText(&geo_40, 0xecfdf5, PixelView::kScreenW / 2, 104, 760);
    subtitle_ = makeText(&geo_18, 0xa7f3d0, PixelView::kScreenW / 2, 142, 760);
    for (size_t i = 0; i < weekdays_.size(); ++i) {
        weekdays_[i] = makeText(&geo_16, 0xa8a29e, static_cast<int32_t>(garden::placeX(static_cast<int>(i))), 412, 40);
    }
    todayLabel_ = makeText(&geo_16, 0xfde68a, static_cast<int32_t>(garden::placeX(garden::kPlaces - 1)), 436, 60);
    lv_label_set_text(todayLabel_, "today");
}

void Celebration::deleteTexts() {
    for (lv_obj_t** o : {&title_, &subtitle_, &todayLabel_}) {
        if (*o) lv_obj_delete(*o);
        *o = nullptr;
    }
    for (lv_obj_t*& o : weekdays_) {
        if (o) lv_obj_delete(o);
        o = nullptr;
    }
}

void Celebration::show(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds) {
    hide();
    if (!start(theme, moment, facts, seconds)) return;
    frames_ = lv_timer_create(onFrame, kFrameMs, this);
    drawFrame(0);
}

void Celebration::showFrame(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds,
                            float t) {
    hide();
    if (start(theme, moment, facts, seconds)) drawFrame(t);
}

void Celebration::hide() { end(); }

bool Celebration::start(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds) {
    const bool game = theme == celebrate::Theme::Game;
    if (!view_.open(game ? 4 : garden::kScale)) return false;
    theme_ = theme;
    moment_ = moment;
    facts_ = facts;
    seconds_ = seconds;
    startMs_ = lastFrameMs_ = lv_tick_get();
    frameStats_ = {};
    coveredPage_ = nullptr;
    if (game) {
        game::setPalette(view_);
    } else {
        garden::setPalette(view_, moment);
        makeTexts();
        const bool dayStart = moment == celebrate::Moment::DayStart;
        lv_label_set_text(title_, dayStart ? "Good morning" : "Goal reached");
        lv_obj_set_style_text_color(title_, lv_color_hex(dayStart ? 0xecfdf5 : 0xfffbeb), 0);
        lv_obj_set_style_text_color(subtitle_, lv_color_hex(dayStart ? 0xa7f3d0 : 0xfde68a), 0);
        std::string line = dayStart ? "plant today's flower" : "today blooms";
        const int run = dayStart ? facts.streak : facts.streak + 1;
        if (run > 1 || (dayStart && run == 1)) line += " · " + inARow(run);
        lv_label_set_text(subtitle_, line.c_str());
        static constexpr const char* kDays[] = {"M", "T", "W", "T", "F", "S", "S"};
        for (size_t i = 0; i < weekdays_.size(); ++i) {
            const uint8_t wd = i + 1 < weekdays_.size() ? facts.past[i].weekday : facts.todayWeekday;
            lv_label_set_text(weekdays_[i], kDays[wd % 7]);
            lv_obj_set_style_text_color(weekdays_[i], lv_color_hex(i + 1 < weekdays_.size() ? 0xa8a29e : 0xfde68a),
                                        0);
        }
        textOpa_ = LV_OPA_TRANSP;
        lv_obj_set_style_text_opa(title_, textOpa_, 0);
        lv_obj_set_style_text_opa(subtitle_, textOpa_, 0);
        std::vector<lv_obj_t*> overlays{title_, subtitle_, todayLabel_};
        overlays.insert(overlays.end(), weekdays_.begin(), weekdays_.end());
        view_.setOverlays(std::move(overlays));
    }
    blank_ = lv_obj_create(nullptr);
    lv_obj_remove_flag(blank_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(blank_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(blank_, LV_OPA_COVER, 0);
    if (onCover_) onCover_(true);
    return true;
}

void Celebration::drawFrame(float t) {
    if (theme_ == celebrate::Theme::Game) {
        const game::Facts f{facts_.day, facts_.todaySeconds / 60, facts_.todaySteps};
        if (moment_ == celebrate::Moment::DayStart) {
            game::drawDayStart(view_, t, f);
        } else {
            game::drawGoal(view_, t, f);
        }
    } else {
        garden::Facts f;
        for (int i = 0; i < garden::kPastDays; ++i) {
            const PastDay& d = facts_.past[i];
            f.past[i] = {d.minutes, d.onGoal, d.tracked};
        }
        f.todayMinutes = static_cast<uint16_t>(facts_.todaySeconds / 60);
        if (moment_ == celebrate::Moment::DayStart) {
            garden::drawDayStart(view_, t, f);
        } else {
            garden::drawGoal(view_, t, f);
        }
    }
    // Dissolve in over the page, out through black, block by block.
    const float in = t / kInS, out = (t - (seconds_ - kOutS)) / kOutS;
    if (in < 1 || out > 0) {
        const int32_t block = 8 / view_.scale();
        const uint8_t black = theme_ == celebrate::Theme::Game ? game::black() : garden::black();
        for (int32_t y = 0; y < view_.height(); ++y) {
            for (int32_t x = 0; x < view_.width(); ++x) {
                const float order = blockOrder(x / block, y / block);
                if (order >= in) {
                    view_.set(x, y, PixelView::kClear);  // the page still shows here
                } else if (order < out) {
                    view_.set(x, y, black);
                }
            }
        }
    }
    showText(t);
    view_.commit();
    // Once the picture covers it all, an empty screen stands in for the page.
    if (in >= 1 && !coveredPage_) {
        coveredPage_ = lv_screen_active();
        if (coveredPage_ != blank_) lv_screen_load(blank_);
    }
}

// The garden's text, while the picture is whole: the weekdays at once, the
// title fading in a moment later.
void Celebration::showText(float t) {
    if (theme_ != celebrate::Theme::Garden) return;
    const bool whole = t >= kInS && t < seconds_ - kOutS;
    for (lv_obj_t* l : weekdays_) setVisible(l, whole);
    setVisible(todayLabel_, whole);
    const bool dayStart = moment_ == celebrate::Moment::DayStart;
    const float shown = dayStart ? ease((t - 1.0f) / 0.6f) : ease((t - 3.0f) / 0.5f);
    // In steps of 1/8, so a fade redraws the text eight times, not every frame.
    const auto opa = static_cast<lv_opa_t>(static_cast<int>(shown * 8) * 255 / 8);
    setVisible(title_, whole && opa > 0);
    setVisible(subtitle_, whole && opa > 0);
    if (opa != textOpa_) {
        textOpa_ = opa;
        lv_obj_set_style_text_opa(title_, opa, 0);
        lv_obj_set_style_text_opa(subtitle_, opa, 0);
    }
}

void Celebration::end() {
    if (frames_) {
        lv_timer_delete(frames_);
        frames_ = nullptr;
    }
    if (!view_.isOpen()) return;
    frameStats_.ms = lv_tick_elaps(startMs_);
    if (coveredPage_ && coveredPage_ != blank_ && lv_screen_active() == blank_) lv_screen_load(coveredPage_);
    coveredPage_ = nullptr;
    // The page first, so it is up to date when LVGL redraws it in place of the picture.
    if (onCover_) onCover_(false);
    view_.close();
    deleteTexts();
    if (blank_ && lv_screen_active() != blank_) {
        lv_obj_delete(blank_);
        blank_ = nullptr;
    }
}

void Celebration::onFrame(lv_timer_t* timer) {
    auto* self = static_cast<Celebration*>(lv_timer_get_user_data(timer));
    const float t = static_cast<float>(lv_tick_elaps(self->startMs_)) / 1000.0f;
    Frames& f = self->frameStats_;
    f.slowestMs = std::max(f.slowestMs, lv_tick_elaps(self->lastFrameMs_));
    self->lastFrameMs_ = lv_tick_get();
    ++f.count;
    if (t >= self->seconds_) {
        self->end();
    } else {
        self->drawFrame(t);
    }
}

void Celebration::onTap(lv_event_t* e) {
    auto* self = static_cast<Celebration*>(lv_event_get_user_data(e));
    if (!self->view_.isOpen()) return;
    self->end();
    if (self->onSkip_) self->onSkip_();
}

}  // namespace screen
