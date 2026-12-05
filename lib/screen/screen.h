// The 800x480 dashboard, drawn with LVGL: the current walk's timer and steps
// above today's ring toward the daily goal (with today's steps inside), speed,
// incline, the pulse, the pulse chart over the walk with the walk's time in
// each pulse zone beside the zone's band, and the day strip; plus a plain
// message screen for boot and uploads. A tap on the ring switches today's count
// between minutes and hours and minutes.
//
// The ring is split by pulse, as a day's bar on the statistics page: walking
// without the strap, then the rest under zone 1, then zone by zone, each
// part's minutes outside it (none for a single part: they would repeat the
// centre). The gray remainder of the ring, still to walk to the goal, has its
// minutes too. Past the goal the ring holds the whole day, and each lap over
// the goal is a thin white arc inside it, the next one further in.
//
// A second page, reached by a sideways swipe, shows the two weeks before today:
// each day's walking split by pulse zone, and totals over them. Today is on the
// ring. The dashboard comes back by itself when the belt starts moving.
//
// Gray means "no live signal", per source: the treadmill's values and the
// pulse go gray independently.
// No Arduino dependencies: the same code renders on the computer (env:sim).
#pragma once

#include <lvgl.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "day_log.h"
#include "pulse_level.h"
#include "pulse_zones.h"
#include "stats.h"
#include "walk_history.h"

namespace screen {

constexpr int kWidth = 800;
constexpr int kHeight = 480;
// The chart gets one column per pixel; right of it stays room for the pulse
// level's number.
constexpr int kChartColumns = 430;
// A fresh walk starts at the left of a 10-minute chart.
constexpr uint32_t kChartMinSpanS = 10 * 60;

enum class Upload { Done, Pending, StorageError };
// Why the last time online failed; shown while walks wait for upload.
enum class NetProblem { None, NoWifi, UploadFailed };

// "1 walk", "3 walks".
std::string walkCount(int n);

struct Model {
    // Status line
    Upload upload = Upload::Done;
    int pendingWalks = 0;
    NetProblem netProblem = NetProblem::None;
    std::string nextTry;  // next time online, "18:15" or "in 1 min"; "" during a walk
    // After the belt stops (pause or stop) the pulse coming down is recorded
    // for a while, standing still: seconds left; -1 when that is not on.
    int afterStopLeftS = -1;
    std::string clock;  // "14:32", "" while the clock is not set

    // From the treadmill; gray while its link is down
    bool treadmillUp = false;
    float speedKmh = 0.0f;
    float inclinePct = 0.0f;
    uint32_t walkSeconds = 0;  // the current walk, or the last one
    uint32_t walkSteps = 0;    // of the same walk
    // The same walk's seconds by heart rate zone: [0] below zone 1, [1..5] the
    // zones. Counted only with the treadmill and the strap both on.
    std::array<uint32_t, pulse::kZoneCount + 1> walkZoneSeconds{};
    // A walk is being recorded (also while its after-walk pulse still goes to
    // it); otherwise the walk shown is the last one, finished.
    bool walking = false;
    bool beltMoving = false;   // the belt moves: the dashboard comes back from the statistics

    // From the chest strap; "---" and gray while there is no fresh pulse
    bool pulseUp = false;
    int bpm = 0;

    // The day
    uint32_t goalSeconds = 0;
    day::Today today;

    // The current walk in kChartColumns columns (empty: nothing to draw)
    std::vector<walk::Column> columns;
    uint32_t chartSpanS = kChartMinSpanS;

    // The statistics page; without a clock there are no days to show. Its last
    // day is today: not on the page, but it splits the ring by pulse.
    bool hasStats = false;
    stats::Window stats;
};

struct Settings {
    pulse::Borders zones = {};
    float ceilingBpm = 0.0f;
    float intervalBpm = 0.0f;
    const char* ceilingName = "";   // e.g. "VT1", shown next to the line on the chart
    const char* intervalName = "";
    uint32_t levelWindowS = 300;  // the pulse corridor covers the walk's last minutes
    int stripStartHour = 6;
    int stripEndHour = 21;
};

class Dashboard {
   public:
    enum class Page { Main, Stats };

    explicit Dashboard(const Settings& s) : s_(s) {}

    // Creates the screens on the default LVGL display. Call once after lv_init().
    void build();
    // Shows the dashboard with these values.
    void update(const Model& m);
    // Shows a full-screen message until the next update().
    void message(const char* title, const char* detail = "");

    // Today's ring counts in hours and minutes ("1h 23m") instead of minutes
    // ("83"). A tap on the ring switches between the two.
    void setTodayInHours(bool on);
    bool todayInHours() const { return todayInHours_; }
    // Called after a tap switched the ring, e.g. to keep the choice.
    void onTodayFormatChanged(std::function<void(bool inHours)> cb) { onTodayFormat_ = std::move(cb); }

    // The page update() shows; a sideways swipe switches it.
    void showPage(Page p);
    Page page() const { return page_; }

