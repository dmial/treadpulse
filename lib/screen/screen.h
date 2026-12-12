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
// While no walk goes on, the chart's place holds four start keys, one per
// walking mode: one tap starts the belt in that mode (asleep, the treadmill is
// woken first), and the key stays lit until the belt moves. Each key, as
// everywhere a mode shows, has its speed over its incline, both as big.
//
// A tap on speed or incline opens the treadmill's remote: a drawer over the
// ring and the chart with the four walking modes, speed and incline up and down,
// start (pause while walking, resume while paused) and stop. Asleep, the
// treadmill is woken first by a start or a mode. The top row and the day strip
// stay in view. It closes by
// another tap there, a swipe down, a mode, resume or stop, or by itself a few
// seconds after the last tap. Apart from the start keys the dashboard sends
// nothing: a tap on it only opens the drawer, and a swipe never presses a button.
//
// Sideways swipes go through three pages, left to the next, right back, round
// and round. The second shows the two weeks before today: each day's walking
// split by pulse zone, and totals over them. Today is on the ring. The third
// holds the settings: on the left the four walking modes (a tap picks one,
// plus and minus under them change its speed and incline), on the right the
// theme of the celebrations (the garden and the game day by day, or always one
// of them) and two keys that play them now. The dashboard comes back by itself
// when the belt starts moving.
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

#include "celebrate.h"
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

// A walking mode: one tap on its key starts the belt in it, or switches to it
// while walking.
struct WalkMode {
    float speedKmh = 0.0f;
    float inclinePct = 0.0f;
};
// The modes, in the order of their keys: top left, top right, bottom left,
// bottom right.
constexpr int kMaxModes = 4;
using Modes = std::array<WalkMode, kMaxModes>;

// A tap on the remote, for the treadmill.
struct RemoteTap {
    enum class Key { Mode, SpeedUp, SpeedDown, InclineUp, InclineDown, Start, Pause, Resume, Stop };
    Key key = Key::Mode;
    int mode = 0;  // Key::Mode: which of the modes
};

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
    // The remote: the treadmill takes commands, which targets it accepts,
    // whether it is paused (pause turns into resume), whether a start is on
    // its way (stop can cancel the countdown) and whether it takes a start
    // now (for a few seconds after a pause or stop it does not: modes, steps,
    // pause and resume are dark then).
    bool canControl = false;
    bool canSetSpeed = false;
    bool canSetIncline = false;
    bool paused = false;
    bool starting = false;
    bool canStart = true;
    // The treadmill is away (asleep), but its radio remote was heard: a start
    // or a mode wakes it the remote's way first, then starts the belt.
    bool canWake = false;
    // A start or a mode tapped while it slept waits for it to wake and take
    // commands: a mode's key stays lit, start reads "starting", the drawer
    // stays open, stop cancels it.
    bool waking = false;
    int wakingMode = -1;  // the mode waited for; -1: a plain start
    // The treadmill's ranges, which a mode on the settings page keeps within
    // (the controller's defaults until the treadmill told its own).
    float speedMinKmh = 1.0f, speedMaxKmh = 20.0f;
    float inclineMinPct = 0.0f, inclineMaxPct = 15.0f;

    // From the chest strap; "---" and gray while there is no fresh pulse
    bool pulseUp = false;
    int bpm = 0;

    // The day
    uint32_t goalSeconds = 0;
    day::Today today;
    int dayKey = 0;  // today as yyyymmdd (day::dayKey), 0 while the clock is not set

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
    Modes modes{};  // the walking modes to start with; setModes() replaces them
};

class Dashboard {
   public:
    enum class Page { Main, Stats, Settings };
    static constexpr int kPageCount = 3;

    explicit Dashboard(const Settings& s) : s_(s), modes_(s.modes) {}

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

    // The remote's taps; the screen itself sends nothing to the treadmill.
    void onRemote(std::function<void(const RemoteTap&)> cb) { onRemote_ = std::move(cb); }
    // Opens or closes the remote drawer (a tap on speed or incline does it too).
    void setRemoteOpen(bool open);
    // While covered by a celebration's picture over the whole screen, update()
    // changes nothing on screen, so nothing under the picture is redrawn.
    void setCovered(bool covered) { covered_ = covered; }
    bool remoteOpen() const { return remoteOpen_; }

