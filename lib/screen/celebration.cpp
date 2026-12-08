#include "celebration.h"

#include <cstdio>
#include <string>

LV_FONT_DECLARE(geo_18)
LV_FONT_DECLARE(geo_26)

namespace screen {

namespace {

constexpr uint32_t kPanelBg = 0x11161c;
constexpr uint32_t kText = 0xf5f5f5;
constexpr uint32_t kGameColor = 0xfacc15;    // a coin's yellow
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

void Celebration::show(celebrate::Theme theme, celebrate::Moment moment, uint32_t goalSeconds, float seconds) {
    using celebrate::Moment;
    const bool game = theme == celebrate::Theme::Game;
    const bool start = moment == Moment::DayStart;
    const uint32_t color = game ? kGameColor : kGardenColor;
    const std::string walked = goalText(goalSeconds) + " walked today";
    lv_label_set_text(title_, game ? (start ? "LEVEL START" : "LEVEL COMPLETE") : (start ? "Good morning" : "In full bloom"));
    lv_label_set_text(detail_, start ? (game ? "a new level: walk on" : "a seed goes into the ground") : walked.c_str());
    lv_obj_set_style_text_color(title_, lv_color_hex(color), 0);
    lv_obj_set_style_border_color(panel_, lv_color_hex(color), 0);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_HIDDEN);

    if (timer_) lv_timer_delete(timer_);
    timer_ = lv_timer_create(onTimer, static_cast<uint32_t>(seconds * 1000), this);
    lv_timer_set_repeat_count(timer_, 1);  // deleted by LVGL after it runs
}

void Celebration::hide() {
    if (timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    if (panel_) lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

bool Celebration::showing() const { return panel_ && !lv_obj_has_flag(panel_, LV_OBJ_FLAG_HIDDEN); }

void Celebration::onTimer(lv_timer_t* t) {
    auto* self = static_cast<Celebration*>(lv_timer_get_user_data(t));
    self->timer_ = nullptr;  // LVGL deletes it after this call
    if (self->panel_) lv_obj_add_flag(self->panel_, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace screen