   private:
    // The ring's parts, as a day's bar on the statistics page: [0] walking
    // without the strap, then the pulse by zone, [1] the rest under zone 1 to
    // [6] zone 5.
    static constexpr int kRingParts = pulse::kZoneCount + 2;
    // The minutes beside the ring: each part's, then the gray remainder's up to the goal.
    static constexpr int kToGo = kRingParts;
    static constexpr int kRingTags = kRingParts + 1;
    // Laps past the goal drawn as arcs inside the ring: the 2nd, 3rd and 4th.
    static constexpr int kLapArcs = 3;

    struct TodayView {  // what the ring shows, kept for a redraw on a tap
        uint32_t totalS = 0;
        uint32_t goalS = 1;
        uint32_t steps = 0;
        bool up = false;
        // Today's walking by part; all 0 without a clock: the ring is plain white.
        std::array<uint32_t, kRingParts> partS{};
    };
    // A stretch of the ring in one part's color, in degrees clockwise from the top.
    struct RingPiece {
        int part = -1;  // -1: plain white, today not split
        int32_t from = 0, to = 0;

        bool operator==(const RingPiece& o) const { return part == o.part && from == o.from && to == o.to; }
    };
    // The ring's centre in one set of sizes; one that fits inside the laps is used.
    struct CentreLayout {
        const lv_font_t* digits;  // the count, and the hours' and minutes' digits
        const lv_font_t* units;   // "h" and "m"
        const lv_font_t* caption;
        const lv_font_t* steps;
        int32_t valueBaseline, captionBaseline, stepsBaseline;  // from the ring's centre
        bool shortCaption;                                      // "+31 min" for "+31 min over"
    };
    struct Run {  // a stretch of the pulse line in one color
        uint32_t color = 0;
        std::vector<lv_point_precise_t> points;
        bool outside = false;  // the pulse off the scale: dots along the chart's edge
    };
    struct ChartLine {  // a dashed line across the chart
        float bpm = 0.0f;
        bool threshold = false;  // one of the two to watch, brighter; otherwise a zone border
    };

    void buildStatus();
    void buildRing();
    void buildNumbers();
    void buildChart();
    void buildDay();
    void buildStats();

    void updateStatus(const Model& m);
    void updateRing(const Model& m);
    static std::vector<RingPiece> ringPieces(const TodayView& t);
    static std::array<int32_t, kLapArcs> lapDegrees(const TodayView& t);
    int lapArcCount() const;
    static uint32_t toGoMinutes(const TodayView& t);
    void updatePartMinutes();
    void drawToday();
    std::string todayCaption(bool brief) const;
    bool centreFits(const CentreLayout& c, int32_t radius) const;
    void placeTodayHours(uint32_t minutes, const CentreLayout& c, uint32_t digitColor, uint32_t unitColor);
    void updateNumbers(const Model& m);
    int zoneNow(const Model& m) const;
    void updateZoneTimes(const Model& m);
    void updateChart(const Model& m);
    void updateAxis(uint32_t spanS);
    void updateLevel(const std::vector<float>& bpm, int end, float secondsPerColumn, bool pulseUp);
    bool placeLevelCaption(const std::vector<float>& bpm);
    void updateDay(const Model& m);
    void updateWalkMinutes();
    void updateStats(const Model& m);
    void layoutStats();
    void loadPage();

    static void onRingTap(lv_event_t* e);
    static void onSwipe(lv_event_t* e);
    static void onDrawStats(lv_event_t* e);
    void drawStats(lv_layer_t* layer) const;
    int32_t slotX(int i) const;
    int shownDays() const;
    static void onDrawRing(lv_event_t* e);
    static void onDrawChart(lv_event_t* e);
    static void onDrawDay(lv_event_t* e);
    void drawRing(lv_layer_t* layer) const;
    void drawChart(lv_layer_t* layer) const;
    void drawDay(lv_layer_t* layer) const;

    float pulseHi() const;  // bpm at the chart's top
    float pulseLo() const;  // bpm at the chart's bottom
    float pulseY(float bpm) const;

    Settings s_;
    lv_obj_t* dash_ = nullptr;
    lv_obj_t* msg_ = nullptr;

    lv_obj_t* status_ = nullptr;
    lv_obj_t* clock_ = nullptr;

    lv_obj_t* ring_ = nullptr;                // drawn in drawRing()
    lv_obj_t* partLabels_[kRingTags] = {};  // the minutes outside the ring, by kRingTags
    // What drawRing() draws and the minutes beside it, kept from the last
    // update(): the ring is redrawn, and its minutes placed, only when they change.
    std::vector<RingPiece> pieces_;
    std::array<int32_t, kLapArcs> lapDegrees_{};
    bool ringUp_ = false;
    std::array<uint32_t, kRingTags> partMinutes_{};
    lv_obj_t* todayValue_ = nullptr;
    lv_obj_t* todayCaption_ = nullptr;
    lv_obj_t* todaySteps_ = nullptr;
    // "1h 23m": hours, "h", minutes, "m"; digits big, letters small
    lv_obj_t* todayParts_[4] = {};
    std::string todayPartsText_;  // what they were last laid out for
    const CentreLayout* centre_ = nullptr;  // the sizes the centre was last laid out in
    lv_obj_t* walkCaption_ = nullptr;
    lv_obj_t* walkValue_ = nullptr;

