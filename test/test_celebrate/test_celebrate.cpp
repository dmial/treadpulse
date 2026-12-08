// When the screen celebrates, and the day's theme.
#include <unity.h>

#include "celebrate.h"
#include "tunes.h"

using celebrate::Choice;
using celebrate::Moment;
using celebrate::Theme;
using celebrate::Watcher;

namespace {

constexpr uint32_t kGoal = 120 * 60;
constexpr int kToday = 20261208, kTomorrow = 20261209;

}  // namespace

void setUp() {}
void tearDown() {}

void test_day_number_counts_from_1970() {
    TEST_ASSERT_EQUAL_INT64(0, celebrate::dayNumber(19700101));
    TEST_ASSERT_EQUAL_INT64(11017, celebrate::dayNumber(20000301));
    TEST_ASSERT_EQUAL_INT64(19782, celebrate::dayNumber(20240229));
    TEST_ASSERT_EQUAL_INT64(20795, celebrate::dayNumber(20261208));
}

void test_alternate_changes_theme_every_day() {
    // Across a month's and a year's end too.
    const int days[] = {20261130, 20261201, 20261231, 20270101, 20270228, 20270301};
    for (int i = 1; i < 6; i += 2) {
        TEST_ASSERT_TRUE(celebrate::themeOf(Choice::Alternate, days[i - 1]) !=
                         celebrate::themeOf(Choice::Alternate, days[i]));
    }
    TEST_ASSERT_TRUE(celebrate::themeOf(Choice::Alternate, kToday) == Theme::Game);
    TEST_ASSERT_TRUE(celebrate::themeOf(Choice::Alternate, kTomorrow) == Theme::Garden);
}

void test_a_fixed_choice_holds_every_day() {
    for (int key : {kToday, kTomorrow}) {
        TEST_ASSERT_TRUE(celebrate::themeOf(Choice::Garden, key) == Theme::Garden);
        TEST_ASSERT_TRUE(celebrate::themeOf(Choice::Game, key) == Theme::Game);
    }
}

void test_choice_codes_round_trip_and_unknown_reads_alternate() {
    for (Choice c : {Choice::Alternate, Choice::Garden, Choice::Game}) {
        TEST_ASSERT_TRUE(celebrate::fromCode(celebrate::toCode(c)) == c);
    }
    TEST_ASSERT_TRUE(celebrate::fromCode(7) == Choice::Alternate);
}

void test_first_belt_start_of_the_day_is_greeted_once() {
    Watcher w;
    TEST_ASSERT_FALSE(w.update(kToday, 0, kGoal, false).has_value());
    const auto m = w.update(kToday, 0, kGoal, true);
    TEST_ASSERT_TRUE(m.has_value());
    TEST_ASSERT_TRUE(*m == Moment::DayStart);
    TEST_ASSERT_FALSE(w.update(kToday, 30, kGoal, true).has_value());
    // A short stop and go is not a new day.
    TEST_ASSERT_FALSE(w.update(kToday, 40, kGoal, false).has_value());
    TEST_ASSERT_FALSE(w.update(kToday, 40, kGoal, true).has_value());
}

void test_nothing_without_a_clock() {
    Watcher w;
    TEST_ASSERT_FALSE(w.update(0, 0, kGoal, false).has_value());
    TEST_ASSERT_FALSE(w.update(0, 0, kGoal, true).has_value());
    TEST_ASSERT_FALSE(w.update(0, kGoal, kGoal, true).has_value());
}

void test_a_day_already_walked_is_not_greeted_after_a_restart() {
    Watcher w;
    TEST_ASSERT_FALSE(w.update(kToday, 25 * 60, kGoal, false).has_value());
    TEST_ASSERT_FALSE(w.update(kToday, 25 * 60, kGoal, true).has_value());
}