    // The walking modes, as kept on the board. The settings page changes them,
    // and onModesChanged() is called after each change, e.g. to keep them.
    void setModes(const Modes& modes);
    const Modes& modes() const { return modes_; }
    void onModesChanged(std::function<void(const Modes&)> cb) { onModes_ = std::move(cb); }

    // The celebrations' theme, as the settings page shows it.
    void setCelebrationChoice(celebrate::Choice c);
    // Called after a tap on the settings page chose another theme, e.g. to keep it.
    void onCelebrationChoice(std::function<void(celebrate::Choice)> cb) { onChoice_ = std::move(cb); }
    // Called on a tap on one of the settings page's keys that play a celebration now.
    void onCelebrationPreview(std::function<void(celebrate::Moment)> cb) { onPreview_ = std::move(cb); }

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
    // A mode's speed over its incline, both as big, the units small and gray:
    // on a key of the remote, a start key and a mode on the settings page.
    struct ModeFace {
        lv_obj_t* speed = nullptr;
        lv_obj_t* speedUnit = nullptr;
        lv_obj_t* incline = nullptr;
        lv_obj_t* inclineUnit = nullptr;
        const lv_font_t* font = nullptr;
        int32_t lineGap = 0;  // between the speed's digits and the incline's
    };
    // A button of the remote drawer, or a start key on the dashboard.
    enum class Icon { None, Plus, Minus, Pause, Play, Stop, Start };
    struct RemoteButton {
        Dashboard* self = nullptr;
        RemoteTap tap;
        lv_obj_t* obj = nullptr;
        Icon icon = Icon::None;
        lv_obj_t* iconBox = nullptr;  // drawn in onDrawIcon()
        lv_obj_t* text = nullptr;     // "pause", "stop"
        ModeFace face;                // a mode's
        bool startKey = false;        // one of the start keys on the dashboard
        bool enabled = false;
        int look = -1;  // the colors last set, see styleButton()
        uint32_t ink = 0;
    };
    // Modes first, then speed up and down, incline up and down, start (pause,
    // resume) and stop.
    static constexpr int kSpeedUp = kMaxModes, kSpeedDown = kMaxModes + 1, kInclineUp = kMaxModes + 2,
                         kInclineDown = kMaxModes + 3, kPauseKey = kMaxModes + 4, kStopKey = kMaxModes + 5;
    static constexpr int kRemoteButtons = kMaxModes + 6;

    void buildStatus();
    void buildRing();
    void buildNumbers();
    void buildChart();
    void buildDay();
    void buildStats();
    void buildStart();
    void buildRemote();
    void buildSettings();
    void makeRemoteButton(RemoteButton& b, lv_obj_t* parent, int32_t x, int32_t y, int32_t w, int32_t h,
                          RemoteTap tap, Icon icon, const char* text);
    void layoutIconAndText(RemoteButton& b);
    void makeModeFace(ModeFace& f, lv_obj_t* parent, const lv_font_t* font, int32_t lineGap);
    static int32_t modeFaceWidth(const ModeFace& f);
    static void placeModeFace(ModeFace& f, int32_t left, int32_t innerH);
    static void setModeFace(ModeFace& f, const WalkMode& m);
    static void colorModeFace(ModeFace& f, bool enabled);
    void layoutModeKey(RemoteButton& b);
    void showModes();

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
    void updateRemote(const Model& m);
    void updateStart(const Model& m);
    void styleButton(RemoteButton& b, bool enabled, int look);
    void keepRemoteOpen();
    void layoutStats();
    void loadPage();
    // A key on the settings page: a mode (`index` in the modes), a step of the
    // mode picked (kSpeedLess, kSpeedMore, kInclineLess, kInclineMore), a theme
    // (`index` as celebrate::Choice) or a preview (0 the day's start, 1 the goal).
    struct SettingsKey {
        Dashboard* self = nullptr;
        int index = 0;
        lv_obj_t* obj = nullptr;
        Icon icon = Icon::None;
        lv_obj_t* iconBox = nullptr;  // drawn in onDrawSettingsIcon()
        ModeFace face;                // a mode's
    };
    static constexpr int kSpeedLess = 0, kSpeedMore = 1, kInclineLess = 2, kInclineMore = 3;
    void makeSettingsKey(SettingsKey& k, int index, int32_t x, int32_t y, int32_t w, int32_t h,
                         lv_event_cb_t onTap);
    void addSettingsIcon(SettingsKey& k, Icon icon, int32_t x, int32_t y, int32_t w, int32_t h);
    void updateSettings(const Model& m);
    void styleChoices();
    void styleModeKeys();
    void updateEditor();
    void stepMode(int step);
    void updateThemeLine();
    static void onChoiceKey(lv_event_t* e);
    static void onPreviewKey(lv_event_t* e);
    static void onModeKey(lv_event_t* e);
    static void onStepKey(lv_event_t* e);
    static void onDrawSettingsIcon(lv_event_t* e);
    static void drawIcon(lv_layer_t* layer, Icon icon, const lv_area_t& a, uint32_t color);

