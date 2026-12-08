#include "celebration.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

#include "game_scene.h"

LV_FONT_DECLARE(geo_18)
LV_FONT_DECLARE(geo_26)

namespace screen {

namespace {

constexpr uint32_t kFrameMs = 16;
// The picture dissolves in over the page, and out through black.
constexpr float kInS = 0.3f, kOutS = 0.35f;

// The order in which the picture's 2x2 blocks dissolve: scattered, the same
// every time.
float blockOrder(int32_t bx, int32_t by) {
    uint32_t h = static_cast<uint32_t>(bx) * 73856093u ^ static_cast<uint32_t>(by) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffff) / 65536.0f;
}

constexpr uint32_t kPanelBg = 0x11161c;
constexpr uint32_t kText = 0xf5f5f5;
constexpr uint32_t kGardenColor = 0x86efac;  // a young leaf's green
constexpr int32_t kPanelW = 600, kPanelH = 160, kRadius = 20, kBorder = 4;

lv_obj_t* makeText(lv_obj_t* parent, const lv_font_t* font, int32_t y) {
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(kText), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, kPanelW - 2 * kBorder - 40);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y);
    return l;
}

// "2 hours", "1 h 30 min", "45 min".
std::string goalText(uint32_t s) {
    const unsigned h = s / 3600, m = s / 60 % 60;
    char buf[32];
    if (m == 0 && h > 0) {
        snprintf(buf, sizeof(buf), "%u hour%s", h, h == 1 ? "" : "s");
    } else if (h > 0) {
        snprintf(buf, sizeof(buf), "%u h %u min", h, m);
    } else {
        snprintf(buf, sizeof(buf), "%u min", m);
    }
    return buf;
}

}  // namespace

void Celebration::build() {
    view_.create(lv_layer_top());
    lv_obj_add_event_cb(view_.obj(), onTap, LV_EVENT_CLICKED, this);

    panel_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(panel_);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_CLICKABLE);  // taps reach the page below
    lv_obj_set_size(panel_, kPanelW, kPanelH);
    lv_obj_align(panel_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(panel_, kRadius, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(panel_, lv_color_hex(kPanelBg), 0);
    lv_obj_set_style_border_width(panel_, kBorder, 0);
    title_ = makeText(panel_, &geo_26, -20);
    detail_ = makeText(panel_, &geo_18, 26);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

void Celebration::show(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds) {
    hide();
    if (theme == celebrate::Theme::Game && startPicture(moment, facts, seconds)) {
        frames_ = lv_timer_create(onFrame, kFrameMs, this);
        drawPicture(0);
        return;
    }
    showBanner(theme, moment, facts, seconds);
}

void Celebration::showFrame(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds,
                            float t) {
    hide();
    if (theme == celebrate::Theme::Game && startPicture(moment, facts, seconds)) {
        drawPicture(t);
        return;
    }
    showBanner(theme, moment, facts, seconds);
}

void Celebration::hide() {
    hideBanner();
    endPicture();
}

bool Celebration::showing() const {
    return view_.isOpen() || (panel_ && !lv_obj_has_flag(panel_, LV_OBJ_FLAG_HIDDEN));
}

// ---------------------------------------------------------------- the picture

bool Celebration::startPicture(celebrate::Moment moment, const Facts& facts, float seconds) {
    if (!view_.open()) return false;
    game::setPalette(view_);
    moment_ = moment;
    facts_ = facts;
    seconds_ = seconds;
    startMs_ = lastFrameMs_ = lv_tick_get();
    frameStats_ = {};
    if (onCover_) onCover_(true);
    return true;
}

void Celebration::drawPicture(float t) {
    const game::Facts f{facts_.day, facts_.todaySeconds / 60, facts_.todaySteps};
    if (moment_ == celebrate::Moment::DayStart) {
        game::drawDayStart(view_, t, f);
    } else {
        game::drawGoal(view_, t, f);
    }
    const float in = t / kInS, out = (t - (seconds_ - kOutS)) / kOutS;
    if (in < 1 || out > 0) {
        for (int32_t y = 0; y < PixelView::kH; ++y) {
            for (int32_t x = 0; x < PixelView::kW; ++x) {
                const float order = blockOrder(x / 2, y / 2);
                if (order >= in) {
                    view_.set(x, y, PixelView::kClear);  // the page still shows here
                } else if (order < out) {
                    view_.set(x, y, game::black());
                }
            }
        }
    }
    view_.commit();
}

void Celebration::endPicture() {
    if (frames_) {
        lv_timer_delete(frames_);
        frames_ = nullptr;
    }
    if (!view_.isOpen()) return;
    frameStats_.ms = lv_tick_elaps(startMs_);
    // The page first, so it is up to date when LVGL redraws it in place of the picture.
    if (onCover_) onCover_(false);
    view_.close();
}

void Celebration::onFrame(lv_timer_t* timer) {
    auto* self = static_cast<Celebration*>(lv_timer_get_user_data(timer));
    const float t = static_cast<float>(lv_tick_elaps(self->startMs_)) / 1000.0f;
    Frames& f = self->frameStats_;
    f.slowestMs = std::max(f.slowestMs, lv_tick_elaps(self->lastFrameMs_));
    self->lastFrameMs_ = lv_tick_get();
    ++f.count;
    if (t >= self->seconds_) {
        self->endPicture();
    } else {
        self->drawPicture(t);
    }
}

void Celebration::onTap(lv_event_t* e) {
    auto* self = static_cast<Celebration*>(lv_event_get_user_data(e));
    if (!self->view_.isOpen()) return;
    self->endPicture();
    if (self->onSkip_) self->onSkip_();
}

// ---------------------------------------------------------------- the banner

void Celebration::showBanner(celebrate::Theme theme, celebrate::Moment moment, const Facts& facts, float seconds) {
    const bool start = moment == celebrate::Moment::DayStart;
    const bool game = theme == celebrate::Theme::Game;  // only when the picture found no memory
    const std::string walked = goalText(facts.goalSeconds) + " walked today";
    lv_label_set_text(title_, game ? (start ? "LEVEL START" : "LEVEL COMPLETE")
                                   : (start ? "Good morning" : "In full bloom"));
    lv_label_set_text(detail_, start ? (game ? "a new level: walk on" : "a seed goes into the ground") : walked.c_str());
    lv_obj_set_style_text_color(title_, lv_color_hex(kGardenColor), 0);
    lv_obj_set_style_border_color(panel_, lv_color_hex(kGardenColor), 0);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    bannerTimer_ = lv_timer_create(onBannerTimer, static_cast<uint32_t>(seconds * 1000), this);
    lv_timer_set_repeat_count(bannerTimer_, 1);  // deleted by LVGL after it runs
}

void Celebration::hideBanner() {
    if (bannerTimer_) {
        lv_timer_delete(bannerTimer_);
        bannerTimer_ = nullptr;
    }
    if (panel_) lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

void Celebration::onBannerTimer(lv_timer_t* t) {
    auto* self = static_cast<Celebration*>(lv_timer_get_user_data(t));
    self->bannerTimer_ = nullptr;  // LVGL deletes it after this call
    if (self->panel_) lv_obj_add_flag(self->panel_, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace screen