void test_a_start_while_today_has_seconds_from_a_dropped_walk_is_greeted() {
    Watcher w;
    w.update(kToday, 45, kGoal, false);
    const auto m = w.update(kToday, 45, kGoal, true);
    TEST_ASSERT_TRUE(m.has_value() && *m == Moment::DayStart);
}

void test_goal_is_celebrated_once_when_crossed() {
    Watcher w;
    w.update(kToday, kGoal - 2, kGoal, true);
    TEST_ASSERT_FALSE(w.update(kToday, kGoal - 1, kGoal, true).has_value());
    const auto m = w.update(kToday, kGoal, kGoal, true);
    TEST_ASSERT_TRUE(m.has_value() && *m == Moment::Goal);
    TEST_ASSERT_FALSE(w.update(kToday, kGoal + 1, kGoal, true).has_value());
    TEST_ASSERT_FALSE(w.update(kToday, kGoal + 60, kGoal, false).has_value());
}

void test_goal_reached_before_the_first_look_is_not_celebrated() {
    Watcher w;
    TEST_ASSERT_FALSE(w.update(kToday, kGoal + 5, kGoal, true).has_value());
    TEST_ASSERT_FALSE(w.update(kToday, kGoal + 6, kGoal, true).has_value());
}

void test_next_day_greets_and_celebrates_again() {
    Watcher w;
    w.update(kToday, 0, kGoal, false);
    w.update(kToday, 0, kGoal, true);
    w.update(kToday, kGoal, kGoal, true);
    w.update(kToday, kGoal + 10, kGoal, false);
    TEST_ASSERT_FALSE(w.update(kTomorrow, 0, kGoal, false).has_value());
    const auto start = w.update(kTomorrow, 0, kGoal, true);
    TEST_ASSERT_TRUE(start.has_value() && *start == Moment::DayStart);
    const auto goal = w.update(kTomorrow, kGoal, kGoal, true);
    TEST_ASSERT_TRUE(goal.has_value() && *goal == Moment::Goal);
}

void test_no_goal_means_no_party() {
    Watcher w;
    w.update(kToday, 0, 0, false);
    const auto start = w.update(kToday, 0, 0, true);
    TEST_ASSERT_TRUE(start.has_value() && *start == Moment::DayStart);
    TEST_ASSERT_FALSE(w.update(kToday, 3 * 3600, 0, true).has_value());
}

void test_every_tune_has_notes_and_fits_its_show() {
    for (Theme t : {Theme::Garden, Theme::Game}) {
        for (Moment m : {Moment::DayStart, Moment::Goal}) {
            const synth::Tune tune = celebrate::tune(t, m);
            TEST_ASSERT_TRUE(tune.size() > 3);
            float end = 0;
            for (const synth::Note& n : tune) {
                TEST_ASSERT_TRUE(n.dur > 0);
                TEST_ASSERT_TRUE(n.hz > 20 && n.hz < 8000);
                if (n.at + n.dur > end) end = n.at + n.dur;
            }
            TEST_ASSERT_TRUE(end <= celebrate::showSeconds(t, m));
        }
    }
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_day_number_counts_from_1970);
    RUN_TEST(test_alternate_changes_theme_every_day);
    RUN_TEST(test_a_fixed_choice_holds_every_day);
    RUN_TEST(test_choice_codes_round_trip_and_unknown_reads_alternate);
    RUN_TEST(test_first_belt_start_of_the_day_is_greeted_once);
    RUN_TEST(test_nothing_without_a_clock);
    RUN_TEST(test_a_day_already_walked_is_not_greeted_after_a_restart);
    RUN_TEST(test_a_start_while_today_has_seconds_from_a_dropped_walk_is_greeted);
    RUN_TEST(test_goal_is_celebrated_once_when_crossed);
    RUN_TEST(test_goal_reached_before_the_first_look_is_not_celebrated);
    RUN_TEST(test_next_day_greets_and_celebrates_again);
    RUN_TEST(test_no_goal_means_no_party);
    RUN_TEST(test_every_tune_has_notes_and_fits_its_show);
    return UNITY_END();
}