    lv_obj_t* speed_ = nullptr;
    lv_obj_t* incline_ = nullptr;
    lv_obj_t* pulse_ = nullptr;
    lv_obj_t* pulseCaption_ = nullptr;
    // The walk's time in zones 1..5, left of the chart beside each zone's band;
    // zone 1 always, the others once reached
    lv_obj_t* zoneTimes_[pulse::kZoneCount] = {};

    lv_obj_t* chart_ = nullptr;
    std::vector<lv_obj_t*> axis_;
    std::vector<ChartLine> chartLines_;
    std::vector<lv_area_t> chartMarks_;  // the lines and their labels: the level caption keeps off them
    lv_obj_t* levelValue_ = nullptr;
    lv_obj_t* levelCaption_ = nullptr;

    lv_obj_t* day_ = nullptr;
    std::vector<lv_obj_t*> walkMinutes_;  // over the strip's walks; made as needed

    lv_obj_t* msgTitle_ = nullptr;
    lv_obj_t* msgDetail_ = nullptr;

    // The statistics page
    lv_obj_t* stats_ = nullptr;
    lv_obj_t* statsStatus_ = nullptr;
    lv_obj_t* statsClock_ = nullptr;
    lv_obj_t* statsSince_ = nullptr;
    lv_obj_t* statsWaiting_ = nullptr;  // no clock yet
    lv_obj_t* statsBody_ = nullptr;     // everything else, hidden without a clock
    // Two columns of totals: a day on average (minutes, steps), days on goal
    // (of the full days, in a row).
    lv_obj_t* averagesCaption_ = nullptr;
    lv_obj_t* average_ = nullptr;
    lv_obj_t* averageUnit_ = nullptr;
    lv_obj_t* steps_ = nullptr;
    lv_obj_t* stepsUnit_ = nullptr;
    lv_obj_t* goalCaption_ = nullptr;
    lv_obj_t* goalDays_ = nullptr;
    lv_obj_t* goalOf_ = nullptr;  // "/14", gray
    lv_obj_t* streak_ = nullptr;
    lv_obj_t* streakUnit_ = nullptr;
    lv_obj_t* zonesCaption_ = nullptr;
    lv_obj_t* zoneMinutes_[pulse::kZoneCount] = {};  // zones 1..5
    lv_obj_t* zoneUnits_[pulse::kZoneCount] = {};    // "min" after each
    lv_obj_t* zoneLines_[pulse::kZoneCount] = {};
    lv_obj_t* zoneNames_[pulse::kZoneCount] = {};
    lv_obj_t* noFullDay_ = nullptr;  // in place of the totals before the first full day
    lv_obj_t* bars_ = nullptr;
    lv_obj_t* goalLabel_ = nullptr;  // "2h" at the goal line
    std::vector<lv_obj_t*> barMinutes_;
    std::vector<lv_obj_t*> dayNumbers_;
    std::vector<lv_obj_t*> weekdays_;
    stats::Window statsData_;
    bool hasStatsData_ = false;
    uint32_t statsGoalS_ = 1;
    uint32_t barsScaleS_ = 1;  // seconds at the top of the bars' area
    Page page_ = Page::Main;
    bool wasMoving_ = false;

    // What the chart and the day strip draw, kept from the last update(); the
    // chart is rebuilt (and redrawn) only when its input changes.
    bool chartBuilt_ = false;
    std::vector<walk::Column> chartColumns_;
    uint32_t chartSpanS_ = 0;
    // In color: the walk on the chart is being recorded and the strap sends a
    // pulse. A finished walk's chart stays gray, whatever the strap does later.
    bool chartLive_ = false;
    int chartZone_ = -1;  // its band drawn stronger: the zone the pulse is in now (0 rest), -1 without one
    std::vector<Run> pulseRuns_;
    lv_point_precise_t pulseEnd_ = {0, 0};
    uint32_t pulseEndColor_ = 0;
    bool hasPulseEnd_ = false;
    pulse::Level level_;  // over columns [levelFirst_, levelEnd_); not valid: nothing drawn
    int levelFirst_ = 0;
    int levelEnd_ = 0;
    bool dayBuilt_ = false;
    day::Today dayData_;
    bool dayTreadmillUp_ = false;

    bool todayInHours_ = false;
    bool hasToday_ = false;  // an update() came; until then the ring stays empty
    TodayView today_;
    std::function<void(bool)> onTodayFormat_;
};

}  // namespace screen
