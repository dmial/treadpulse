#include "screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

extern "C" {
LV_FONT_DECLARE(geo_16)
LV_FONT_DECLARE(geo_18)
LV_FONT_DECLARE(geo_26)
LV_FONT_DECLARE(geo_36)
LV_FONT_DECLARE(geo_40)
LV_FONT_DECLARE(geo_44)
LV_FONT_DECLARE(geo_60)
LV_FONT_DECLARE(geo_80)
}

namespace screen {

namespace {

// ---------------------------------------------------------------- colors

constexpr uint32_t kBg = 0x0b0d10;
constexpr uint32_t kRingTrack = 0x1d232b;
constexpr uint32_t kMuted = 0x6b7280;     // captions
constexpr uint32_t kOff = 0x5b616b;       // a value without a live signal
constexpr uint32_t kOffDim = 0x41464d;    // a quieter gray: the weekdays on the statistics page
constexpr uint32_t kOffBand = 0x6b7280;   // zone bands without a pulse
constexpr uint32_t kWhite = 0xf5f5f5;
constexpr uint32_t kSpeed = 0x4ade80;
constexpr uint32_t kIncline = 0xa78bfa;
constexpr uint32_t kPending = 0xfdba74;
constexpr uint32_t kError = 0xef4444;
constexpr uint32_t kNow = 0xef4444;  // the "now" line on the day strip, as in calendars
constexpr uint32_t kLineLabel = 0x9ca3af;
constexpr uint32_t kDayTrack = 0x151a20;
constexpr uint32_t kDayPast = 0x232a33;
constexpr uint32_t kUntracked = 0x2a3038;  // days before the history began
// The remote's buttons: plain, pressed, doing nothing now; stop and resume.
constexpr uint32_t kKey = kRingTrack, kKeyPressed = 0x2c343f, kKeyOff = kDayTrack;
constexpr uint32_t kModeOn = kDayPast;  // the mode the belt runs in, framed in white
constexpr uint32_t kStopBg = 0xb91c1c, kStopBgPressed = 0xdc2626;
constexpr uint32_t kResumeBg = 0x15803d, kResumeBgPressed = 0x16a34a;
// The pulse under zone 1 (rest): measured, but not yet a training load. A darker
// zone 1, its own color; not gray, as gray means "no signal".
constexpr uint32_t kRest = 0x397a84;
constexpr uint32_t kStripeBg = 0x21494f;  // between the stripes: the rest's color at 60 %

// Pulse by zone, [0] the rest under zone 1. No gray here: gray means "no signal".
constexpr uint32_t kZoneColor[pulse::kZoneCount + 1] = {kRest,    0x67e8f9, 0x60a5fa,
                                                        0xfacc15, 0xfb923c, 0xef4444};
// Zone bands behind the pulse line are faint; the band of the zone the pulse is
// in now twice as strong, as its time beside the chart is bright.
constexpr lv_opa_t kBandOpa[pulse::kZoneCount + 1] = {0, 20, 36, 26, 31, 36};

// ---------------------------------------------------------------- layout

// Status line, top
constexpr int32_t kStatusBaseline = 26;
// The upload status, right-aligned: room for "to upload: 1 · upload failed,
// retry 18:15" without reaching the clock in the middle.
constexpr int32_t kStatusWidth = 360;

// The top row: the walk's timer, speed, incline and pulse share one baseline,
// each with its caption underneath.
constexpr int32_t kNumberBaseline = 92, kCaptionBaseline = 116;
constexpr int32_t kSpeedX = 320, kInclineX = 438, kPulseX = 594;

// Left column: the walk's timer (the one big number) and today's ring below it,
// on one left edge; the walk's zone times stand between the ring and the chart.
constexpr int32_t kLeftX = 32;   // left edge of the column
constexpr int32_t kLeftW = 272;  // the timer drops to the numbers' size past this
// Room inside for "of 120 min today" and "2h 31m", outside for the zone times.
constexpr int32_t kRingOuter = 92, kRingWidth = 12;
constexpr int32_t kRingX = kLeftX + kRingOuter;     // centre
constexpr int32_t kRingY = 251;                     // centre: the pulse chart's middle
// Each lap past the goal: a thin white arc inside the ring, the next one further in.
constexpr int32_t kLapWidth = 3, kLapGap = 4, kLapPitch = 5;
// A part of the ring this long or more gets at least this many degrees, so it
// shows next to its minutes.
constexpr uint32_t kVisiblePartS = 60;
constexpr int32_t kMinPartDegrees = 2;
// Each part's minutes outside the ring by the part's middle, this far from the
// ring; where two would collide the longer part keeps its number.
constexpr int32_t kPartMinutesGap = 4, kPartMinutesApart = 4;
// The centre's text keeps this far inside the innermost lap.
constexpr int32_t kCentreClear = 2;
constexpr float kPi = 3.14159265f;

// Outer radius of the arc of lap `i` past the goal (0: the second lap).
constexpr int32_t lapRadius(int i) { return kRingOuter - kRingWidth - kLapGap - i * kLapPitch; }

// A zone's color dimmed, on both pages: "not the zone the pulse is in now" on
// the dashboard, "no minutes" on the statistics page. Gray stays "no signal".
// The numbers are dimmed less than the statistics' lines, so they stay readable.
constexpr lv_opa_t kDimLineOpa = LV_OPA_40;
constexpr int kDimTextPct = 60;

// Pulse chart of the walk
constexpr int32_t kChartX = 320, kChartTop = 136, kChartBottom = 366;
constexpr int32_t kChartPad = 6;  // room for round line caps at the edges
constexpr int32_t kPulseTop = 142, kPulseBottom = 360;
// The zone borders as dashes: the two thresholds to watch brighter than the rest.
constexpr lv_opa_t kThresholdOpa = LV_OPA_50, kBorderOpa = LV_OPA_20;
// The walk's time in each zone, left of the chart in the middle of the zone's
// band, right-aligned: with equal-width digits the colons line up.
constexpr int32_t kZoneTimesRight = kChartX - 10, kZoneTimeW = 100;
constexpr int32_t kZoneDigitH = 13;  // geo_18 digits: a time is centred on its band
// The chart spans the zones and nothing else: zone 1's lower border at the
// bottom, zone 5's upper border at the top, see Dashboard::pulseLo()/pulseHi().
// The pulse off the scale: dots along the chart's edge, this far apart.
constexpr int32_t kDotR = 1, kDotPitch = 7;
// Just under the lowest the pulse line goes (kPulseBottom), so the minutes
// read as the chart's and not the day strip's.
constexpr int32_t kAxisBaseline = 377;
// The pulse level over the last minutes: a faint corridor, the average inside
// it, its number right of the chart and a caption beside the corridor.
constexpr lv_opa_t kLevelBandOpa = 34;
constexpr int32_t kLevelGap = 6;      // chart edge to the number
constexpr int32_t kLevelDigitH = 13;  // geo_18 digits: the number is centred on the average
constexpr int32_t kCaptionCap = 12;   // geo_16 letters above the baseline

// The level's number: right after the walk's end, past the dot there, but no
// further than just right of the chart.
int32_t levelNumberX(int endColumn) {
    return std::min(kChartX + endColumn + 6, kChartX + screen::kChartColumns + kLevelGap);
}

// Day strip, bottom: each walk's minutes over it and the hours under it, the
// same gap away (geo_16 digits stand kCaptionCap px tall on their baseline).
constexpr int32_t kDayX = 40, kDayW = 720, kDayBarY = 431, kDayBarH = 18;
constexpr int32_t kDayTextGap = 12;
constexpr int32_t kWalkMinutesBaseline = kDayBarY - 1 - kDayTextGap;
constexpr int32_t kHourBaseline = kDayBarY + kDayBarH - 1 + kDayTextGap + kCaptionCap;
constexpr int32_t kWalkMinutesGap = 6;  // least room between two walks' minutes

// Statistics page: the totals over the full days on top (the average day in
// minutes and steps, the days on goal and in a row, minutes in zones 1 to 5),
// then a bar per day, weeks set apart. Today is on the dashboard's ring; it
// joins the page tomorrow. The totals share the zones' caption and rows.
constexpr int32_t kAverageX = 24, kGoalX = 210;
constexpr int32_t kTotalsRow2Baseline = 136;
constexpr int32_t kUnitGap = 5;  // a number to its unit
constexpr int32_t kZonesX = 390, kZoneColW = 80, kZoneLineW = 62, kZoneLineH = 4;
constexpr int32_t kZoneUnitGap = 4;  // a zone's minutes to their "min"
constexpr int32_t kZoneColGap = 8;   // least room from a zone's "min" to the next zone
constexpr int32_t kZonesCaptionBaseline = 62, kZoneMinutesBaseline = 100, kZoneLineY = 108;
constexpr int32_t kZoneNameBaseline = 130;
constexpr int32_t kBarsTop = 168, kBarsBase = 404;  // the longest day reaches kBarsTop
// Fourteen bars and two gaps between the weeks leave room for the goal ("2h")
// on the right. Fourteen days hold two Mondays past the first day, unless the
// first day is a Monday: then the missing gap's width goes into the steps.
constexpr int32_t kSlotX = 30, kSlotW = 49, kWeekGap = 20, kBarW = 32;
constexpr int32_t kFullPageGaps = 2;
constexpr int32_t kBarMinutesGap = 8;  // a bar's top to its minutes' baseline
constexpr int32_t kDayNumberBaseline = kBarsBase + 26, kWeekdayBaseline = kBarsBase + 48;
constexpr int32_t kDividerTop = 150, kDividerBottom = kBarsBase + 52;
// Room over the longest day; the goal line keeps its place until a day goes higher.
constexpr uint32_t kBarsMinScaleS = 160 * 60, kBarsHeadroomS = 20 * 60;

// The remote drawer: over the ring, the zone times and the chart, between the
// top row (its numbers are what the buttons change) and the day strip. Two
// rows: the modes on the left, speed and incline up and down right under their
// numbers, pause and stop under the pulse.
constexpr int32_t kRemoteTop = 130, kRemoteBottom = 392;
constexpr int32_t kRemoteRow1 = 142, kRemoteRow2 = 258, kRemoteRowH = 104;
constexpr int32_t kModesX = 20, kModesW = 282;
constexpr int32_t kSpeedKeysX = kSpeedX - 2, kSpeedKeysW = 106;
constexpr int32_t kInclineKeysX = kInclineX, kInclineKeysW = 140;
constexpr int32_t kActionsX = kPulseX, kActionsW = kWidth - 20 - kPulseX;
constexpr int32_t kKeyRadius = 14;
// Every button has a frame, clear but on the mode the belt runs in, so its
// insides do not move when the frame shows.
constexpr int32_t kKeyBorder = 3;
constexpr int32_t kIconSize = 40, kIconGap = 12;  // an icon, and its gap to the text
// The open drawer underlines speed and incline, the numbers it changes.
constexpr int32_t kMarkY = 124, kMarkH = 4, kSpeedMarkW = 96, kInclineMarkW = 136;
// A tap on speed or incline (or their captions) opens and closes the drawer.
constexpr int32_t kNumbersTapTop = 36;
// The drawer closes by itself this long after the last tap on it.
constexpr uint32_t kRemoteHideMs = 6000;
// A mode is the one the belt runs in within these.
constexpr float kModeSpeedSlack = 0.05f, kModeInclineSlack = 0.5f;
// The remote's four modes in two columns of keys, in the modes' order. On
// them and on the start keys a mode's speed over its incline, this far apart
// (digit to digit).
constexpr int32_t kModeKeyGap = 14, kModeKeyW = (kModesW - kModeKeyGap) / 2;
constexpr int32_t kKeyFaceGap = 12;

// The start keys, while no walk goes on: two by two in the drawer's rows, from
// under the speed to the right edge. Behind them it is opaque from the chart's
// left edge on, so nothing of the chart shows.
constexpr int32_t kStartX = kChartX - 12, kStartKeysX = kSpeedKeysX, kStartGap = 14;
constexpr int32_t kStartKeyW = (kWidth - 20 - kStartKeysX - kStartGap) / 2;
// A start key's triangle, as tall as the speed and incline beside it, its
// corners rounded.
constexpr int32_t kStartPlayGap = 18, kPlayRound = 4;
constexpr uint32_t kPlayInk = 0xd1d5db;
// A start key tapped stays lit at least this long, until the start shows as
// on its way (the treadmill waking, or counting down), then until the belt moves.
constexpr uint32_t kStartTapLitMs = 2500;

// Where a moment of the day falls on the strip, clamped to its ends.
int32_t stripX(int sec, int startSec, int endSec) {
    sec = std::min(std::max(sec, startSec), endSec);
    return kDayX + static_cast<int32_t>(int64_t(sec - startSec) * kDayW / (endSec - startSec));
}

// ---------------------------------------------------------------- helpers

lv_color_t rgb(uint32_t c) { return lv_color_hex(c); }

// A color `kDimTextPct` % of the way from the background to `c`.
uint32_t dimmed(uint32_t c) {
    uint32_t out = 0;
    for (int shift : {16, 8, 0}) {
        const int from = (kBg >> shift) & 0xff, to = (c >> shift) & 0xff;
        out |= static_cast<uint32_t>(from + (to - from) * kDimTextPct / 100) << shift;
    }
    return out;
}

enum class Align { Left, Center, Right };

lv_obj_t* makeBox(lv_obj_t* parent) {
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t* makeScreen() {
    lv_obj_t* s = lv_obj_create(nullptr);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s, rgb(kBg), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    return s;
}

// Places a label so its text sits on `baseline`; `x` is its left edge, centre
// or right edge.
void place(lv_obj_t* label, Align align, int32_t x, int32_t baseline, int32_t width) {
    const lv_font_t* f = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    lv_obj_set_width(label, width);
    lv_obj_set_style_text_align(label,
                                align == Align::Left     ? LV_TEXT_ALIGN_LEFT
                                : align == Align::Center ? LV_TEXT_ALIGN_CENTER
                                                         : LV_TEXT_ALIGN_RIGHT,
                                0);
    const int32_t left = align == Align::Left ? x : align == Align::Center ? x - width / 2 : x - width;
    lv_obj_set_pos(label, left, baseline - (f->line_height - f->base_line));
}

lv_obj_t* makeLabel(lv_obj_t* parent, const lv_font_t* font, uint32_t color, Align align, int32_t x,
                    int32_t baseline, int32_t width, const char* text = "") {
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, rgb(color), 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    place(l, align, x, baseline, width);
    lv_label_set_text(l, text);
    return l;
}

// The blank left of a digit's ink in `font` (an "8", typical of the digits): a
// big number set this much left of an edge has its ink on that edge. One digit
// for all, so the number does not shift as its first digit changes.
int32_t digitInset(const lv_font_t* font) {
    lv_font_glyph_dsc_t g;
    return lv_font_get_glyph_dsc(font, &g, '8', 0) ? g.ofs_x : 0;
}

int32_t textWidth(const char* text, const lv_font_t* font) {
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

// Setters that leave an unchanged widget alone, so it is not redrawn.
void setText(lv_obj_t* l, const std::string& s) {
    if (std::strcmp(lv_label_get_text(l), s.c_str()) != 0) lv_label_set_text(l, s.c_str());
}

void setTextColor(lv_obj_t* l, uint32_t c) {
    if (!lv_color_eq(lv_obj_get_style_text_color(l, LV_PART_MAIN), rgb(c))) {
        lv_obj_set_style_text_color(l, rgb(c), 0);
    }
}

void setBg(lv_obj_t* o, uint32_t c, lv_opa_t opa) {
    if (!lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), rgb(c))) {
        lv_obj_set_style_bg_color(o, rgb(c), 0);
    }
    if (lv_obj_get_style_bg_opa(o, LV_PART_MAIN) != opa) lv_obj_set_style_bg_opa(o, opa, 0);
}

void setVisible(lv_obj_t* o, bool visible) {
    if (visible == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) {
        if (visible) {
            lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

std::string walkClock(uint32_t s) {
    char buf[16];
    if (s < 3600) {
        snprintf(buf, sizeof(buf), "%lu:%02lu", static_cast<unsigned long>(s / 60),
                 static_cast<unsigned long>(s % 60));
    } else {
        snprintf(buf, sizeof(buf), "%lu:%02lu:%02lu", static_cast<unsigned long>(s / 3600),
                 static_cast<unsigned long>(s / 60 % 60), static_cast<unsigned long>(s % 60));
    }
    return buf;
}

// Minutes and seconds even past an hour (3734 -> "62:14"): the zone times stay
// as wide as "19:58", so they keep clear of the ring and their colons line up.
std::string minutesSeconds(uint32_t s) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%lu:%02lu", static_cast<unsigned long>(s / 60),
             static_cast<unsigned long>(s % 60));
    return buf;
}

// 45 -> "45m", 83 -> "1h 23m", 125 -> "2h 05m"; a round hour may drop its
// minutes (120 -> "2h"). No colon: that is the walk's timer.
std::string hoursMinutes(uint32_t minutes, bool dropZeroMinutes = false) {
    const unsigned long h = minutes / 60, m = minutes % 60;
    char buf[24];
    if (h == 0) {
        snprintf(buf, sizeof(buf), "%lum", m);
    } else if (m == 0 && dropZeroMinutes) {
        snprintf(buf, sizeof(buf), "%luh", h);
    } else {
        snprintf(buf, sizeof(buf), "%luh %02lum", h, m);
    }
    return buf;
}

// 8715 -> "8,715 steps".
std::string steps(uint32_t n) {
    std::string digits = std::to_string(n);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(i, ",");
    return digits + (n == 1 ? " step" : " steps");
}

std::string oneDecimal(float v) {
    if (std::fabs(v) < 0.05f) v = 0.0f;  // no "-0.0"
    char buf[16];
    snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

// The chart draws only the pulse, so only the pulse decides a redraw.
bool samePulse(const std::vector<walk::Column>& a, const std::vector<walk::Column>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].hasData != b[i].hasData || a[i].bpm != b[i].bpm) return false;
    }
    return true;
}

// The day strip moves less than a pixel a minute and shows whole minutes, so it
// is compared by minutes.
bool sameStrip(const day::Today& a, const day::Today& b) {
    if (a.nowSec / 60 != b.nowSec / 60 || a.segments.size() != b.segments.size()) return false;
    for (size_t i = 0; i < a.segments.size(); ++i) {
        if (a.segments[i].startSec / 60 != b.segments[i].startSec / 60 ||
            a.segments[i].endSec / 60 != b.segments[i].endSec / 60 ||
            a.segments[i].walkSeconds / 60 != b.segments[i].walkSeconds / 60) {
            return false;
        }
    }
    return true;
}

lv_point_precise_t point(float x, float y) {
    lv_point_precise_t p;
    p.x = static_cast<lv_value_precise_t>(std::lround(x));
    p.y = static_cast<lv_value_precise_t>(std::lround(y));
    return p;
}

void drawRect(lv_layer_t* layer, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t color,
              lv_opa_t opa = LV_OPA_COVER, int32_t radius = 0) {
    if (x2 < x1 || y2 < y1) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = rgb(color);
    d.bg_opa = opa;
    d.radius = radius;
    lv_area_t a = {x1, y1, x2, y2};
    lv_draw_rect(layer, &d, &a);
}

void drawPolyline(lv_layer_t* layer, const std::vector<lv_point_precise_t>& pts, uint32_t color,
                  int32_t width) {
    if (pts.size() < 2) return;
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = rgb(color);
    d.width = width;
    d.opa = LV_OPA_COVER;
    d.round_start = 1;
    d.round_end = 1;
    d.points = const_cast<lv_point_precise_t*>(pts.data());  // LVGL copies them
    d.point_cnt = static_cast<int32_t>(pts.size());
    lv_draw_line(layer, &d);
}

// Walking without the strap: diagonal stripes in the rest's color, "pulse not
// measured, most likely under zone 1" (a walk meant to train has the strap
// on). One 6x6 tile, repeated over the area.
constexpr int kTile = 6;
uint16_t stripePixels[kTile * kTile];
lv_image_dsc_t stripeTile;

void makeStripeTile() {
    const uint16_t on = lv_color_to_u16(rgb(kRest)), off = lv_color_to_u16(rgb(kStripeBg));
    for (int y = 0; y < kTile; ++y) {
        for (int x = 0; x < kTile; ++x) stripePixels[y * kTile + x] = (x + y) % kTile < 2 ? on : off;
    }
    stripeTile.header.magic = LV_IMAGE_HEADER_MAGIC;
    stripeTile.header.cf = LV_COLOR_FORMAT_RGB565;
    stripeTile.header.w = kTile;
    stripeTile.header.h = kTile;
    stripeTile.header.stride = kTile * sizeof(uint16_t);
    stripeTile.data_size = sizeof(stripePixels);
    stripeTile.data = reinterpret_cast<const uint8_t*>(stripePixels);
}

void drawStripes(lv_layer_t* layer, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    if (x2 < x1 || y2 < y1) return;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = rgb(kStripeBg);
    d.bg_opa = LV_OPA_COVER;
    d.bg_image_src = &stripeTile;
    d.bg_image_opa = LV_OPA_COVER;
    d.bg_image_tiled = 1;
    lv_area_t a = {x1, y1, x2, y2};
    // LVGL draws the tiles whole, past the area's right and bottom edges, so the
    // layer's clip area is narrowed to the area for this one rectangle.
    const lv_area_t clip = layer->_clip_area;
    const lv_area_t inside = {std::max(clip.x1, a.x1), std::max(clip.y1, a.y1),
                              std::min(clip.x2, a.x2), std::min(clip.y2, a.y2)};
    if (inside.x2 < inside.x1 || inside.y2 < inside.y1) return;
    layer->_clip_area = inside;
    lv_draw_rect(layer, &d, &a);
    layer->_clip_area = clip;
}

// The same stripes over the ring's whole square, for its part without the
// strap: LVGL fills an arc from an image centred on the arc. ~66 KB, so from
// the heap (PSRAM on the board); without it the part is plain rest color.
lv_image_dsc_t stripeRing;
bool hasStripeRing = false;

void makeStripeRing() {
    constexpr int32_t size = 2 * kRingOuter;
    auto* px = static_cast<uint16_t*>(lv_malloc(size_t(size) * size * sizeof(uint16_t)));
    if (!px) return;
    const uint16_t on = lv_color_to_u16(rgb(kRest)), off = lv_color_to_u16(rgb(kStripeBg));
    for (int32_t y = 0; y < size; ++y) {
        for (int32_t x = 0; x < size; ++x) px[y * size + x] = (x + y) % kTile < 2 ? on : off;
    }
    stripeRing.header.magic = LV_IMAGE_HEADER_MAGIC;
    stripeRing.header.cf = LV_COLOR_FORMAT_RGB565;
    stripeRing.header.w = size;
    stripeRing.header.h = size;
    stripeRing.header.stride = size * sizeof(uint16_t);
    stripeRing.data_size = size * size * sizeof(uint16_t);
    stripeRing.data = reinterpret_cast<const uint8_t*>(px);
    hasStripeRing = true;
}

// How far a digit's ink ("8") reaches above the baseline in `font`.
int32_t digitHeight(const lv_font_t* font) {
    lv_font_glyph_dsc_t g;
    return lv_font_get_glyph_dsc(font, &g, '8', 0) ? g.box_h + g.ofs_y : font->line_height - font->base_line;
}

// An arc of the ring, `from` and `to` in degrees clockwise from the top, in
// pieces of at most half a turn (a whole turn would read as none).
void drawRingArc(lv_layer_t* layer, int32_t from, int32_t to, int32_t radius, int32_t width, uint32_t color,
                 const void* image = nullptr, bool rounded = false) {
    // A whole plain turn in one go: LVGL draws it as a circle, with no seam.
    const int32_t step = to - from >= 360 && !image ? 360 : 180;
    for (int32_t a = from; a < to; a += step) {
        lv_draw_arc_dsc_t d;
        lv_draw_arc_dsc_init(&d);
        d.center = {kRingX, kRingY};
        d.radius = static_cast<uint16_t>(radius);
        d.width = width;
        d.color = rgb(color);
        d.img_src = image;
        d.opa = LV_OPA_COVER;
        d.rounded = rounded;
        d.start_angle = 270 + a;  // LVGL counts from 3 o'clock
        d.end_angle = 270 + std::min(to, a + step);
        lv_draw_arc(layer, &d);
    }
}

// "11,240" for 11240.
std::string groupThousands(uint32_t n) {
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

// Whole minutes a day over `days`, rounded: a minute or two in a hard zone
// says enough, tenths would add nothing.
uint32_t minutesADay(uint32_t totalSeconds, int days) {
    if (days <= 0) return 0;
    return static_cast<uint32_t>(std::lround(totalSeconds / 60.0 / days));
}

// A zone's minutes inside its part of a day's bar, in the background's color,
// when they fit; a part too small for them is too small to matter.
void drawPartMinutes(lv_layer_t* layer, int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                     uint32_t minutes) {
    constexpr int32_t kPad = 2;
    if (minutes == 0 || y2 - y1 + 1 < kCaptionCap + 2 * kPad) return;
    const std::string text = std::to_string(minutes);
    const int32_t w = textWidth(text.c_str(), &geo_16);
    if (w > x2 - x1 + 1 - 2 * kPad) return;
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.font = &geo_16;
    d.color = rgb(kBg);
    d.text = text.c_str();
    d.text_local = 1;  // LVGL copies the text
    d.align = LV_TEXT_ALIGN_CENTER;
    // The digits' middle on the part's middle.
    const int32_t baseline = (y1 + y2 + 1) / 2 + kCaptionCap / 2;
    const int32_t top = baseline - (geo_16.line_height - geo_16.base_line);
    lv_area_t a = {x1, top, x2, top + geo_16.line_height - 1};
    lv_draw_label(layer, &d, &a);
}

// A day's bar from the bottom up: walking without the strap, then the pulse
// from the rest under zone 1 to zone 5. The ring's parts in the same order.
struct BarPart {
    uint32_t seconds;
    int zone;  // -1: without the strap, 0: the rest under zone 1, 1..5: zones
};

std::vector<BarPart> barParts(const stats::Day& d) {
    std::vector<BarPart> parts;
    parts.push_back({d.walkSeconds > d.pulseSeconds ? d.walkSeconds - d.pulseSeconds : 0, -1});
    for (int z = 0; z <= pulse::kZoneCount; ++z) parts.push_back({d.zoneSeconds[z], z});
    return parts;
}

uint32_t barSeconds(const stats::Day& d) {
    uint32_t total = 0;
    for (const BarPart& p : barParts(d)) total += p.seconds;
    return total;
}

}  // namespace

std::string walkCount(int n) {
    return std::to_string(n) + (n == 1 ? " walk" : " walks");
}

// ---------------------------------------------------------------- build

void Dashboard::build() {
    dash_ = makeScreen();
    buildStatus();
    buildRing();
    buildNumbers();
    buildChart();
    buildDay();
    buildStart();   // over the chart
    buildRemote();  // last: over everything on the dashboard

    buildStats();
    buildSettings();

    msg_ = makeScreen();
    msgTitle_ = makeLabel(msg_, &geo_26, kWhite, Align::Center, kWidth / 2, 232, 760);
    msgDetail_ = makeLabel(msg_, &geo_18, kMuted, Align::Center, kWidth / 2, 270, 760);

    // A sideways swipe anywhere goes to the next page or back.
    lv_obj_add_event_cb(dash_, onSwipe, LV_EVENT_GESTURE, this);
    lv_obj_add_event_cb(stats_, onSwipe, LV_EVENT_GESTURE, this);
    lv_obj_add_event_cb(settings_, onSwipe, LV_EVENT_GESTURE, this);

    lv_screen_load(dash_);
}

void Dashboard::buildStatus() {
    // Upload status on the right: the left corner stays clear above the timer.
    status_ = makeLabel(dash_, &geo_18, kMuted, Align::Right, kWidth - 20, kStatusBaseline, kStatusWidth);
    clock_ = makeLabel(dash_, &geo_18, kMuted, Align::Center, kWidth / 2, kStatusBaseline, 120);
}

void Dashboard::buildRing() {
    // The walk in progress: the one big number, on the top row's baseline, its
    // ink on the column's left edge, as the ring's.
    walkValue_ = makeLabel(dash_, &geo_80, kWhite, Align::Left, kLeftX - digitInset(&geo_80), kNumberBaseline,
                           kLeftW);
    walkCaption_ = makeLabel(dash_, &geo_16, kMuted, Align::Left, kLeftX, kCaptionBaseline, kLeftW, "walk");

    makeStripeRing();
    ring_ = makeBox(dash_);
    lv_obj_set_pos(ring_, kRingX - kRingOuter, kRingY - kRingOuter);
    lv_obj_set_size(ring_, 2 * kRingOuter, 2 * kRingOuter);
    lv_obj_add_event_cb(ring_, onDrawRing, LV_EVENT_DRAW_MAIN, this);
    for (lv_obj_t*& l : partLabels_) {
        l = makeLabel(dash_, &geo_18, kWhite, Align::Left, 0, 0, 40);
        setVisible(l, false);
    }

    // Fonts and places come with the centre's layout, in drawToday().
    todayValue_ = makeLabel(dash_, &geo_44, kWhite, Align::Center, kRingX, kRingY, 140);
    todayCaption_ = makeLabel(dash_, &geo_16, kMuted, Align::Center, kRingX, kRingY, 140);
    todaySteps_ = makeLabel(dash_, &geo_18, kLineLabel, Align::Center, kRingX, kRingY, 140);

    // Today in hours and minutes: digits as big as the minutes', the letters
    // small and gray, so they read as units. Laid out in drawToday().
    for (int i = 0; i < 4; ++i) {
        const bool unit = i % 2 == 1;
        todayParts_[i] = makeLabel(dash_, unit ? &geo_26 : &geo_44, kWhite, Align::Left, kRingX, kRingY, 10);
        setVisible(todayParts_[i], false);
    }

    // A tap anywhere on the ring switches minutes / hours and minutes. Over
    // everything else in the ring, which takes no taps itself.
    lv_obj_t* tap = lv_obj_create(dash_);
    lv_obj_remove_style_all(tap);
    lv_obj_remove_flag(tap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(tap, 2 * kRingOuter, 2 * kRingOuter);
    lv_obj_set_pos(tap, kRingX - kRingOuter, kRingY - kRingOuter);
    lv_obj_add_event_cb(tap, onRingTap, LV_EVENT_CLICKED, this);
}

void Dashboard::buildNumbers() {
    speed_ = makeLabel(dash_, &geo_60, kSpeed, Align::Left, kSpeedX, kNumberBaseline, 115);
    makeLabel(dash_, &geo_16, kMuted, Align::Left, kSpeedX + 2, kCaptionBaseline, 115, "km/h");
    incline_ = makeLabel(dash_, &geo_60, kIncline, Align::Left, kInclineX, kNumberBaseline, 150);
    makeLabel(dash_, &geo_16, kMuted, Align::Left, kInclineX + 2, kCaptionBaseline, 150, "% incline");
    pulse_ = makeLabel(dash_, &geo_60, kOff, Align::Left, kPulseX, kNumberBaseline, 200);
    pulseCaption_ = makeLabel(dash_, &geo_16, kMuted, Align::Left, kPulseX + 2, kCaptionBaseline,
                              kWidth - kPulseX - 4);
}

void Dashboard::buildChart() {
    chart_ = makeBox(dash_);
    lv_obj_set_pos(chart_, kChartX - kChartPad, kChartTop);
    lv_obj_set_size(chart_, kChartColumns + 2 * kChartPad, kChartBottom - kChartTop);
    lv_obj_add_event_cb(chart_, onDrawChart, LV_EVENT_DRAW_MAIN, this);

    // The borders between the zones as dashes, so the five zones read at a
    // glance, each labelled above its dash with its bpm. The two thresholds to
    // watch stand out, named: "138 · VT1"; a border that is no threshold has its
    // number only. Zone 1's lower border and zone 5's upper one are the chart's
    // edges: rest under zone 1 is of no use here, so the chart leaves it out.
    // The bottom edge still has its number, so the scale reads from where it
    // starts; it needs no dash, the band's edge is the line.
    auto addLine = [&](float bpm, const char* name, bool threshold, bool dashed = true) {
        std::string text = std::to_string(pulse::lastBpmUnder(bpm));
        if (name && *name) text += std::string(" · ") + name;
        const int32_t y = static_cast<int32_t>(pulseY(bpm));
        makeLabel(dash_, &geo_16, threshold ? kLineLabel : kMuted, Align::Left, kChartX + 6, y - 5,
                  kChartColumns - 12, text.c_str());
        if (dashed) {
            chartLines_.push_back({bpm, threshold});
            chartMarks_.push_back({kChartX, y - 1, kChartX + kChartColumns, y + 1});
        }
        chartMarks_.push_back({kChartX + 6, y - 5 - kCaptionCap - 1,
                               kChartX + 6 + textWidth(text.c_str(), &geo_16), y - 5 + 4});
    };
    auto isThreshold = [&](float bpm) {
        return std::fabs(bpm - s_.ceilingBpm) < 0.5f || std::fabs(bpm - s_.intervalBpm) < 0.5f;
    };
    addLine(s_.ceilingBpm, s_.ceilingName, true);
    addLine(s_.intervalBpm, s_.intervalName, true);
    for (int i = 1; i < pulse::kZoneCount; ++i) {
        if (!isThreshold(s_.zones[i])) addLine(s_.zones[i], "", false);
    }
    addLine(s_.zones[0], "", false, false);

    // The walk's time in each zone, beside the middle of the zone's band.
    for (int z = 1; z <= pulse::kZoneCount; ++z) {
        const float lo = s_.zones[z - 1], hi = s_.zones[z];
        const int32_t mid = static_cast<int32_t>(std::lround((pulseY(lo) + pulseY(hi)) / 2));
        zoneTimes_[z - 1] = makeLabel(dash_, &geo_18, kOff, Align::Right, kZoneTimesRight,
                                      mid + kZoneDigitH / 2, kZoneTimeW);
    }
    for (int i = 0; i < 6; ++i) {
        lv_obj_t* l = makeLabel(dash_, &geo_16, kMuted, Align::Left, kChartX, kAxisBaseline, 90);
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        axis_.push_back(l);
    }

    levelValue_ = makeLabel(dash_, &geo_18, kWhite, Align::Left, kChartX + kChartColumns + kLevelGap,
                            kChartTop, kWidth - kChartX - kChartColumns - kLevelGap);
    lv_obj_add_flag(levelValue_, LV_OBJ_FLAG_HIDDEN);
    const std::string caption = "last " + std::to_string(s_.levelWindowS / 60) + " min";
    levelCaption_ = makeLabel(dash_, &geo_16, kLineLabel, Align::Right, kChartX, kChartTop, 120,
                              caption.c_str());
    lv_obj_add_flag(levelCaption_, LV_OBJ_FLAG_HIDDEN);
}

void Dashboard::buildDay() {
    day_ = makeBox(dash_);
    lv_obj_set_pos(day_, kDayX, kDayBarY);
    lv_obj_set_size(day_, kDayW, kDayBarH);
    lv_obj_add_event_cb(day_, onDrawDay, LV_EVENT_DRAW_MAIN, this);

    const int start = s_.stripStartHour, end = s_.stripEndHour;
    const int span = end - start;
    const int step = span % 3 == 0 ? 3 : span % 2 == 0 ? 2 : 1;
    for (int h = start; h <= end; h += step) {
        const int32_t x = kDayX + (h - start) * kDayW / span;
        const Align a = h == start ? Align::Left : h == end ? Align::Right : Align::Center;
        makeLabel(dash_, &geo_16, kMuted, a, x, kHourBaseline, 50, std::to_string(h).c_str());
    }
}

void Dashboard::buildStats() {
    makeStripeTile();
    stats_ = makeScreen();
    // The status line as on the dashboard, with the days covered on the left.
    statsSince_ = makeLabel(stats_, &geo_18, kMuted, Align::Left, 20, kStatusBaseline, 300);
    statsClock_ = makeLabel(stats_, &geo_18, kMuted, Align::Center, kWidth / 2, kStatusBaseline, 120);
    statsStatus_ = makeLabel(stats_, &geo_18, kMuted, Align::Right, kWidth - 20, kStatusBaseline, kStatusWidth);
    statsWaiting_ = makeLabel(stats_, &geo_18, kMuted, Align::Center, kWidth / 2, 250, 600,
                              "Waiting for the clock…");

    statsBody_ = makeBox(stats_);
    lv_obj_remove_style_all(statsBody_);
    lv_obj_set_size(statsBody_, kWidth, kHeight);
    lv_obj_t* b = statsBody_;

    averagesCaption_ = makeLabel(b, &geo_16, kMuted, Align::Left, kAverageX, kZonesCaptionBaseline, 180,
                                 "a day on average");
    average_ = makeLabel(b, &geo_26, kWhite, Align::Left, kAverageX, kZoneMinutesBaseline, 120);
    averageUnit_ = makeLabel(b, &geo_16, kMuted, Align::Left, kAverageX, kZoneMinutesBaseline, 80, "min");
    steps_ = makeLabel(b, &geo_26, kWhite, Align::Left, kAverageX, kTotalsRow2Baseline, 120);
    stepsUnit_ = makeLabel(b, &geo_16, kMuted, Align::Left, kAverageX, kTotalsRow2Baseline, 80, "steps");
    goalCaption_ = makeLabel(b, &geo_16, kMuted, Align::Left, kGoalX, kZonesCaptionBaseline, 180,
                             "days on goal");
    goalDays_ = makeLabel(b, &geo_26, kWhite, Align::Left, kGoalX, kZoneMinutesBaseline, 80);
    goalOf_ = makeLabel(b, &geo_26, kMuted, Align::Left, kGoalX, kZoneMinutesBaseline, 80);
    streak_ = makeLabel(b, &geo_26, kWhite, Align::Left, kGoalX, kTotalsRow2Baseline, 80);
    streakUnit_ = makeLabel(b, &geo_16, kMuted, Align::Left, kGoalX, kTotalsRow2Baseline, 100, "in a row");
    zonesCaption_ = makeLabel(b, &geo_16, kMuted, Align::Left, kZonesX, kZonesCaptionBaseline, 320,
                              "time in pulse zones, a day on average");
    for (int i = 0; i < pulse::kZoneCount; ++i) {
        const int32_t x = kZonesX + i * kZoneColW;
        zoneMinutes_[i] = makeLabel(b, &geo_26, kOffDim, Align::Left, x, kZoneMinutesBaseline, kZoneColW);
        // "min" after the number, so it does not read as a pulse
        zoneUnits_[i] = makeLabel(b, &geo_16, kOffDim, Align::Left, x, kZoneMinutesBaseline, kZoneColW, "min");
        zoneLines_[i] = makeBox(b);
        lv_obj_set_pos(zoneLines_[i], x, kZoneLineY);
        lv_obj_set_size(zoneLines_[i], kZoneLineW, kZoneLineH);
        lv_obj_set_style_radius(zoneLines_[i], kZoneLineH / 2, 0);
        zoneNames_[i] = makeLabel(b, &geo_16, kOffDim, Align::Left, x, kZoneNameBaseline, kZoneColW,
                                  ("zone " + std::to_string(i + 1)).c_str());
    }
    noFullDay_ = makeLabel(b, &geo_16, kMuted, Align::Left, kAverageX, kZoneMinutesBaseline, 600,
                           "Averages start after the first full day");

    bars_ = makeBox(b);
    lv_obj_set_pos(bars_, 0, kDividerTop);
    lv_obj_set_size(bars_, kWidth, kHeight - kDividerTop);
    lv_obj_add_event_cb(bars_, onDrawStats, LV_EVENT_DRAW_MAIN, this);
    goalLabel_ = makeLabel(b, &geo_16, kLineLabel, Align::Left, 0, kBarsTop, 50);
    for (int i = 0; i < stats::kDays; ++i) {
        lv_obj_t* minutes = makeLabel(b, &geo_16, kWhite, Align::Center, 0, kBarsBase, kSlotW);
        lv_obj_set_style_bg_color(minutes, rgb(kBg), 0);
        lv_obj_set_style_bg_opa(minutes, LV_OPA_COVER, 0);
        barMinutes_.push_back(minutes);
        dayNumbers_.push_back(makeLabel(b, &geo_16, kMuted, Align::Center, 0, kDayNumberBaseline, kSlotW));
        weekdays_.push_back(makeLabel(b, &geo_16, kOffDim, Align::Center, 0, kWeekdayBaseline, kSlotW));
    }
}

// ---------------------------------------------------------------- update

void Dashboard::update(const Model& m) {
    // The belt starting brings the dashboard back from the other pages.
    if (m.beltMoving && !wasMoving_) page_ = Page::Main;
    wasMoving_ = m.beltMoving;
    if (covered_) return;
    loadPage();
    startShown_ = !m.walking;
    updateStatus(m);
    updateRing(m);
    updateNumbers(m);
    updateRemote(m);
    updateStart(m);
    updateChart(m);
    updateDay(m);
    updateStats(m);
    updateSettings(m);
}

void Dashboard::loadPage() {
    lv_obj_t* page = page_ == Page::Stats ? stats_ : page_ == Page::Settings ? settings_ : dash_;
    if (lv_screen_active() != page) lv_screen_load(page);
}

void Dashboard::showPage(Page p) {
    page_ = p;
    if (lv_screen_active() != msg_) loadPage();  // a message stays until the next update()
}

void Dashboard::onSwipe(lv_event_t* e) {
    auto* self = static_cast<Dashboard*>(lv_event_get_user_data(e));
    const lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
    if (dir == LV_DIR_BOTTOM) self->setRemoteOpen(false);
    if (dir != LV_DIR_LEFT && dir != LV_DIR_RIGHT) return;
    self->setRemoteOpen(false);
    // Left on to the next page, right back to the one before; round and round.
    const int step = dir == LV_DIR_LEFT ? 1 : kPageCount - 1;
    self->showPage(static_cast<Page>((static_cast<int>(self->page_) + step) % kPageCount));
}

void Dashboard::message(const char* title, const char* detail) {
    setText(msgTitle_, title);
    setText(msgDetail_, detail);
    if (lv_screen_active() != msg_) lv_screen_load(msg_);
}

void Dashboard::updateStatus(const Model& m) {
    std::string text;
    uint32_t color = kMuted;
    if (m.afterStopLeftS >= 0 && m.upload != Upload::StorageError) {
        // A finished walk is not complete yet, so not ready to upload either.
        text = "recording pulse · " + minutesSeconds(static_cast<uint32_t>(m.afterStopLeftS)) + " left";
        color = kPending;
    } else {
        switch (m.upload) {
            case Upload::Done:
                text = "all uploaded";
                break;
            case Upload::Pending:
                text = "to upload: " + std::to_string(m.pendingWalks);
                color = kPending;
                if (m.netProblem != NetProblem::None) {
                    text += m.netProblem == NetProblem::NoWifi ? " · no Wi-Fi" : " · upload failed";
                    if (!m.nextTry.empty()) text += ", retry " + m.nextTry;
                    color = kError;
                }
                break;
            case Upload::StorageError:
                text = "storage error";
                color = kError;
                break;
        }
    }
    // The same status line on both pages.
    for (lv_obj_t* l : {status_, statsStatus_}) {
        setText(l, text);
        setTextColor(l, color);
    }
    setText(clock_, m.clock);
    setText(statsClock_, m.clock);
}

void Dashboard::updateRing(const Model& m) {
    const bool up = m.treadmillUp;

    const std::string walkName = m.walking ? "this walk" : m.walkSeconds > 0 ? "last walk" : "walk";
    setText(walkCaption_,
            m.walkSeconds > 0 && m.walkSteps > 0 ? walkName + " · " + steps(m.walkSteps) : walkName);
    // A walk past an hour ("1:02:03") does not fit the big font: one size down.
    const std::string walk = walkClock(m.walkSeconds);
    const lv_font_t* walkFont = textWidth(walk.c_str(), &geo_80) <= kLeftW ? &geo_80 : &geo_60;
    if (lv_obj_get_style_text_font(walkValue_, LV_PART_MAIN) != walkFont) {
        lv_obj_set_style_text_font(walkValue_, walkFont, 0);
        place(walkValue_, Align::Left, kLeftX - digitInset(walkFont), kNumberBaseline, kLeftW);
    }
    setText(walkValue_, walk);
    setTextColor(walkValue_, up ? kWhite : kOff);

    TodayView v;
    v.totalS = m.today.totalSeconds;
    v.goalS = std::max<uint32_t>(m.goalSeconds, 1);
    v.steps = m.today.totalSteps;
    v.up = up;
    if (m.hasStats && !m.stats.days.empty()) {
        const std::vector<BarPart> parts = barParts(m.stats.days.back());
        for (size_t i = 0; i < parts.size() && i < v.partS.size(); ++i) v.partS[i] = parts[i].seconds;
    }
    today_ = v;
    hasToday_ = true;

    // The ring is redrawn only when what it draws changes, not each second.
    std::vector<RingPiece> pieces = ringPieces(v);
    const std::array<int32_t, kLapArcs> laps = lapDegrees(v);
    std::array<uint32_t, kRingTags> minutes;
    for (int i = 0; i < kRingParts; ++i) minutes[i] = v.partS[i] / 60;
    minutes[kToGo] = toGoMinutes(v);
    const bool redraw = pieces != pieces_ || laps != lapDegrees_ || up != ringUp_;
    if (redraw) {
        pieces_ = std::move(pieces);
        lapDegrees_ = laps;
        ringUp_ = up;
        lv_obj_invalidate(ring_);
    }
    if (redraw || minutes != partMinutes_) {
        partMinutes_ = minutes;
        updatePartMinutes();
    }
    drawToday();
}

// The ring's parts in degrees clockwise from the top. Before the goal the ring
// fills toward it; from the goal on it holds the whole day. Each part gets its
// share of that, a part of a minute or more at least kMinPartDegrees.
std::vector<Dashboard::RingPiece> Dashboard::ringPieces(const TodayView& t) {
    std::vector<RingPiece> out;
    const int32_t fill =
        t.totalS >= t.goalS ? 360 : static_cast<int32_t>(uint64_t(t.totalS) * 360 / t.goalS);
    if (fill <= 0) return out;
    uint64_t sum = 0;
    for (uint32_t s : t.partS) sum += s;
    if (sum == 0) {  // not split: no clock, so no history for today yet
        out.push_back({-1, 0, fill});
        return out;
    }

    // Whole degrees by the largest remainders, so the parts add up to the fill.
    std::array<int32_t, kRingParts> deg{};
    std::array<uint64_t, kRingParts> rest{};
    int32_t given = 0;
    for (int i = 0; i < kRingParts; ++i) {
        const uint64_t exact = uint64_t(t.partS[i]) * fill;
        deg[i] = static_cast<int32_t>(exact / sum);
        rest[i] = exact % sum;
        given += deg[i];
    }
    while (given < fill) {
        int best = 0;
        for (int i = 1; i < kRingParts; ++i) {
            if (rest[i] > rest[best]) best = i;
        }
        ++deg[best];
        rest[best] = 0;
        ++given;
    }
    // A short part still shows: its degrees come from the longest part.
    for (int i = 0; i < kRingParts; ++i) {
        if (t.partS[i] < kVisiblePartS || deg[i] >= kMinPartDegrees) continue;
        const int longest = static_cast<int>(std::max_element(deg.begin(), deg.end()) - deg.begin());
        const int32_t need = kMinPartDegrees - deg[i];
        if (deg[longest] - need < kMinPartDegrees) continue;
        deg[longest] -= need;
        deg[i] += need;
    }

    int32_t at = 0;
    for (int i = 0; i < kRingParts; ++i) {
        if (deg[i] <= 0) continue;
        out.push_back({i, at, at + deg[i]});
        at += deg[i];
    }
    return out;
}

// Each lap past the goal in degrees: the second lap first, a whole lap 360. The
// laps past the last arc leave them all whole; the caption says how far over.
std::array<int32_t, Dashboard::kLapArcs> Dashboard::lapDegrees(const TodayView& t) {
    std::array<int32_t, kLapArcs> out{};
    if (t.totalS <= t.goalS) return out;
    const uint64_t over = t.totalS - t.goalS;
    for (int i = 0; i < kLapArcs; ++i) {
        const uint64_t before = uint64_t(i) * t.goalS;
        if (over <= before) break;
        const uint64_t into = std::min<uint64_t>(over - before, t.goalS);
        // At least a degree once the lap has begun, so it shows.
        out[i] = std::max<int32_t>(1, static_cast<int32_t>(into * 360 / t.goalS));
    }
    return out;
}

int Dashboard::lapArcCount() const {
    int n = 0;
    for (int32_t d : lapDegrees_) n += d > 0;
    return n;
}

// Minutes still to walk to the goal, rounded up so they add up with the count
// in the centre (83 + 37 = 120); 0 from the goal on, when the ring has no gray.
uint32_t Dashboard::toGoMinutes(const TodayView& t) {
    return t.totalS >= t.goalS ? 0 : (t.goalS - t.totalS + 59) / 60;
}

// Each part's minutes outside the ring, at the middle of its part, in its
// color; walking without the strap in the color of its stripes. They stay in
// color without the treadmill: they are the day's record, not a live value. A
// single walked part has none: its minutes would only repeat the count in the
// centre. The gray remainder of the ring up to the goal gets its minutes the
// same way, in the captions' darker gray: minutes not walked yet, quieter than
// walked ones.
void Dashboard::updatePartMinutes() {
    struct Tag {
        int part;
        uint32_t seconds;
        std::string text;
        int32_t left, top, right, bottom;  // the digits' ink
    };
    std::vector<Tag> tags;
    // Out from the ring by the gap, whichever way the stretch's middle faces:
    // the label's nearest edge or corner keeps the same distance.
    auto addTag = [&tags](int part, uint32_t seconds, uint32_t minutes, int32_t from, int32_t to) {
        Tag t;
        t.part = part;
        t.seconds = seconds;
        t.text = std::to_string(minutes);
        const int32_t w = textWidth(t.text.c_str(), &geo_18);
        const float a = (from + to) / 2.0f * kPi / 180.0f;
        const float sx = std::sin(a), sy = -std::cos(a);
        const float r = kRingOuter + kPartMinutesGap + std::fabs(sx) * w / 2.0f + std::fabs(sy) * kZoneDigitH / 2.0f;
        const int32_t cx = static_cast<int32_t>(std::lround(kRingX + r * sx));
        const int32_t cy = static_cast<int32_t>(std::lround(kRingY + r * sy));
        t.left = std::max<int32_t>(2, cx - w / 2);
        t.right = t.left + w;
        t.top = cy - kZoneDigitH / 2;
        t.bottom = t.top + kZoneDigitH;
        tags.push_back(t);
    };
    int walkedParts = 0;
    for (const RingPiece& p : pieces_) walkedParts += p.part >= 0 && today_.partS[p.part] >= 60;
    for (const RingPiece& p : pieces_) {
        if (walkedParts >= 2 && p.part >= 0 && today_.partS[p.part] >= 60) {
            addTag(p.part, today_.partS[p.part], today_.partS[p.part] / 60, p.from, p.to);
        }
    }
    if (partMinutes_[kToGo] > 0) {
        const int32_t fill = pieces_.empty() ? 0 : pieces_.back().to;
        addTag(kToGo, today_.goalS - today_.totalS, partMinutes_[kToGo], fill, 360);
    }
    std::stable_sort(tags.begin(), tags.end(), [](const Tag& x, const Tag& y) { return x.seconds > y.seconds; });
    std::vector<const Tag*> shown;
    for (const Tag& t : tags) {
        bool clear = true;
        for (const Tag* o : shown) {
            if (t.left < o->right + kPartMinutesApart && o->left < t.right + kPartMinutesApart &&
                t.top < o->bottom + kPartMinutesApart && o->top < t.bottom + kPartMinutesApart) {
                clear = false;
            }
        }
        if (clear) shown.push_back(&t);
    }

    for (int i = 0; i < kRingTags; ++i) {
        const Tag* t = nullptr;
        for (const Tag* s : shown) {
            if (s->part == i) t = s;
        }
        setVisible(partLabels_[i], t != nullptr);
        if (!t) continue;
        setText(partLabels_[i], t->text);
        setTextColor(partLabels_[i], i == kToGo ? kMuted : i == 0 ? kRest : kZoneColor[i - 1]);
        place(partLabels_[i], Align::Left, t->left, t->bottom, t->right - t->left + 4);
    }
}

void Dashboard::setTodayInHours(bool on) {
    todayInHours_ = on;
    if (hasToday_) drawToday();
}

void Dashboard::onRingTap(lv_event_t* e) {
    // A swipe that started on the ring switches the page, not the ring.
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    auto* self = static_cast<Dashboard*>(lv_event_get_user_data(e));
    self->setTodayInHours(!self->todayInHours_);
    if (self->onTodayFormat_) self->onTodayFormat_(self->todayInHours_);
}

namespace {

// "1h 05m" as its four parts: hours, "h", minutes, "m"; under an hour "45m",
// the hours empty.
std::array<std::string, 4> hoursParts(uint32_t minutes) {
    const uint32_t h = minutes / 60, m = minutes % 60;
    char mins[8];
    snprintf(mins, sizeof(mins), h > 0 ? "%02lu" : "%lu", static_cast<unsigned long>(m));
    return {h > 0 ? std::to_string(h) : "", "h", mins, "m"};
}

constexpr int32_t kHoursUnitGap = 2;  // a number to its letter
constexpr int32_t kHoursPartGap = 8;  // "h" to the minutes

// The parts' widths and their whole width, digits and letters in their fonts.
int32_t hoursWidth(const std::array<std::string, 4>& text, const lv_font_t* digits, const lv_font_t* units,
                   int32_t w[4]) {
    for (int i = 0; i < 4; ++i) w[i] = textWidth(text[i].c_str(), i % 2 == 0 ? digits : units);
    const bool withHours = !text[0].empty();
    return (withHours ? w[0] + kHoursUnitGap + w[1] + kHoursPartGap : 0) + w[2] + kHoursUnitGap + w[3];
}

}  // namespace

// The ring's centre. The day counts in whole minutes, as the walks on the day
// strip do, or in hours and minutes: only the walk's timer has a colon. With
// laps inside the ring the text gets smaller, as much as it has to.
void Dashboard::drawToday() {
    // Without laps the centre is as it always was; with them, the first of
    // the rest that fits inside the innermost lap: the lines closer together,
    // then smaller, then "+31 min" without "over".
    static const CentreLayout kCentres[] = {
        {&geo_44, &geo_26, &geo_16, &geo_18, -6, 16, 40, false},
        {&geo_44, &geo_26, &geo_16, &geo_18, -8, 13, 36, false},
        {&geo_36, &geo_26, &geo_16, &geo_16, -6, 13, 33, false},
        {&geo_36, &geo_26, &geo_16, &geo_16, -7, 10, 27, true},
        {&geo_26, &geo_18, &geo_16, &geo_16, -5, 10, 26, true},
    };
    const TodayView& t = today_;
    const uint32_t minutes = t.totalS / 60;
    const uint32_t digitColor = t.up ? kWhite : kOff;
    setText(todaySteps_, steps(t.steps));
    setTextColor(todaySteps_, t.up ? kLineLabel : kOff);
    setText(todayValue_, std::to_string(minutes));

    const int laps = lapArcCount();
    const CentreLayout* c = &kCentres[0];
    if (laps > 0) {
        const int32_t radius = lapRadius(laps - 1) - kLapWidth - kCentreClear;
        c = &kCentres[std::size(kCentres) - 1];
        for (size_t i = 1; i < std::size(kCentres); ++i) {
            if (centreFits(kCentres[i], radius)) {
                c = &kCentres[i];
                break;
            }
        }
    }
    setText(todayCaption_, todayCaption(c->shortCaption));
    setTextColor(todayCaption_, t.totalS >= t.goalS && t.up ? kWhite : kMuted);
    if (c != centre_) {
        centre_ = c;
        lv_obj_set_style_text_font(todayValue_, c->digits, 0);
        lv_obj_set_style_text_font(todayCaption_, c->caption, 0);
        lv_obj_set_style_text_font(todaySteps_, c->steps, 0);
        for (int i = 0; i < 4; ++i) lv_obj_set_style_text_font(todayParts_[i], i % 2 == 0 ? c->digits : c->units, 0);
        place(todayValue_, Align::Center, kRingX, kRingY + c->valueBaseline, 140);
        place(todayCaption_, Align::Center, kRingX, kRingY + c->captionBaseline, 140);
        place(todaySteps_, Align::Center, kRingX, kRingY + c->stepsBaseline, 140);
        todayPartsText_.clear();  // laid out again in the new fonts
    }

    if (todayInHours_) {
        setVisible(todayValue_, false);
        placeTodayHours(minutes, *c, digitColor, t.up ? kLineLabel : kOff);
    } else {
        for (lv_obj_t* p : todayParts_) setVisible(p, false);
        setVisible(todayValue_, true);
        setTextColor(todayValue_, digitColor);
    }
}

// Under the count: the goal before it is met, then how far over it. `brief`
// drops "over" (the "+" says it) where room is short.
std::string Dashboard::todayCaption(bool brief) const {
    const TodayView& t = today_;
    if (t.totalS < t.goalS) {
        const uint32_t goalMin = t.goalS / 60;
        return "of " + (todayInHours_ ? hoursMinutes(goalMin, true) : std::to_string(goalMin) + " min") +
               " today";
    }
    const uint32_t overMin = (t.totalS - t.goalS) / 60;
    if (overMin == 0) return "goal reached";
    return "+" + (todayInHours_ ? hoursMinutes(overMin) : std::to_string(overMin) + " min") +
           (brief ? "" : " over");
}

// Whether the centre's three lines, in these sizes, keep within `radius` of
// the ring's centre at every corner.
bool Dashboard::centreFits(const CentreLayout& c, int32_t radius) const {
    // A line's ink: the digits' height above the baseline, the font's descent
    // under it where a letter or comma goes down.
    auto fits = [&](const std::string& text, const lv_font_t* font, int32_t width, int32_t baseline) {
        const bool descends = text.find_first_of("gjpqy,") != std::string::npos;
        const int32_t top = baseline - digitHeight(font), bottom = baseline + (descends ? font->base_line : 0);
        const float x = width / 2.0f;
        const float y = static_cast<float>(std::max(std::abs(top), std::abs(bottom)));
        return x * x + y * y <= float(radius) * float(radius);
    };
    const std::string value = lv_label_get_text(todayValue_);
    int32_t valueWidth;
    if (todayInHours_) {
        int32_t w[4];
        valueWidth = hoursWidth(hoursParts(today_.totalS / 60), c.digits, c.units, w);
    } else {
        valueWidth = textWidth(value.c_str(), c.digits);
    }
    const std::string caption = todayCaption(c.shortCaption);
    const std::string stepsText = lv_label_get_text(todaySteps_);
    return fits(value, c.digits, valueWidth, c.valueBaseline) &&
           fits(caption, c.caption, textWidth(caption.c_str(), c.caption), c.captionBaseline) &&
           fits(stepsText, c.steps, textWidth(stepsText.c_str(), c.steps), c.stepsBaseline);
}

// "1h 05m" (or "45m" under an hour) centred in the ring, digits and letters on
// one baseline. Laid out again only when the text or the sizes change.
void Dashboard::placeTodayHours(uint32_t minutes, const CentreLayout& c, uint32_t digitColor,
                                uint32_t unitColor) {
    const std::array<std::string, 4> text = hoursParts(minutes);
    const bool withHours = !text[0].empty();
    const std::string key = text[0] + " " + text[2];
    if (key != todayPartsText_) {
        todayPartsText_ = key;
        int32_t w[4];
        const int32_t total = hoursWidth(text, c.digits, c.units, w);
        int32_t x = kRingX - total / 2;
        for (int i = withHours ? 0 : 2; i < 4; ++i) {
            setText(todayParts_[i], text[i]);
            place(todayParts_[i], Align::Left, x, kRingY + c.valueBaseline, w[i] + 4);
            x += w[i] + (i % 2 == 0 ? kHoursUnitGap : kHoursPartGap);
        }
    }
    for (int i = 0; i < 4; ++i) {
        setVisible(todayParts_[i], withHours || i >= 2);
        setTextColor(todayParts_[i], i % 2 == 0 ? digitColor : unitColor);
    }
}

void Dashboard::updateNumbers(const Model& m) {
    const bool up = m.treadmillUp;
    setText(speed_, oneDecimal(m.speedKmh));
    setTextColor(speed_, up ? kSpeed : kOff);
    setText(incline_, oneDecimal(m.inclinePct));
    setTextColor(incline_, up ? kIncline : kOff);

    updateZoneTimes(m);
    if (!m.pulseUp || m.bpm <= 0) {
        setText(pulse_, "---");
        setTextColor(pulse_, kOff);
        setText(pulseCaption_, "bpm");
        return;
    }

    const int zone = pulse::zoneOf(s_.zones, static_cast<float>(m.bpm));
    setText(pulse_, std::to_string(m.bpm));
    setTextColor(pulse_, kZoneColor[zone]);

    const pulse::Hint h = pulse::hintFor(m.bpm, s_.ceilingBpm, s_.intervalBpm);
    // Which line is not spelled out: the pulse color and the chart show it.
    char caption[48];
    snprintf(caption, sizeof(caption), "bpm · %d %s threshold", h.distance,
             h.kind == pulse::Hint::Kind::AboveInterval ? "above" : "below");
    setText(pulseCaption_, caption);
}

// The zone the pulse is in now: 0 at rest (below zone 1), 1..5; -1 without a pulse.
int Dashboard::zoneNow(const Model& m) const {
    if (!m.pulseUp || m.bpm <= 0) return -1;
    return pulse::zoneOf(s_.zones, static_cast<float>(m.bpm));
}

// The walk's time in each zone beside its band on the chart; time at rest
// (under zone 1) is not shown, as the chart leaves rest out. Zone 1 always
// shows, as 0:00 until reached, so the gutter is never empty; zones 2..5 show
// once the walk has reached them. One look, one meaning: gray is "no signal",
// dim is "not the zone the pulse is in now" (all of them at rest). The times
// count with the treadmill and the strap both on, so they are gray without
// either, and gray once the walk is finished, as its chart is. Hidden with the
// chart while the start keys take its place.
void Dashboard::updateZoneTimes(const Model& m) {
    const bool counting = m.walking && m.pulseUp && m.bpm > 0 && m.treadmillUp;
    const int zone = zoneNow(m);
    for (int z = 1; z <= pulse::kZoneCount; ++z) {
        lv_obj_t* label = zoneTimes_[z - 1];
        setVisible(label, !startShown_ && (z == 1 || m.walkZoneSeconds[z] > 0 || (counting && z == zone)));
        setText(label, minutesSeconds(m.walkZoneSeconds[z]));
        setTextColor(label, !counting ? kOff : z == zone ? kZoneColor[z] : dimmed(kZoneColor[z]));
    }
}

// The chart's top: zone 5's upper border from the settings, rounded up to a
// whole bpm (180.8 -> 181).
float Dashboard::pulseHi() const {
    return std::max(std::ceil(s_.zones[pulse::kZoneCount]), pulseLo() + 1.0f);
}

// The chart's bottom: zone 1's lower border from the settings, not rounded,
// so a pulse on the chart is in a zone and one under it, at rest, runs as dots.
float Dashboard::pulseLo() const { return s_.zones[0]; }

float Dashboard::pulseY(float bpm) const {
    const float lo = pulseLo(), hi = pulseHi();
    bpm = std::min(std::max(bpm, lo), hi);
    return kPulseBottom - (bpm - lo) * (kPulseBottom - kPulseTop) / (hi - lo);
}

void Dashboard::updateChart(const Model& m) {
    const bool live = m.walking && m.pulseUp;
    const int zone = live ? zoneNow(m) : -1;
    if (chartBuilt_ && chartLive_ == live && chartSpanS_ == m.chartSpanS &&
        samePulse(chartColumns_, m.columns)) {
        if (chartZone_ != zone) {  // only the bright band moves
            chartZone_ = zone;
            lv_obj_invalidate(chart_);
        }
        return;
    }
    chartBuilt_ = true;
    chartColumns_ = m.columns;
    chartSpanS_ = m.chartSpanS;
    chartLive_ = live;
    chartZone_ = zone;
    pulseRuns_.clear();
    hasPulseEnd_ = false;

    const std::vector<walk::Column>& cols = m.columns;
    auto colorOf = [&](float bpm) { return live ? kZoneColor[pulse::zoneOf(s_.zones, bpm)] : kOff; };

    // The pulse smoothed over ~12 s, so beat-to-beat wobble does not turn the
    // line into a saw; gaps (no strap) stay gaps.
    const float secondsPerColumn = static_cast<float>(m.chartSpanS) / kChartColumns;
    const int radius = std::min(4, std::max(1, static_cast<int>(std::lround(12.0f / secondsPerColumn))));
    std::vector<float> bpm(cols.size(), 0.0f);
    for (int i = 0; i < static_cast<int>(cols.size()); ++i) {
        if (!cols[i].hasData || cols[i].bpm <= 0.0f) continue;
        float sum = 0.0f;
        int n = 0;
        for (int j = std::max(0, i - radius); j <= std::min<int>(cols.size() - 1, i + radius); ++j) {
            if (cols[j].hasData && cols[j].bpm > 0.0f) {
                sum += cols[j].bpm;
                ++n;
            }
        }
        bpm[i] = sum / n;
    }

    // A line per stretch of one zone, split exactly where it crosses a border.
    // Where the pulse is below or above the chart's scale it is not pinned to
    // the edge as if it were a flat line there: it turns into dots of the
    // line's own color along that edge ("there is a pulse, off the scale"),
    // split exactly where it leaves the scale. No pulse stays a gap.
    const float hi = pulseHi();
    const float lo = pulseLo();
    auto outside = [&](float b) { return b < lo || b > hi; };
    bool newLine = true;
    int prev = -1;
    for (int i = 0; i < static_cast<int>(cols.size()); ++i) {
        if (bpm[i] <= 0.0f) {
            prev = -1;
            newLine = true;
            continue;
        }
        if (prev >= 0) {
            const float x0 = static_cast<float>(kChartX + prev), x1 = static_cast<float>(kChartX + i);
            const float b0 = bpm[prev], b1 = bpm[i];
            std::vector<float> cuts;
            auto cutAt = [&](float border) {
                if ((border > b0 && border < b1) || (border < b0 && border > b1)) {
                    cuts.push_back((border - b0) / (b1 - b0));
                }
            };
            for (float border : s_.zones) cutAt(border);
            cutAt(lo);  // zone 1's border again: the duplicate is dropped below
            cutAt(hi);
            std::sort(cuts.begin(), cuts.end());
            cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
            cuts.push_back(1.0f);
            float t0 = 0.0f;
            for (float t1 : cuts) {
                const float bm = b0 + (b1 - b0) * (t0 + t1) / 2;
                const bool off = outside(bm);
                const uint32_t color = colorOf(bm);
                const lv_point_precise_t pa = point(x0 + (x1 - x0) * t0, pulseY(b0 + (b1 - b0) * t0));
                const lv_point_precise_t pb = point(x0 + (x1 - x0) * t1, pulseY(b0 + (b1 - b0) * t1));
                if (newLine || pulseRuns_.empty() || pulseRuns_.back().color != color ||
                    pulseRuns_.back().outside != off) {
                    pulseRuns_.push_back(Run{color, {pa}, off});
                    newLine = false;
                }
                pulseRuns_.back().points.push_back(pb);
                t0 = t1;
            }
        }
        prev = i;
        pulseEnd_ = point(static_cast<float>(kChartX + i), pulseY(bpm[i]));
        pulseEndColor_ = colorOf(bpm[i]);
        hasPulseEnd_ = true;
    }

    int end = 0;  // past the walk's last column
    for (int i = 0; i < static_cast<int>(cols.size()); ++i) {
        if (cols[i].hasData) end = i + 1;
    }
    updateLevel(bpm, end, secondsPerColumn, live);
    updateAxis(m.chartSpanS);
    lv_obj_invalidate(chart_);
}

// The level over the walk's last minutes, from the same smoothed pulse the line
// is drawn with. Only with the strap on, and once at least 40 % of that window
// had a pulse: not from the first few seconds. Not while its average is off the
// chart's scale either: pinned to the edge it would lie about where the pulse
// was, and its number by the line's end reads as the pulse now. It comes back
// once the average is on the scale; a corridor only partly off is cut by the edge.
void Dashboard::updateLevel(const std::vector<float>& bpm, int end, float secondsPerColumn,
                            bool pulseUp) {
    const float windowColumns = static_cast<float>(s_.levelWindowS) / secondsPerColumn;
    levelEnd_ = end;
    levelFirst_ = std::max(0, end - std::max(1, static_cast<int>(std::lround(windowColumns))));
    const size_t minCount = std::max<size_t>(1, static_cast<size_t>(std::ceil(0.4f * windowColumns)));
    level_ = pulseUp ? pulse::levelOf(bpm, levelFirst_, end, minCount) : pulse::Level{};
    if (level_.valid && (level_.mean < pulseLo() || level_.mean > pulseHi())) level_ = pulse::Level{};
    if (!level_.valid) {
        setVisible(levelValue_, false);
        setVisible(levelCaption_, false);
        return;
    }
    setText(levelValue_, std::to_string(std::lround(level_.mean)));
    const int32_t numberX = levelNumberX(end);
    place(levelValue_, Align::Left, numberX,
          static_cast<int32_t>(std::lround(pulseY(level_.mean))) + kLevelDigitH / 2, kWidth - numberX);
    setVisible(levelValue_, true);
    setVisible(levelCaption_, placeLevelCaption(bpm));
}

// "last 5 min" goes just left of where the corridor starts, under it or else
// over it: wherever neither the pulse line nor a line or its label is in the
// way. False: no room, the caption stays hidden.
bool Dashboard::placeLevelCaption(const std::vector<float>& bpm) {
    const int32_t w = textWidth(lv_label_get_text(levelCaption_), &geo_16);
    const int32_t right = kChartX + levelFirst_ - 8;
    const int32_t left = right - w;
    if (left < kChartX) return false;

    const int32_t below = static_cast<int32_t>(std::lround(pulseY(level_.low))) + 6 + kCaptionCap;
    const int32_t above = static_cast<int32_t>(std::lround(pulseY(level_.high))) - 6;
    for (int32_t baseline : {below, above}) {
        const lv_area_t box = {left - 2, baseline - kCaptionCap - 2, right + 2, baseline + 4};
        if (box.y1 < kChartTop || box.y2 > kChartBottom) continue;
        bool clear = true;
        for (const lv_area_t& a : chartMarks_) {
            if (a.x1 <= box.x2 && a.x2 >= box.x1 && a.y1 <= box.y2 && a.y2 >= box.y1) clear = false;
        }
        for (int32_t x = box.x1; clear && x <= box.x2; ++x) {
            const int i = x - kChartX;
            if (i < 0 || i >= static_cast<int>(bpm.size()) || bpm[i] <= 0.0f) continue;
            const float y = pulseY(bpm[i]);
            if (y + 3 >= box.y1 && y - 3 <= box.y2) clear = false;  // the line is 3 px thick
        }
        if (clear) {
            place(levelCaption_, Align::Right, right, baseline, w + 4);
            return true;
        }
    }
    return false;
}

void Dashboard::updateAxis(uint32_t spanS) {
    const float spanMin = std::max<uint32_t>(spanS, 60) / 60.0f;
    int step = 240;
    for (int s : {5, 10, 15, 20, 30, 60, 120, 240}) {
        if (spanMin / s <= 4.0f) {
            step = s;
            break;
        }
    }
    const int32_t right = kChartX + kChartColumns;
    size_t k = 0;
    for (int t = 0; t <= spanMin && k < axis_.size(); t += step, ++k) {
        const bool lastTick = t + step > spanMin;
        std::string text = std::to_string(t);
        if (lastTick) text += " min";
        lv_obj_t* l = axis_[k];
        setText(l, text);
        const int32_t x = kChartX + static_cast<int32_t>(std::lround(t / spanMin * kChartColumns));
        if (t == 0) {
            place(l, Align::Left, kChartX, kAxisBaseline, 90);
        } else {
            // Centred on its tick, but kept inside the chart.
            const int32_t w = textWidth(text.c_str(), &geo_16);
            const int32_t numberW = textWidth(std::to_string(t).c_str(), &geo_16);
            const int32_t leftEdge = std::min(x - numberW / 2, right - w);
            place(l, Align::Left, leftEdge, kAxisBaseline, 90);
        }
        setVisible(l, true);
    }
    for (; k < axis_.size(); ++k) setVisible(axis_[k], false);
}

void Dashboard::updateDay(const Model& m) {
    if (dayBuilt_ && dayTreadmillUp_ == m.treadmillUp && sameStrip(dayData_, m.today)) return;
    dayBuilt_ = true;
    dayData_ = m.today;
    dayTreadmillUp_ = m.treadmillUp;
    lv_obj_invalidate(day_);
    updateWalkMinutes();
}

// Each walk's minutes (belt moving) centred over it, kept inside the strip. A
// walk under a minute gets none; where two would collide the longer walk keeps
// its number.
void Dashboard::updateWalkMinutes() {
    struct Tag {
        uint32_t minutes;
        int32_t left, right;
        std::string text;
    };
    const int start = s_.stripStartHour * 3600, end = s_.stripEndHour * 3600;
    std::vector<Tag> tags;
    for (const day::StripSegment& seg : dayData_.segments) {
        if (seg.endSec <= start || seg.startSec >= end || seg.walkSeconds < 60) continue;
        const int32_t a = stripX(seg.startSec, start, end);
        const int32_t b = std::max(stripX(seg.endSec, start, end), a + 2);
        Tag t;
        t.minutes = seg.walkSeconds / 60;
        t.text = std::to_string(t.minutes);
        const int32_t w = textWidth(t.text.c_str(), &geo_16);
        t.left = std::min(std::max((a + b) / 2 - w / 2, kDayX), kDayX + kDayW - w);
        t.right = t.left + w;
        tags.push_back(t);
    }
    std::stable_sort(tags.begin(), tags.end(),
                     [](const Tag& x, const Tag& y) { return x.minutes > y.minutes; });
    std::vector<const Tag*> shown;
    for (const Tag& t : tags) {
        bool clear = true;
        for (const Tag* o : shown) {
            if (t.left < o->right + kWalkMinutesGap && o->left < t.right + kWalkMinutesGap) clear = false;
        }
        if (clear) shown.push_back(&t);
    }

    while (walkMinutes_.size() < shown.size()) {
        walkMinutes_.push_back(makeLabel(dash_, &geo_16, kWhite, Align::Left, kDayX, kWalkMinutesBaseline, 40));
    }
    for (size_t i = 0; i < walkMinutes_.size(); ++i) {
        lv_obj_t* l = walkMinutes_[i];
        if (i >= shown.size()) {
            setVisible(l, false);
            continue;
        }
        setText(l, shown[i]->text);
        place(l, Align::Left, shown[i]->left, kWalkMinutesBaseline, shown[i]->right - shown[i]->left + 4);
        setTextColor(l, dayTreadmillUp_ ? kWhite : kOff);
        setVisible(l, true);
    }
}

void Dashboard::updateStats(const Model& m) {
    setVisible(statsWaiting_, !m.hasStats);
    setVisible(statsBody_, m.hasStats);
    if (!m.hasStats) {
        setText(statsSince_, "");
        hasStatsData_ = false;
        return;
    }
    const uint32_t goal = std::max<uint32_t>(m.goalSeconds, 1);
    if (hasStatsData_ && m.stats == statsData_ && goal == statsGoalS_) return;
    statsData_ = m.stats;
    statsGoalS_ = goal;
    hasStatsData_ = true;
    layoutStats();
    lv_obj_invalidate(bars_);
}

// The days on the page: the window's but the last, today, which is on the ring.
int Dashboard::shownDays() const {
    return std::max(0, static_cast<int>(statsData_.days.size()) - 1);
}

// Left edge of day i's bar: a gap before each Monday sets the weeks apart. A
// full page ends at the same right edge whatever the weekday: with one gap
// instead of two (a Monday today) the steps get a little wider. A page of
// fewer days fills from the left with the usual steps.
int32_t Dashboard::slotX(int i) const {
    const int n = shownDays();
    int32_t gaps = 0, allGaps = 0;
    for (int j = 1; j < n; ++j) {
        if (statsData_.days[j].weekday != 0) continue;
        allGaps += kWeekGap;
        if (j <= i) gaps += kWeekGap;
    }
    const int32_t spread =
        n == stats::kDays ? std::max<int32_t>(0, kFullPageGaps * kWeekGap - allGaps) * i / (n - 1) : 0;
    return kSlotX + i * kSlotW + gaps + spread;
}

void Dashboard::layoutStats() {
    const stats::Window& w = statsData_;
    const int n = shownDays();
    // The days shown are the days the totals count.
    setText(statsSince_, w.firstKey ? "since " + stats::shortDate(w.firstKey)
                                    : "last " + std::to_string(n) + " days");

    // The totals count full days only; before the first one, a line instead.
    const bool totals = w.fullDays > 0;
    setVisible(noFullDay_, !totals);
    for (lv_obj_t* o : {averagesCaption_, average_, averageUnit_, steps_, stepsUnit_, goalCaption_, goalDays_,
                        goalOf_, streak_, streakUnit_, zonesCaption_}) {
        setVisible(o, totals);
    }
    for (int i = 0; i < pulse::kZoneCount; ++i) {
        for (lv_obj_t* o : {zoneMinutes_[i], zoneLines_[i], zoneNames_[i]}) setVisible(o, totals);
    }

    // A number with its unit after it: "101 min", "11,240 steps", "4 in a row".
    auto withUnit = [](lv_obj_t* number, lv_obj_t* unit, const std::string& text, int32_t x,
                       int32_t baseline) {
        setText(number, text);
        place(unit, Align::Left, x + textWidth(text.c_str(), &geo_26) + kUnitGap, baseline, 100);
    };
    withUnit(average_, averageUnit_, std::to_string(w.averageSeconds / 60), kAverageX, kZoneMinutesBaseline);
    withUnit(steps_, stepsUnit_, groupThousands(w.averageSteps), kAverageX, kTotalsRow2Baseline);
    // "6/14": the days on goal of the full days, as the averages count them.
    const std::string got = std::to_string(w.goalDays);
    setText(goalDays_, got);
    setText(goalOf_, "/" + std::to_string(w.fullDays));
    place(goalOf_, Align::Left, kGoalX + textWidth(got.c_str(), &geo_26) + 1, kZoneMinutesBaseline, 80);
    withUnit(streak_, streakUnit_, std::to_string(w.streakDays), kGoalX, kTotalsRow2Baseline);

    // Minutes a day in zones 1..5 on average, the whole training load (the rest
    // under zone 1 is not), over the same days as the average day, so they
    // compare with it; in their colors, a zone under half a minute a day dim (as
    // the zones the pulse is not in on the dashboard: gray means "no signal"
    // there). Past 99 a day the "min" after the number gives way.
    const int32_t unitW = textWidth("min", &geo_16);
    for (int i = 0; i < pulse::kZoneCount; ++i) {
        const int z = i + 1;
        const uint32_t minutes = minutesADay(w.zoneSeconds[z], w.fullDays);
        const bool any = minutes > 0;
        const std::string number = std::to_string(minutes);
        setText(zoneMinutes_[i], number);
        setTextColor(zoneMinutes_[i], any ? kZoneColor[z] : dimmed(kZoneColor[z]));
        const int32_t numberW = textWidth(number.c_str(), &geo_26);
        setVisible(zoneUnits_[i], totals && numberW + kZoneUnitGap + unitW <= kZoneColW - kZoneColGap);
        place(zoneUnits_[i], Align::Left, kZonesX + i * kZoneColW + numberW + kZoneUnitGap,
              kZoneMinutesBaseline, kZoneColW);
        setTextColor(zoneUnits_[i], kMuted);
        setBg(zoneLines_[i], kZoneColor[z], any ? LV_OPA_COVER : kDimLineOpa);
        setTextColor(zoneNames_[i], kLineLabel);
    }

    uint32_t longest = 0;
    for (int i = 0; i < n; ++i) longest = std::max(longest, barSeconds(w.days[i]));
    barsScaleS_ = std::max(kBarsMinScaleS, longest + kBarsHeadroomS);
    auto barTop = [&](uint32_t seconds) {
        return kBarsBase - static_cast<int32_t>(uint64_t(seconds) * (kBarsBase - kBarsTop) / barsScaleS_);
    };

    const int32_t right = slotX(n - 1) + kBarW;
    setText(goalLabel_, hoursMinutes(statsGoalS_ / 60, true));
    place(goalLabel_, Align::Left, right + 6, barTop(statsGoalS_) + 5, 50);

    static const char kWeekdays[] = "MTWTFSS";
    for (int i = 0; i < stats::kDays; ++i) {
        const bool used = i < n;
        setVisible(dayNumbers_[i], used);
        setVisible(weekdays_[i], used);
        setVisible(barMinutes_[i], used && w.days[i].tracked);
        if (!used) continue;
        const stats::Day& d = w.days[i];
        const int32_t cx = slotX(i) + kBarW / 2;
        setText(dayNumbers_[i], std::to_string(d.dayOfMonth));
        setTextColor(dayNumbers_[i], d.tracked ? kMuted : kUntracked);
        place(dayNumbers_[i], Align::Center, cx, kDayNumberBaseline, kSlotW);
        setText(weekdays_[i], std::string(1, kWeekdays[d.weekday]));
        setTextColor(weekdays_[i], d.tracked ? kOffDim : kUntracked);
        place(weekdays_[i], Align::Center, cx, kWeekdayBaseline, kSlotW);
        if (!d.tracked) continue;
        // A day without walking gets a dash, so it does not read as missing.
        const bool walked = d.walkSeconds > 0;
        const std::string minutes = walked ? std::to_string(d.walkSeconds / 60) : "\u2014";
        setText(barMinutes_[i], minutes);
        setTextColor(barMinutes_[i], walked ? kWhite : kMuted);
        // Just as wide as the number: its background breaks the goal line under it.
        place(barMinutes_[i], Align::Center, cx, barTop(barSeconds(d)) - kBarMinutesGap,
              textWidth(minutes.c_str(), &geo_16) + 8);
    }
}

// ---------------------------------------------------------------- remote

namespace {

// A mode's incline: "1", "11", "2.5".
std::string modeIncline(float pct) {
    if (std::fabs(pct - std::round(pct)) < 0.05f) return std::to_string(static_cast<int>(std::lround(pct)));
    return oneDecimal(pct);
}

// The colors of a button, see Dashboard::styleButton().
enum Look { kLookKey, kLookModeOn, kLookStop, kLookResume };

}  // namespace

void Dashboard::buildRemote() {
    // Speed and incline with their captions open and close the drawer.
    lv_obj_t* tap = lv_obj_create(dash_);
    lv_obj_remove_style_all(tap);
    lv_obj_remove_flag(tap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(tap, kSpeedX - 8, kNumbersTapTop);
    lv_obj_set_size(tap, kPulseX - kSpeedX, kRemoteTop - kNumbersTapTop);
    lv_obj_add_event_cb(tap, onNumbersTap, LV_EVENT_CLICKED, this);

    speedMark_ = makeBox(dash_);
    lv_obj_set_pos(speedMark_, kSpeedX + 2, kMarkY);
    lv_obj_set_size(speedMark_, kSpeedMarkW, kMarkH);
    lv_obj_set_style_radius(speedMark_, kMarkH / 2, 0);
    setBg(speedMark_, kSpeed, LV_OPA_COVER);
    inclineMark_ = makeBox(dash_);
    lv_obj_set_pos(inclineMark_, kInclineX + 2, kMarkY);
    lv_obj_set_size(inclineMark_, kInclineMarkW, kMarkH);
    lv_obj_set_style_radius(inclineMark_, kMarkH / 2, 0);
    setBg(inclineMark_, kIncline, LV_OPA_COVER);

    // Opaque, and it takes the taps between its buttons: nothing under it
    // (the ring) reacts while it is open.
    remote_ = lv_obj_create(dash_);
    lv_obj_remove_style_all(remote_);
    lv_obj_remove_flag(remote_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(remote_, 0, kRemoteTop);
    lv_obj_set_size(remote_, kWidth, kRemoteBottom - kRemoteTop);
    setBg(remote_, kBg, LV_OPA_COVER);
    // Any touch on it keeps it open, counted from the press: a finger held
    // on a key does not see it close.
    lv_obj_add_event_cb(remote_, onRemoteTouch, LV_EVENT_PRESSED, this);

    using Key = RemoteTap::Key;
    // Placed in the drawer, from its top.
    const int32_t row1 = kRemoteRow1 - kRemoteTop, row2 = kRemoteRow2 - kRemoteTop, h = kRemoteRowH;
    for (int i = 0; i < kMaxModes; ++i) {
        makeRemoteButton(buttons_[i], remote_, kModesX + (i % 2) * (kModeKeyW + kModeKeyGap), i < 2 ? row1 : row2,
                         kModeKeyW, h, RemoteTap{Key::Mode, i}, Icon::None, nullptr);
    }
    makeRemoteButton(buttons_[kSpeedUp], remote_, kSpeedKeysX, row1, kSpeedKeysW, h, RemoteTap{Key::SpeedUp},
                     Icon::Plus, nullptr);
    makeRemoteButton(buttons_[kSpeedDown], remote_, kSpeedKeysX, row2, kSpeedKeysW, h, RemoteTap{Key::SpeedDown},
                     Icon::Minus, nullptr);
    makeRemoteButton(buttons_[kInclineUp], remote_, kInclineKeysX, row1, kInclineKeysW, h,
                     RemoteTap{Key::InclineUp}, Icon::Plus, nullptr);
    makeRemoteButton(buttons_[kInclineDown], remote_, kInclineKeysX, row2, kInclineKeysW, h,
                     RemoteTap{Key::InclineDown}, Icon::Minus, nullptr);
    makeRemoteButton(buttons_[kPauseKey], remote_, kActionsX, row1, kActionsW, h, RemoteTap{Key::Pause},
                     Icon::Pause, "pause");
    makeRemoteButton(buttons_[kStopKey], remote_, kActionsX, row2, kActionsW, h, RemoteTap{Key::Stop}, Icon::Stop,
                     "stop");
    for (RemoteButton& b : buttons_) styleButton(b, false, kLookKey);

    remoteTimer_ = lv_timer_create(onRemoteTimer, kRemoteHideMs, this);
    lv_timer_pause(remoteTimer_);
    setRemoteOpen(false);
}

// The start keys: a mode's each, in the drawer's rows over the chart, hidden
// while a walk goes on.
void Dashboard::buildStart() {
    // Opaque over the chart and its labels, and it takes the taps between its keys.
    start_ = lv_obj_create(dash_);
    lv_obj_remove_style_all(start_);
    lv_obj_remove_flag(start_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(start_, kStartX, kRemoteTop);
    lv_obj_set_size(start_, kWidth - kStartX, kRemoteBottom - kRemoteTop);
    setBg(start_, kBg, LV_OPA_COVER);
    for (int i = 0; i < kMaxModes; ++i) {
        RemoteButton& b = startKeys_[i];
        b.startKey = true;
        makeRemoteButton(b, start_, kStartKeysX - kStartX + (i % 2) * (kStartKeyW + kStartGap),
                         (i < 2 ? kRemoteRow1 : kRemoteRow2) - kRemoteTop, kStartKeyW, kRemoteRowH,
                         RemoteTap{RemoteTap::Key::Mode, i}, Icon::Start, nullptr);
        styleButton(b, false, kLookKey);
    }
    setVisible(start_, false);
}

// A button at (x, y) in `parent`: an icon, an icon and its text, or a mode
// (speed over incline; a start key's with its triangle beside them).
void Dashboard::makeRemoteButton(RemoteButton& b, lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                                 RemoteTap tap, Icon icon, const char* text) {
    b.self = this;
    b.tap = tap;
    b.icon = icon;
    b.obj = lv_obj_create(parent);
    lv_obj_remove_style_all(b.obj);
    lv_obj_remove_flag(b.obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(b.obj, x, y);
    lv_obj_set_size(b.obj, w, h);
    lv_obj_set_style_radius(b.obj, kKeyRadius, 0);
    lv_obj_set_style_bg_opa(b.obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b.obj, kKeyBorder, 0);
    lv_obj_set_style_border_color(b.obj, rgb(kWhite), 0);
    lv_obj_set_style_border_opa(b.obj, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(b.obj, onRemoteButton, LV_EVENT_CLICKED, &b);
    lv_obj_add_event_cb(b.obj, onRemoteTouch, LV_EVENT_PRESSED, this);

    if (tap.key == RemoteTap::Key::Mode) {
        const bool start = icon == Icon::Start;
        if (start) {
            b.iconBox = makeBox(b.obj);
            lv_obj_add_event_cb(b.iconBox, onDrawIcon, LV_EVENT_DRAW_MAIN, &b);
        }
        makeModeFace(b.face, b.obj, &geo_40, kKeyFaceGap);
        setModeFace(b.face, modes_[tap.mode]);
        layoutModeKey(b);
        return;
    }
    b.iconBox = makeBox(b.obj);
    lv_obj_set_size(b.iconBox, kIconSize, kIconSize);
    lv_obj_add_event_cb(b.iconBox, onDrawIcon, LV_EVENT_DRAW_MAIN, &b);
    if (text) b.text = makeLabel(b.obj, &geo_26, kWhite, Align::Left, 0, 0, 10, text);
    layoutIconAndText(b);
}

// An icon alone in the middle, or an icon and its text centred together.
// Inside the frame: children are placed from its inner edge.
void Dashboard::layoutIconAndText(RemoteButton& b) {
    const int32_t innerW = lv_obj_get_style_width(b.obj, LV_PART_MAIN) - 2 * kKeyBorder;
    const int32_t innerH = lv_obj_get_style_height(b.obj, LV_PART_MAIN) - 2 * kKeyBorder;
    const int32_t tw = b.text ? textWidth(lv_label_get_text(b.text), &geo_26) : 0;
    const int32_t left = (innerW - (kIconSize + (b.text ? kIconGap + tw : 0))) / 2;
    lv_obj_set_pos(b.iconBox, left, (innerH - kIconSize) / 2);
    if (b.text) {
        place(b.text, Align::Left, left + kIconSize + kIconGap, (innerH + digitHeight(&geo_26)) / 2, tw + 4);
    }
}

void Dashboard::makeModeFace(ModeFace& f, lv_obj_t* parent, const lv_font_t* font, int32_t lineGap) {
    f.font = font;
    f.lineGap = lineGap;
    f.speed = makeLabel(parent, font, kSpeed, Align::Left, 0, 0, 10);
    f.speedUnit = makeLabel(parent, &geo_16, kLineLabel, Align::Left, 0, 0, 10, "km/h");
    f.incline = makeLabel(parent, font, kIncline, Align::Left, 0, 0, 10);
    f.inclineUnit = makeLabel(parent, &geo_16, kLineLabel, Align::Left, 0, 0, 10, "%");
}

// The wider of its two lines.
int32_t Dashboard::modeFaceWidth(const ModeFace& f) {
    auto line = [&](lv_obj_t* digits, lv_obj_t* unit) {
        return textWidth(lv_label_get_text(digits), f.font) + kUnitGap + textWidth(lv_label_get_text(unit), &geo_16);
    };
    return std::max(line(f.speed, f.speedUnit), line(f.incline, f.inclineUnit));
}

// The two lines from `left`, their digits' ink in the middle of `innerH`.
void Dashboard::placeModeFace(ModeFace& f, int32_t left, int32_t innerH) {
    const int32_t digitH = digitHeight(f.font);
    const int32_t first = (innerH - (2 * digitH + f.lineGap)) / 2 + digitH;
    auto line = [&](lv_obj_t* digits, lv_obj_t* unit, int32_t baseline) {
        const int32_t dw = textWidth(lv_label_get_text(digits), f.font);
        place(digits, Align::Left, left, baseline, dw + 4);
        place(unit, Align::Left, left + dw + kUnitGap, baseline, textWidth(lv_label_get_text(unit), &geo_16) + 4);
    };
    line(f.speed, f.speedUnit, first);
    line(f.incline, f.inclineUnit, first + f.lineGap + digitH);
}

void Dashboard::setModeFace(ModeFace& f, const WalkMode& m) {
    setText(f.speed, oneDecimal(m.speedKmh));
    setText(f.incline, modeIncline(m.inclinePct));
}

void Dashboard::colorModeFace(ModeFace& f, bool enabled) {
    setTextColor(f.speed, enabled ? kSpeed : kOff);
    setTextColor(f.incline, enabled ? kIncline : kOff);
    setTextColor(f.speedUnit, enabled ? kLineLabel : kOff);
    setTextColor(f.inclineUnit, enabled ? kLineLabel : kOff);
}

// A mode's key: speed and incline centred; on a start key the triangle and
// they are centred together, the triangle as tall as their two lines.
void Dashboard::layoutModeKey(RemoteButton& b) {
    const int32_t innerW = lv_obj_get_style_width(b.obj, LV_PART_MAIN) - 2 * kKeyBorder;
    const int32_t innerH = lv_obj_get_style_height(b.obj, LV_PART_MAIN) - 2 * kKeyBorder;
    const int32_t faceW = modeFaceWidth(b.face);
    if (!b.iconBox) {
        placeModeFace(b.face, (innerW - faceW) / 2, innerH);
        return;
    }
    const int32_t h = 2 * digitHeight(b.face.font) + b.face.lineGap, w = h * 3 / 5;
    const int32_t left = (innerW - (w + kStartPlayGap + faceW)) / 2;
    lv_obj_set_size(b.iconBox, w, h);
    lv_obj_set_pos(b.iconBox, left, (innerH - h) / 2);
    placeModeFace(b.face, left + w + kStartPlayGap, innerH);
}

void Dashboard::setModes(const Modes& modes) {
    modes_ = modes;
    showModes();
}

// Every key of a mode anew, after the modes changed.
void Dashboard::showModes() {
    if (!settings_) return;  // before build(): the keys are made with the modes
    for (int i = 0; i < kMaxModes; ++i) {
        for (RemoteButton* b : {&buttons_[i], &startKeys_[i]}) {
            setModeFace(b->face, modes_[i]);
            layoutModeKey(*b);
        }
        SettingsKey& k = modeKeys_[i];
        setModeFace(k.face, modes_[i]);
        const int32_t innerW = lv_obj_get_style_width(k.obj, LV_PART_MAIN) - 2 * kKeyBorder;
        const int32_t innerH = lv_obj_get_style_height(k.obj, LV_PART_MAIN) - 2 * kKeyBorder;
        placeModeFace(k.face, (innerW - modeFaceWidth(k.face)) / 2, innerH);
    }
    updateEditor();
}

// The colors for a button: plain, the mode the belt runs in, stop, resume; a
// button that does nothing now is dark with gray ink, whatever it is.
void Dashboard::styleButton(RemoteButton& b, bool enabled, int look) {
    const int key = enabled ? look : -2;
    b.enabled = enabled;
    if (key == b.look) return;
    b.look = key;

    uint32_t bg = kKeyOff, pressed = kKeyOff;
    if (enabled) {
        switch (look) {
            case kLookModeOn:
                bg = pressed = kModeOn;
                break;
            case kLookStop:
                bg = kStopBg, pressed = kStopBgPressed;
                break;
            case kLookResume:
                bg = kResumeBg, pressed = kResumeBgPressed;
                break;
            default:
                bg = kKey, pressed = kKeyPressed;
                break;
        }
    }
    lv_obj_set_style_bg_color(b.obj, rgb(bg), 0);
    lv_obj_set_style_bg_color(b.obj, rgb(pressed), LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(b.obj, enabled && look == kLookModeOn ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    b.ink = enabled ? kWhite : kOff;
    if (b.text) setTextColor(b.text, b.ink);
    if (b.face.speed) colorModeFace(b.face, enabled);
    if (b.iconBox) lv_obj_invalidate(b.iconBox);
}

void Dashboard::updateRemote(const Model& m) {
    const bool control = m.treadmillUp && m.canControl;
    const bool moving = control && m.speedKmh > 0.0f;
    const bool paused = control && m.paused && !moving;
    // Right after a pause or stop the treadmill ignores what it is sent.
    const bool ready = control && m.canStart;

    // Asleep, a start or a mode wakes the treadmill first. While it wakes, the
    // mode tapped is lit as the mode the belt runs in until the treadmill
    // takes commands; another mode replaces it.
    const bool asleep = !m.treadmillUp && m.canWake;
    wakeKeys_ = asleep || m.waking;

    for (int i = 0; i < kMaxModes; ++i) {
        const WalkMode& mode = modes_[i];
        const bool on = moving && std::fabs(m.speedKmh - mode.speedKmh) < kModeSpeedSlack &&
                        std::fabs(m.inclinePct - mode.inclinePct) < kModeInclineSlack;
        const bool waitedFor = m.waking && m.wakingMode == i;
        styleButton(buttons_[i], wakeKeys_ || (ready && (m.canSetSpeed || m.canSetIncline)),
                    on || waitedFor ? kLookModeOn : kLookKey);
    }
    styleButton(buttons_[kSpeedUp], ready && moving && m.canSetSpeed, kLookKey);
    styleButton(buttons_[kSpeedDown], ready && moving && m.canSetSpeed, kLookKey);
    styleButton(buttons_[kInclineUp], ready && moving && m.canSetIncline, kLookKey);
    styleButton(buttons_[kInclineDown], ready && moving && m.canSetIncline, kLookKey);

    // One key: start while the belt stands (or the treadmill sleeps), pause
    // while it moves, resume while paused. From a start, mode or resume until
    // the belt moves (the treadmill wakes, or counts down) it is dark and reads
    // "starting": the start is on its way, and stop calls it off.
    RemoteButton& p = buttons_[kPauseKey];
    using Key = RemoteTap::Key;
    const Key key = moving ? Key::Pause : paused ? Key::Resume : Key::Start;
    const bool startGoes = !moving && (m.waking || (control && m.starting));
    const char* text = startGoes            ? "starting"
                       : key == Key::Start  ? "start"
                       : key == Key::Resume ? "resume"
                                            : "pause";
    if (p.tap.key != key || std::strcmp(lv_label_get_text(p.text), text) != 0) {
        p.tap.key = key;
        p.icon = key == Key::Pause ? Icon::Pause : Icon::Play;
        setText(p.text, text);
        layoutIconAndText(p);
        lv_obj_invalidate(p.iconBox);
    }
    styleButton(p, !startGoes && (key == Key::Start ? wakeKeys_ || ready : ready),
                key == Key::Pause ? kLookKey : kLookResume);
    // Stop also calls off a start that waits for the treadmill to wake.
    styleButton(buttons_[kStopKey], paused || moving || (control && m.starting) || m.waking, kLookStop);

    // The drawer stays open while the treadmill wakes (see onRemoteTimer())
    // and closes once it takes commands, or the tap is dropped.
    if (waking_ && !m.waking) setRemoteOpen(false);
    waking_ = m.waking;

    setBg(speedMark_, m.treadmillUp ? kSpeed : kOff, LV_OPA_COVER);
    setBg(inclineMark_, m.treadmillUp ? kIncline : kOff, LV_OPA_COVER);
}

// The start keys while no walk goes on, enabled as the drawer's modes. The key
// tapped is lit as on its way until the belt moves (the walk starts and they
// go), or the start is dropped.
void Dashboard::updateStart(const Model& m) {
    setVisible(start_, startShown_);
    const bool control = m.treadmillUp && m.canControl;
    if (m.walking || (startTapped_ >= 0 && !m.waking && !(control && m.starting) &&
                      lv_tick_elaps(startTapMs_) > kStartTapLitMs)) {
        startTapped_ = -1;
    }
    if (!startShown_) return;
    const bool ready = control && m.canStart;
    const bool enabled = wakeKeys_ || (ready && (m.canSetSpeed || m.canSetIncline));
    for (int i = 0; i < kMaxModes; ++i) {
        const bool lit = m.waking ? m.wakingMode == i : startTapped_ == i;
        styleButton(startKeys_[i], enabled || lit, lit ? kLookModeOn : kLookKey);
    }
}

void Dashboard::setRemoteOpen(bool open) {
    remoteOpen_ = open;
    setVisible(remote_, open);
    setVisible(speedMark_, open);
    setVisible(inclineMark_, open);
    if (open) {
        lv_timer_reset(remoteTimer_);
        lv_timer_resume(remoteTimer_);
    } else {
        lv_timer_pause(remoteTimer_);
    }
}

void Dashboard::keepRemoteOpen() {
    if (remoteOpen_) lv_timer_reset(remoteTimer_);
}

void Dashboard::onNumbersTap(lv_event_t* e) {
    // A swipe that started on the numbers switches the page.
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    auto* self = static_cast<Dashboard*>(lv_event_get_user_data(e));
    self->setRemoteOpen(!self->remoteOpen_);
}

void Dashboard::onRemoteTouch(lv_event_t* e) {
    static_cast<Dashboard*>(lv_event_get_user_data(e))->keepRemoteOpen();
}

void Dashboard::onRemoteButton(lv_event_t* e) {
    // A command goes only on a tap: a swipe that started on a button sends nothing.
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    const auto* b = static_cast<const RemoteButton*>(lv_event_get_user_data(e));
    Dashboard* self = b->self;
    self->keepRemoteOpen();
    if (!b->enabled) return;
    const RemoteTap tap = b->tap;
    if (self->onRemote_) self->onRemote_(tap);
    if (b->startKey) {  // lit at once, not at the next update()
        self->startTapped_ = tap.mode;
        self->startTapMs_ = lv_tick_get();
        for (int i = 0; i < kMaxModes; ++i) {
            RemoteButton& k = self->startKeys_[i];
            self->styleButton(k, k.enabled || i == tap.mode, i == tap.mode ? kLookModeOn : kLookKey);
        }
    }
    // A mode, start, resume or stop is the last tap for now: the dashboard
    // comes back. Not after a start or mode that wakes the treadmill: the
    // drawer shows it waiting until the treadmill takes commands.
    using Key = RemoteTap::Key;
    const bool startKey = tap.key == Key::Mode || tap.key == Key::Start;
    if (startKey && self->wakeKeys_) return;
    if (startKey || tap.key == Key::Resume || tap.key == Key::Stop) self->setRemoteOpen(false);
}

void Dashboard::onRemoteTimer(lv_timer_t* t) {
    auto* self = static_cast<Dashboard*>(lv_timer_get_user_data(t));
    // Not while the treadmill wakes, even after loop() was held up for long
    // (a Bluetooth connect takes up to 6 s): update() closes it after that.
    if (self->waking_) return;
    self->setRemoteOpen(false);
}

void Dashboard::onDrawIcon(lv_event_t* e) {
    const auto* b = static_cast<const RemoteButton*>(lv_event_get_user_data(e));
    lv_area_t a;
    lv_obj_get_coords(b->iconBox, &a);
    const uint32_t c = b->icon == Icon::Start ? (b->enabled ? kPlayInk : kOff) : b->ink;
    drawIcon(lv_event_get_layer(e), b->icon, a, c);
}

// An icon in its box `a`: plus, minus, pause, play and stop in the middle at
// their own size; a start key's triangle fills the box.
void Dashboard::drawIcon(lv_layer_t* layer, Icon icon, const lv_area_t& a, uint32_t c) {
    const int32_t cx = (a.x1 + a.x2 + 1) / 2, cy = (a.y1 + a.y2 + 1) / 2;
    switch (icon) {
        case Icon::Plus:
            drawRect(layer, cx - 3, cy - 18, cx + 2, cy + 17, c, LV_OPA_COVER, 3);
            drawRect(layer, cx - 18, cy - 3, cx + 17, cy + 2, c, LV_OPA_COVER, 3);
            break;
        case Icon::Minus:
            drawRect(layer, cx - 18, cy - 3, cx + 17, cy + 2, c, LV_OPA_COVER, 3);
            break;
        case Icon::Pause:
            drawRect(layer, cx - 14, cy - 17, cx - 5, cy + 16, c, LV_OPA_COVER, 2);
            drawRect(layer, cx + 5, cy - 17, cx + 14, cy + 16, c, LV_OPA_COVER, 2);
            break;
        case Icon::Play: {
            lv_draw_triangle_dsc_t d;
            lv_draw_triangle_dsc_init(&d);
            d.color = rgb(c);
            d.opa = LV_OPA_COVER;
            d.p[0] = point(cx - 11, cy - 17);
            d.p[1] = point(cx - 11, cy + 17);
            d.p[2] = point(cx + 16, cy);
            lv_draw_triangle(layer, &d);
            break;
        }
        case Icon::Start: {
            // The corners rounded: a triangle `r` inside the box, its edges
            // traced 2r wide with round ends.
            const int32_t r = std::max<int32_t>(1, std::min<int32_t>(kPlayRound, (a.y2 - a.y1) / 8));
            const lv_point_precise_t p[3] = {point(a.x1 + r, a.y1 + r), point(a.x1 + r, a.y2 - r),
                                             point(a.x2 - r, (a.y1 + a.y2) / 2.0f)};
            lv_draw_triangle_dsc_t d;
            lv_draw_triangle_dsc_init(&d);
            d.color = rgb(c);
            d.opa = LV_OPA_COVER;
            for (int i = 0; i < 3; ++i) d.p[i] = p[i];
            lv_draw_triangle(layer, &d);
            for (int i = 0; i < 3; ++i) drawPolyline(layer, {p[i], p[(i + 1) % 3]}, c, 2 * r);
            break;
        }
        case Icon::Stop:
            drawRect(layer, cx - 15, cy - 15, cx + 14, cy + 14, c, LV_OPA_COVER, 4);
            break;
        case Icon::None:
            break;
    }
}

// ---------------------------------------------------------------- drawing

void Dashboard::onDrawRing(lv_event_t* e) {
    static_cast<const Dashboard*>(lv_event_get_user_data(e))->drawRing(lv_event_get_layer(e));
}

void Dashboard::onDrawChart(lv_event_t* e) {
    static_cast<const Dashboard*>(lv_event_get_user_data(e))->drawChart(lv_event_get_layer(e));
}

void Dashboard::onDrawDay(lv_event_t* e) {
    static_cast<const Dashboard*>(lv_event_get_user_data(e))->drawDay(lv_event_get_layer(e));
}

void Dashboard::onDrawStats(lv_event_t* e) {
    static_cast<const Dashboard*>(lv_event_get_user_data(e))->drawStats(lv_event_get_layer(e));
}

void Dashboard::drawStats(lv_layer_t* layer) const {
    const int n = shownDays();
    if (!hasStatsData_ || n == 0) return;
    const std::vector<stats::Day>& days = statsData_.days;
    const int32_t left = slotX(0), right = slotX(n - 1) + kBarW;
    auto heightOf = [&](uint32_t seconds) {
        return static_cast<int32_t>(uint64_t(seconds) * (kBarsBase - kBarsTop) / barsScaleS_);
    };

    // A thin line between the weeks, midway through the gap before Monday.
    for (int i = 1; i < n; ++i) {
        if (days[i].weekday != 0) continue;
        const int32_t x = (slotX(i - 1) + kBarW + slotX(i)) / 2;
        drawRect(layer, x, kDividerTop, x + 1, kDividerBottom, kRingTrack);
    }
    drawRect(layer, left, kBarsBase, right - 1, kBarsBase, kRingTrack);

    // The goal, dashed, behind the bars.
    lv_draw_line_dsc_t goal;
    lv_draw_line_dsc_init(&goal);
    goal.color = rgb(kLineLabel);
    goal.width = 2;
    goal.dash_width = 6;
    goal.dash_gap = 6;
    const int32_t goalY = kBarsBase - heightOf(statsGoalS_);
    goal.p1 = {left, goalY};
    goal.p2 = {right, goalY};
    lv_draw_line(layer, &goal);

    for (int i = 0; i < n; ++i) {
        if (!days[i].tracked) continue;
        const int32_t x1 = slotX(i), x2 = x1 + kBarW - 1;
        uint32_t below = 0;
        for (const BarPart& p : barParts(days[i])) {
            if (p.seconds == 0) continue;
            const int32_t bottom = kBarsBase - 1 - heightOf(below);
            below += p.seconds;
            const int32_t top = kBarsBase - heightOf(below);
            if (p.zone < 0) {
                drawStripes(layer, x1, top, x2, bottom);
            } else {
                drawRect(layer, x1, top, x2, bottom, kZoneColor[p.zone]);
                if (p.zone >= 1) drawPartMinutes(layer, x1, top, x2, bottom, p.seconds / 60);
            }
        }
    }
}

// Today's ring: the track, the parts in their colors (walking without the
// strap striped, as on the statistics page) and, inside, a thin white arc for
// each lap past the goal. The laps and a ring not split by pulse go gray
// without the treadmill; the parts keep their colors: they are the day's record.
void Dashboard::drawRing(lv_layer_t* layer) const {
    drawRingArc(layer, 0, 360, kRingOuter, kRingWidth, kRingTrack);
    const uint32_t live = ringUp_ ? kWhite : kOff;
    for (const RingPiece& p : pieces_) {
        if (p.part < 0) {
            drawRingArc(layer, p.from, p.to, kRingOuter, kRingWidth, live, nullptr, true);
        } else if (p.part == 0) {
            drawRingArc(layer, p.from, p.to, kRingOuter, kRingWidth, kRest, hasStripeRing ? &stripeRing : nullptr);
        } else {
            drawRingArc(layer, p.from, p.to, kRingOuter, kRingWidth, kZoneColor[p.part - 1]);
        }
    }
    for (int i = 0; i < kLapArcs; ++i) {
        if (lapDegrees_[i] > 0) drawRingArc(layer, 0, lapDegrees_[i], lapRadius(i), kLapWidth, live, nullptr, true);
    }
}

void Dashboard::drawChart(lv_layer_t* layer) const {
    const int32_t x1 = kChartX, x2 = kChartX + kChartColumns - 1;

    // Zone bands, the one the pulse is in now stronger
    for (int z = 1; z <= pulse::kZoneCount; ++z) {
        const float lo = s_.zones[z - 1], hi = std::min(s_.zones[z], pulseHi());
        const bool now = chartLive_ && z == chartZone_;
        drawRect(layer, x1, static_cast<int32_t>(std::lround(pulseY(hi))), x2,
                 static_cast<int32_t>(std::lround(pulseY(lo))) - 1,
                 chartLive_ ? kZoneColor[z] : kOffBand,
                 now ? static_cast<lv_opa_t>(std::min(255, 2 * kBandOpa[z])) : kBandOpa[z]);
    }

    // The zone borders, the thresholds brighter
    for (const ChartLine& line : chartLines_) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color = rgb(kWhite);
        d.opa = line.threshold ? kThresholdOpa : kBorderOpa;
        d.width = 1;
        d.dash_width = 4;
        d.dash_gap = 4;
        const int32_t y = static_cast<int32_t>(std::lround(pulseY(line.bpm)));
        d.p1 = {x1, y};
        d.p2 = {x2, y};
        lv_draw_line(layer, &d);
    }

    // The pulse level: its corridor up to the walk's end and its left edge
    // marked where it starts, just as high, under the line; the average over
    // it, reaching out to its number.
    const int32_t levelX = kChartX + levelFirst_;
    if (level_.valid) {
        const int32_t high = static_cast<int32_t>(std::lround(pulseY(level_.high)));
        const int32_t low = static_cast<int32_t>(std::lround(pulseY(level_.low)));
        drawRect(layer, levelX, high, kChartX + levelEnd_ - 1, low, kWhite, kLevelBandOpa);
        drawRect(layer, levelX, high, levelX, low, kWhite, LV_OPA_50);
    }

    // Pulse
    for (const Run& r : pulseRuns_) {
        if (!r.outside) {
            drawPolyline(layer, r.points, r.color, 3);
            continue;
        }
        // Off the scale: all its points lie on the edge. Dots on a fixed grid
        // (they stay put as the line grows), at least one even for a short stretch.
        const int32_t a = static_cast<int32_t>(std::lround(r.points.front().x));
        const int32_t b = static_cast<int32_t>(std::lround(r.points.back().x));
        const int32_t y = static_cast<int32_t>(std::lround(r.points.front().y));
        auto dot = [&](int32_t x) {
            drawRect(layer, x - kDotR, y - kDotR, x + kDotR, y + kDotR, r.color, LV_OPA_COVER,
                     LV_RADIUS_CIRCLE);
        };
        int32_t x = (a + kDotPitch - 1) / kDotPitch * kDotPitch;
        if (x > b) dot((a + b) / 2);
        for (; x <= b; x += kDotPitch) dot(x);
    }
    if (level_.valid) {
        const int32_t y = static_cast<int32_t>(std::lround(pulseY(level_.mean)));
        drawRect(layer, levelX, y - 1, levelNumberX(levelEnd_) - 3, y, kWhite);
    }
    if (hasPulseEnd_) {
        drawRect(layer, pulseEnd_.x - 5, pulseEnd_.y - 5, pulseEnd_.x + 5, pulseEnd_.y + 5, pulseEndColor_,
                 LV_OPA_COVER, LV_RADIUS_CIRCLE);
    }
}

void Dashboard::drawDay(lv_layer_t* layer) const {
    const int32_t y1 = kDayBarY, y2 = kDayBarY + kDayBarH - 1;
    const int32_t radius = kDayBarH / 2;
    drawRect(layer, kDayX, y1, kDayX + kDayW - 1, y2, kDayTrack, LV_OPA_COVER, radius);

    const int start = s_.stripStartHour * 3600, end = s_.stripEndHour * 3600;
    auto xAt = [&](int sec) { return stripX(sec, start, end); };

    const int now = dayData_.nowSec;
    if (now > start) drawRect(layer, kDayX, y1, xAt(now) - 1, y2, kDayPast, LV_OPA_COVER, radius);

    const uint32_t walkColor = dayTreadmillUp_ ? kWhite : kOff;
    for (const day::StripSegment& s : dayData_.segments) {
        if (s.endSec <= start || s.startSec >= end) continue;
        const int32_t a = xAt(s.startSec);
        const int32_t b = std::max(xAt(s.endSec), a + 2);  // even a short walk shows
        drawRect(layer, a, y1, b - 1, y2, walkColor);
    }

    // Now: a thin red line across the strip, not past its edges.
    if (now >= start && now <= end) {
        const int32_t x = std::min(std::max(xAt(now), kDayX + 1), kDayX + kDayW - 2);
        drawRect(layer, x - 1, y1, x, y2, kNow);
    }
}

// ---------------------------------------------------------------- settings page

namespace {

// The settings page in two columns. On the left the walking modes: their four
// keys as on the remote, the one picked framed in white, and under them its
// speed and its incline, each between a minus and a plus. On the right the
// celebrations: the theme in three keys, a line on what today and tomorrow
// get, then two keys that play them now.
constexpr int32_t kSetX = 32, kSetColW = 360, kSetRightX = 424, kSetRightW = kWidth - kSetX - kSetRightX;
constexpr int32_t kSetTitleBaseline = 64;
constexpr int32_t kSetTop = 82, kSetGap = 10;
constexpr int32_t kSetModeW = (kSetColW - kSetGap) / 2, kSetModeH = 80, kSetModeFaceGap = 10;
// The picked mode's plus and minus, on a panel of their own
constexpr int32_t kEditTop = kSetTop + 2 * kSetModeH + kSetGap + 14, kEditBottom = 418;
constexpr int32_t kEditPad = 10, kEditRowGap = 8, kStepW = 68, kStepH = 64;
constexpr uint32_t kPanel = kDayTrack;
constexpr int32_t kChoiceH = 62, kChoiceGap = 8, kChoicePad = 18;
constexpr int32_t kThemeLineBaseline = 324;
constexpr int32_t kPreviewH = 66, kPreviewTop = kEditBottom - kPreviewH, kPreviewW = (kSetRightW - kSetGap) / 2;
constexpr int32_t kPreviewIconW = 14, kPreviewIconH = 20, kPreviewIconGap = 10;

struct KeyText {
    const char* title;
    const char* detail;
};
// In the order of celebrate::Choice.
constexpr KeyText kChoiceText[] = {
    {"Alternate", "garden, then game"}, {"Garden", "a flower a day"}, {"Game", "a level a day"}};
constexpr const char* kPreviewText[] = {"day's start", "goal"};

const char* themeName(celebrate::Theme t) { return t == celebrate::Theme::Garden ? "garden" : "game"; }

}  // namespace

void Dashboard::buildSettings() {
    settings_ = makeScreen();
    settingsClock_ = makeLabel(settings_, &geo_18, kMuted, Align::Center, kWidth / 2, kStatusBaseline, 120);
    makeLabel(settings_, &geo_26, kWhite, Align::Left, kSetX, kSetTitleBaseline, kSetColW, "Walking modes");
    makeLabel(settings_, &geo_26, kWhite, Align::Left, kSetRightX, kSetTitleBaseline, kSetRightW, "Celebrations");

    for (int i = 0; i < kMaxModes; ++i) {
        SettingsKey& k = modeKeys_[i];
        makeSettingsKey(k, i, kSetX + (i % 2) * (kSetModeW + kSetGap), kSetTop + (i / 2) * (kSetModeH + kSetGap),
                        kSetModeW, kSetModeH, onModeKey);
        makeModeFace(k.face, k.obj, &geo_26, kSetModeFaceGap);
    }
    lv_obj_t* panel = makeBox(settings_);
    lv_obj_set_pos(panel, kSetX, kEditTop);
    lv_obj_set_size(panel, kSetColW, kEditBottom - kEditTop);
    lv_obj_set_style_radius(panel, kKeyRadius, 0);
    setBg(panel, kPanel, LV_OPA_COVER);
    for (int row = 0; row < 2; ++row) {
        const int32_t top = kEditTop + kEditPad + row * (kStepH + kEditRowGap);
        for (int more = 0; more < 2; ++more) {
            SettingsKey& k = stepKeys_[row * 2 + more];
            const int32_t x = more ? kSetX + kSetColW - kEditPad - kStepW : kSetX + kEditPad;
            makeSettingsKey(k, row * 2 + more, x, top, kStepW, kStepH, onStepKey);
            const int32_t innerW = kStepW - 2 * kKeyBorder, innerH = kStepH - 2 * kKeyBorder;
            addSettingsIcon(k, more ? Icon::Plus : Icon::Minus, (innerW - kIconSize) / 2, (innerH - kIconSize) / 2,
                            kIconSize, kIconSize);
        }
        lv_obj_t** value = row == 0 ? editSpeed_ : editIncline_;
        value[0] = makeLabel(settings_, &geo_44, row == 0 ? kSpeed : kIncline, Align::Left, 0, 0, 10);
        value[1] = makeLabel(settings_, &geo_16, kLineLabel, Align::Left, 0, 0, 10, row == 0 ? "km/h" : "%");
    }

    for (int i = 0; i < static_cast<int>(choiceKeys_.size()); ++i) {
        SettingsKey& k = choiceKeys_[i];
        makeSettingsKey(k, i, kSetRightX, kSetTop + i * (kChoiceH + kChoiceGap), kSetRightW, kChoiceH, onChoiceKey);
        const int32_t innerW = kSetRightW - 2 * kKeyBorder, innerH = kChoiceH - 2 * kKeyBorder;
        const int32_t baseline = (innerH + digitHeight(&geo_26)) / 2;
        makeLabel(k.obj, &geo_26, kWhite, Align::Left, kChoicePad, baseline, innerW / 2, kChoiceText[i].title);
        makeLabel(k.obj, &geo_16, kLineLabel, Align::Right, innerW - kChoicePad, baseline, innerW / 2,
                  kChoiceText[i].detail);
    }
    themeLine_ = makeLabel(settings_, &geo_18, kLineLabel, Align::Left, kSetRightX, kThemeLineBaseline, kSetRightW);
    for (int i = 0; i < static_cast<int>(previewKeys_.size()); ++i) {
        SettingsKey& k = previewKeys_[i];
        makeSettingsKey(k, i, kSetRightX + i * (kPreviewW + kSetGap), kPreviewTop, kPreviewW, kPreviewH,
                        onPreviewKey);
        const int32_t innerW = kPreviewW - 2 * kKeyBorder, innerH = kPreviewH - 2 * kKeyBorder;
        const int32_t tw = textWidth(kPreviewText[i], &geo_18);
        const int32_t left = (innerW - (kPreviewIconW + kPreviewIconGap + tw)) / 2;
        addSettingsIcon(k, Icon::Start, left, (innerH - kPreviewIconH) / 2, kPreviewIconW, kPreviewIconH);
        makeLabel(k.obj, &geo_18, kWhite, Align::Left, left + kPreviewIconW + kPreviewIconGap,
                  (innerH + digitHeight(&geo_18)) / 2, tw + 4, kPreviewText[i]);
    }
    styleChoices();
    styleModeKeys();
    showModes();
}

// A key, empty: what it shows goes in after.
void Dashboard::makeSettingsKey(SettingsKey& k, int index, int32_t x, int32_t y, int32_t w, int32_t h,
                                lv_event_cb_t onTap) {
    k.self = this;
    k.index = index;
    k.obj = lv_obj_create(settings_);
    lv_obj_remove_style_all(k.obj);
    lv_obj_remove_flag(k.obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(k.obj, x, y);
    lv_obj_set_size(k.obj, w, h);
    lv_obj_set_style_radius(k.obj, kKeyRadius, 0);
    lv_obj_set_style_bg_opa(k.obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(k.obj, rgb(kKey), 0);
    lv_obj_set_style_bg_color(k.obj, rgb(kKeyPressed), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(k.obj, kKeyBorder, 0);
    lv_obj_set_style_border_color(k.obj, rgb(kWhite), 0);
    lv_obj_set_style_border_opa(k.obj, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(k.obj, onTap, LV_EVENT_CLICKED, &k);
}

// An icon in a key, its box at (x, y) from the frame's inner edge.
void Dashboard::addSettingsIcon(SettingsKey& k, Icon icon, int32_t x, int32_t y, int32_t w, int32_t h) {
    k.icon = icon;
    k.iconBox = makeBox(k.obj);
    lv_obj_set_pos(k.iconBox, x, y);
    lv_obj_set_size(k.iconBox, w, h);
    lv_obj_add_event_cb(k.iconBox, onDrawSettingsIcon, LV_EVENT_DRAW_MAIN, &k);
}

void Dashboard::onDrawSettingsIcon(lv_event_t* e) {
    const auto* k = static_cast<const SettingsKey*>(lv_event_get_user_data(e));
    lv_area_t a;
    lv_obj_get_coords(k->iconBox, &a);
    drawIcon(lv_event_get_layer(e), k->icon, a, k->icon == Icon::Start ? kLineLabel : kWhite);
}

void Dashboard::styleModeKeys() {
    for (int i = 0; i < kMaxModes; ++i) {
        lv_obj_t* o = modeKeys_[i].obj;
        const bool on = i == pickedMode_;
        lv_obj_set_style_bg_color(o, rgb(on ? kModeOn : kKey), 0);
        lv_obj_set_style_bg_color(o, rgb(on ? kModeOn : kKeyPressed), LV_STATE_PRESSED);
        lv_obj_set_style_border_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
}

// The picked mode's speed and incline, each centred between its minus and plus.
void Dashboard::updateEditor() {
    const WalkMode& m = modes_[pickedMode_];
    auto put = [&](lv_obj_t* const* value, const std::string& digits, int row) {
        setText(value[0], digits);
        const int32_t dw = textWidth(digits.c_str(), &geo_44);
        const int32_t uw = textWidth(lv_label_get_text(value[1]), &geo_16);
        const int32_t left = kSetX + (kSetColW - (dw + kUnitGap + uw)) / 2;
        const int32_t top = kEditTop + kEditPad + row * (kStepH + kEditRowGap);
        const int32_t baseline = top + (kStepH + digitHeight(&geo_44)) / 2;
        place(value[0], Align::Left, left, baseline, dw + 4);
        place(value[1], Align::Left, left + dw + kUnitGap, baseline, uw + 4);
    };
    put(editSpeed_, oneDecimal(m.speedKmh), 0);
    put(editIncline_, modeIncline(m.inclinePct), 1);
}

// A tap on a plus or minus: the picked mode's speed by 0.1 km/h, or its
// incline by 1 % to a whole one, within the treadmill's ranges.
void Dashboard::stepMode(int key) {
    WalkMode m = modes_[pickedMode_];
    if (key == kSpeedLess || key == kSpeedMore) {
        const float v = std::round(m.speedKmh * 10.0f + (key == kSpeedMore ? 1.0f : -1.0f)) / 10.0f;
        m.speedKmh = std::min(std::max(v, speedMin_), speedMax_);
    } else {
        const float v = std::round(m.inclinePct + (key == kInclineMore ? 1.0f : -1.0f));
        m.inclinePct = std::min(std::max(v, inclineMin_), inclineMax_);
    }
    const WalkMode& was = modes_[pickedMode_];
    if (std::fabs(m.speedKmh - was.speedKmh) < 0.01f && std::fabs(m.inclinePct - was.inclinePct) < 0.01f) return;
    modes_[pickedMode_] = m;
    showModes();
    if (onModes_) onModes_(modes_);
}

void Dashboard::onModeKey(lv_event_t* e) {
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    const auto* k = static_cast<const SettingsKey*>(lv_event_get_user_data(e));
    Dashboard* self = k->self;
    if (self->pickedMode_ == k->index) return;
    self->pickedMode_ = k->index;
    self->styleModeKeys();
    self->updateEditor();
}

void Dashboard::onStepKey(lv_event_t* e) {
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    const auto* k = static_cast<const SettingsKey*>(lv_event_get_user_data(e));
    k->self->stepMode(k->index);
}

void Dashboard::setCelebrationChoice(celebrate::Choice c) {
    choice_ = c;
    if (settings_) styleChoices();
}

void Dashboard::styleChoices() {
    for (int i = 0; i < static_cast<int>(choiceKeys_.size()); ++i) {
        lv_obj_t* o = choiceKeys_[i].obj;
        const bool on = static_cast<int>(choice_) == i;
        lv_obj_set_style_bg_color(o, rgb(on ? kModeOn : kKey), 0);
        lv_obj_set_style_bg_color(o, rgb(on ? kModeOn : kKeyPressed), LV_STATE_PRESSED);
        lv_obj_set_style_border_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    updateThemeLine();
}

void Dashboard::updateSettings(const Model& m) {
    setText(settingsClock_, m.clock);
    speedMin_ = m.speedMinKmh;
    speedMax_ = std::max(m.speedMaxKmh, m.speedMinKmh);
    inclineMin_ = m.inclineMinPct;
    inclineMax_ = std::max(m.inclineMaxPct, m.inclineMinPct);
    if (m.dayKey != settingsDayKey_) {
        settingsDayKey_ = m.dayKey;
        updateThemeLine();
    }
}

// "today: game · tomorrow: garden", or "every day: garden" for one theme.
void Dashboard::updateThemeLine() {
    using celebrate::Choice;
    std::string line;
    if (choice_ != Choice::Alternate) {
        line = std::string("every day: ") + themeName(celebrate::themeOfDay(choice_, 0));
    } else if (settingsDayKey_ <= 0) {
        line = "taking turns once the clock is set";
    } else {
        const int64_t day = celebrate::dayNumber(settingsDayKey_);
        line = std::string("today: ") + themeName(celebrate::themeOfDay(choice_, day)) +
               " · tomorrow: " + themeName(celebrate::themeOfDay(choice_, day + 1));
    }
    setText(themeLine_, line);
}

void Dashboard::onChoiceKey(lv_event_t* e) {
    // A swipe that started on a key switches the page and chooses nothing.
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    const auto* k = static_cast<const SettingsKey*>(lv_event_get_user_data(e));
    Dashboard* self = k->self;
    const auto c = static_cast<celebrate::Choice>(k->index);
    if (c == self->choice_) return;
    self->setCelebrationChoice(c);
    if (self->onChoice_) self->onChoice_(c);
}

void Dashboard::onPreviewKey(lv_event_t* e) {
    if (lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_NONE) return;
    const auto* k = static_cast<const SettingsKey*>(lv_event_get_user_data(e));
    if (k->self->onPreview_) k->self->onPreview_(k->index == 0 ? celebrate::Moment::DayStart : celebrate::Moment::Goal);
}

}  // namespace screen