    static void onRingTap(lv_event_t* e);
    static void onNumbersTap(lv_event_t* e);
    static void onRemoteButton(lv_event_t* e);
    static void onRemoteTouch(lv_event_t* e);
    static void onRemoteTimer(lv_timer_t* t);
    static void onDrawIcon(lv_event_t* e);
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
    bool covered_ = false;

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

    Modes modes_{};
    std::function<void(const Modes&)> onModes_;

    // The start keys, over the chart while no walk goes on
    lv_obj_t* start_ = nullptr;
    std::array<RemoteButton, kMaxModes> startKeys_{};
    bool startShown_ = false;
    // The start key tapped last, lit until the belt moves; a start may take a
    // moment to show as on its way.
    int startTapped_ = -1;
    uint32_t startTapMs_ = 0;

    // The remote drawer
    lv_obj_t* remote_ = nullptr;
    lv_obj_t* speedMark_ = nullptr;  // under speed and incline while it is open
    lv_obj_t* inclineMark_ = nullptr;
    std::array<RemoteButton, kRemoteButtons> buttons_{};
    lv_timer_t* remoteTimer_ = nullptr;
    bool remoteOpen_ = false;
    // A start or a mode wakes the treadmill now (asleep, or waking already):
    // such a tap leaves the drawer open, showing the key waited for.
    bool wakeKeys_ = false;
    bool waking_ = false;  // as in the last update(): the drawer stays open
    std::function<void(const RemoteTap&)> onRemote_;

    bool todayInHours_ = false;
    bool hasToday_ = false;  // an update() came; until then the ring stays empty
    TodayView today_;
    std::function<void(bool)> onTodayFormat_;

    // The settings page
    lv_obj_t* settings_ = nullptr;
    lv_obj_t* settingsClock_ = nullptr;
    lv_obj_t* themeLine_ = nullptr;  // what today and tomorrow get
    std::array<SettingsKey, 3> choiceKeys_{};
    std::array<SettingsKey, 2> previewKeys_{};
    std::array<SettingsKey, kMaxModes> modeKeys_{};
    std::array<SettingsKey, 4> stepKeys_{};
    int pickedMode_ = 0;  // the mode the plus and minus change
    // The picked mode's speed and "km/h", its incline and "%", each between its minus and plus
    lv_obj_t* editSpeed_[2] = {};
    lv_obj_t* editIncline_[2] = {};
    float speedMin_ = 1.0f, speedMax_ = 20.0f, inclineMin_ = 0.0f, inclineMax_ = 15.0f;
    celebrate::Choice choice_ = celebrate::Choice::Alternate;
    int settingsDayKey_ = -1;  // the day the theme line was written for
    std::function<void(celebrate::Choice)> onChoice_;
    std::function<void(celebrate::Moment)> onPreview_;
};

}  // namespace screen
