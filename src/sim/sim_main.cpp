// Renders the dashboard on the computer into BMP files, to look at the layout
// without the board (env:sim):
//
//   pio run -e sim && .pio/build/sim/program <out dir>
//
// Writes one image per demo scene plus the message screen.
#include <lvgl.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

#include "celebration.h"
#include "screen.h"
#include "screen_demo.h"
#include "screen_settings.h"
#include "tunes.h"

namespace {

std::vector<uint16_t> frame(screen::kWidth * screen::kHeight);

void flush(lv_display_t* disp, const lv_area_t* area, uint8_t* px) {
    const auto* src = reinterpret_cast<const uint16_t*>(px);
    const int w = lv_area_get_width(area);
    for (int y = area->y1; y <= area->y2; ++y) {
        const uint16_t* row = src + (y - area->y1) * w;
        std::copy(row, row + w, frame.begin() + y * screen::kWidth + area->x1);
    }
    lv_display_flush_ready(disp);
}

uint32_t tick() {
    static const auto start = std::chrono::steady_clock::now();
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - start)
                                     .count());
}

void put(uint8_t* p, uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

bool writeBmp(const std::string& path) {
    const int w = screen::kWidth, h = screen::kHeight, row = w * 3;
    uint8_t header[54] = {'B', 'M'};
    put(header + 2, 54 + row * h, 4);
    put(header + 10, 54, 4);
    put(header + 14, 40, 4);
    put(header + 18, w, 4);
    put(header + 22, h, 4);
    put(header + 26, 1, 2);
    put(header + 28, 24, 2);
    put(header + 34, row * h, 4);

    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    fwrite(header, 1, sizeof(header), f);
    std::vector<uint8_t> line(row);
    for (int y = h - 1; y >= 0; --y) {  // BMP rows go bottom-up
        for (int x = 0; x < w; ++x) {
            const uint16_t c = frame[y * w + x];
            const uint8_t r = (c >> 11) & 0x1f, g = (c >> 5) & 0x3f, b = c & 0x1f;
            line[x * 3 + 0] = static_cast<uint8_t>(b << 3 | b >> 2);
            line[x * 3 + 1] = static_cast<uint8_t>(g << 2 | g >> 4);
            line[x * 3 + 2] = static_cast<uint8_t>(r << 3 | r >> 2);
        }
        fwrite(line.data(), 1, line.size(), f);
    }
    fclose(f);
    printf("%s\n", path.c_str());
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";

    // Days on the statistics page follow the local time zone, as on the board.
    setenv("TZ", userconfig::kTimezone, 1);
    tzset();

    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t* disp = lv_display_create(screen::kWidth, screen::kHeight);
    static std::vector<uint8_t> buf(screen::kWidth * 40 * 2);
    lv_display_set_buffers(disp, buf.data(), nullptr, static_cast<uint32_t>(buf.size()),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush);

    screen::Dashboard dash(screenSettings());
    dash.build();
    // Each scene twice: today's ring in minutes, then in hours and minutes.
    for (const bool inHours : {false, true}) {
        dash.setTodayInHours(inHours);
        for (int i = 0; i < screen::demo::kSceneCount; ++i) {
            dash.update(screen::demo::scene(i, dailyGoalSeconds(), screenSettings().zones));
            lv_refr_now(disp);
            const std::string name = std::to_string(i) + "_" + screen::demo::sceneName(i) +
                                     (inHours ? "_hours" : "") + ".bmp";
            if (!writeBmp(dir + "/" + name)) return 1;
        }
    }
    // The statistics page, as after a swipe.
    dash.setTodayInHours(false);
    for (int i = 0; i < screen::demo::kStatsSceneCount; ++i) {
        screen::Model m = screen::demo::scene(0, dailyGoalSeconds(), screenSettings().zones);
        m.walking = false;
        m.hasStats = true;
        m.stats = screen::demo::statsScene(i, dailyGoalSeconds());
        dash.update(m);
        dash.showPage(screen::Dashboard::Page::Stats);
        lv_refr_now(disp);
        if (!writeBmp(dir + "/10_stats_" + std::to_string(i) + ".bmp")) return 1;
        dash.showPage(screen::Dashboard::Page::Main);
    }
    // The remote drawer, open over a walk: walking in the last mode, paused,
    // paused a moment ago (the treadmill takes nothing yet), the belt
    // standing, the treadmill out of reach, asleep (its radio remote known),
    // waking for the first mode, waking for a plain start, awake and counting
    // down to a start.
    const screen::Settings settings = screenSettings();
    const char* remoteNames[] = {"walking",      "paused", "just_paused", "standing", "no_treadmill",
                                 "asleep",       "waking_mode", "waking_start", "starting"};
    for (int i = 0; i < 9; ++i) {
        screen::Model m = screen::demo::scene(0, dailyGoalSeconds(), settings.zones);
        m.canControl = m.canSetSpeed = m.canSetIncline = true;
        m.speedKmh = settings.modes[1].speedKmh;
        m.inclinePct = settings.modes[1].inclinePct;
        if ((i >= 1 && i <= 3) || i == 8) m.speedKmh = m.inclinePct = 0.0f;
        m.paused = i == 1 || i == 2;
        m.canStart = i != 2;
        m.starting = i == 8;
        m.treadmillUp = i < 4 || i == 8;
        m.canWake = i >= 5 && i <= 7;
        m.waking = i == 6 || i == 7;
        m.wakingMode = i == 6 ? 0 : -1;
        dash.update(m);
        dash.setRemoteOpen(true);
        lv_refr_now(disp);
        if (!writeBmp(dir + "/11_remote_" + remoteNames[i] + ".bmp")) return 1;
    }
    dash.setRemoteOpen(false);
    // The start keys over the chart while no walk goes on: the treadmill awake,
    // asleep (its radio remote known: a tap wakes it), waking for the second
    // mode, and out of reach.
    {
        const char* startNames[] = {"ready", "asleep", "waking_mode", "no_treadmill"};
        for (int i = 0; i < 4; ++i) {
            screen::Model m = screen::demo::scene(0, dailyGoalSeconds(), settings.zones);
            m.walking = false;
            m.speedKmh = m.inclinePct = 0.0f;
            m.treadmillUp = i == 0;
            m.canControl = m.canSetSpeed = m.canSetIncline = i == 0;
            m.canWake = i == 1 || i == 2;
            m.waking = i == 2;
            m.wakingMode = i == 2 ? 1 : -1;
            dash.update(m);
            lv_refr_now(disp);
            if (!writeBmp(dir + "/14_start_" + startNames[i] + ".bmp")) return 1;
        }
    }
    // The settings page: taking turns on 2026-12-08 (a game day), then always
    // the garden, then taking turns without a clock.
    {
        screen::Model m = screen::demo::scene(0, dailyGoalSeconds(), settings.zones);
        m.walking = false;
        const struct {
            celebrate::Choice choice;
            int dayKey;
            const char* name;
        } pages[] = {{celebrate::Choice::Alternate, 20261208, "alternate"},
                     {celebrate::Choice::Garden, 20261208, "garden"},
                     {celebrate::Choice::Alternate, 0, "no_clock"}};
        for (const auto& pg : pages) {
            dash.setCelebrationChoice(pg.choice);
            m.dayKey = pg.dayKey;
            dash.update(m);
            dash.showPage(screen::Dashboard::Page::Settings);
            lv_refr_now(disp);
            if (!writeBmp(dir + "/12_settings_" + pg.name + ".bmp")) return 1;
        }
        dash.setCelebrationChoice(celebrate::Choice::Alternate);
        dash.showPage(screen::Dashboard::Page::Main);
    }
    // The celebrations over a walk. The game frame by frame: a few moments of
    // each picture, as named.
    {
        screen::Celebration party;
        party.build();
        screen::Celebration::Facts facts;
        facts.day = 147;
        facts.goalSeconds = dailyGoalSeconds();
        facts.todaySeconds = dailyGoalSeconds();
        facts.todaySteps = 11220;
        const struct {
            celebrate::Moment moment;
            float t;
            const char* name;
        } frames[] = {{celebrate::Moment::DayStart, 0.15f, "start_dissolve"},
                      {celebrate::Moment::DayStart, 0.9f, "start_run"},
                      {celebrate::Moment::DayStart, 1.9f, "start_jump"},
                      {celebrate::Moment::DayStart, 2.4f, "start_text"},
                      {celebrate::Moment::DayStart, 4.6f, "start_out"},
                      {celebrate::Moment::Goal, 0.45f, "goal_drop"},
                      {celebrate::Moment::Goal, 1.8f, "goal_minutes"},
                      {celebrate::Moment::Goal, 3.95f, "goal_stars"},
                      {celebrate::Moment::Goal, 5.0f, "goal_rain"}};
        for (const auto& f : frames) {
            dash.update(screen::demo::scene(0, dailyGoalSeconds(), settings.zones));
            const celebrate::Theme game = celebrate::Theme::Game;
            party.showFrame(game, f.moment, facts, celebrate::showSeconds(game, f.moment), f.t);
            lv_refr_now(disp);
            if (!writeBmp(dir + "/13_game_" + f.name + ".bmp")) return 1;
        }
        // The garden's bed: two weeks with a few days off, a short day and
        // a day before the history began.
        const uint16_t minutes[] = {0, 0, 130, 95, 128, 0, 150, 160, 124, 40, 126, 138, 121};
        for (size_t i = 0; i < facts.past.size(); ++i) {
            facts.past[i] = {minutes[i], minutes[i] >= 120, i > 0, static_cast<uint8_t>((i + 2) % 7)};
        }
        facts.todayWeekday = static_cast<uint8_t>((facts.past.size() + 2) % 7);
        facts.streak = 3;
        const struct {
            celebrate::Moment moment;
            float t;
            const char* name;
        } gardenFrames[] = {{celebrate::Moment::DayStart, 0.15f, "start_dissolve"},
                            {celebrate::Moment::DayStart, 1.0f, "start_seed"},
                            {celebrate::Moment::DayStart, 1.6f, "start_dirt"},
                            {celebrate::Moment::DayStart, 3.2f, "start_sprout"},
                            {celebrate::Moment::Goal, 1.2f, "goal_grow"},
                            {celebrate::Moment::Goal, 3.0f, "goal_bloom"},
                            {celebrate::Moment::Goal, 4.2f, "goal_pollen"},
                            {celebrate::Moment::Goal, 7.3f, "goal_out"}};
        for (const auto& f : gardenFrames) {
            dash.update(screen::demo::scene(0, dailyGoalSeconds(), settings.zones));
            const celebrate::Theme garden = celebrate::Theme::Garden;
            party.showFrame(garden, f.moment, facts, celebrate::showSeconds(garden, f.moment), f.t);
            lv_refr_now(disp);
            if (!writeBmp(dir + "/13_garden_" + f.name + ".bmp")) return 1;
        }
        party.hide();
        lv_refr_now(disp);
    }
    dash.message("Connecting to Wi-Fi…", "then uploading walks");
    lv_refr_now(disp);
    return writeBmp(dir + "/9_message.bmp") ? 0 : 1;
}
