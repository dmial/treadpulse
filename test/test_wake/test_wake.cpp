// Waking the treadmill and starting its belt for a tap on the screen's remote:
// Play to wake it, Play again to start the belt, Bluetooth for the rest.
#include <unity.h>

#include <optional>
#include <string>
#include <vector>

#include "wake.h"

using wake::WakeStart;

namespace {

// Records what WakeStart asks for, one line each.
struct Recorder : WakeStart::Actions {
    std::vector<std::string> done;

    void radioPlay(bool start) override { done.push_back(start ? "play start" : "play wake"); }
    void radioStop() override { done.push_back("stop"); }
    void overBluetooth(std::optional<int> mode, bool beltMoving) override {
        done.push_back(std::string("bluetooth ") + (mode ? "mode " + std::to_string(*mode) : "start") +
                       (beltMoving ? ", moving" : ", standing"));
    }
    void gaveUp() override { done.push_back("gave up"); }

    // What was asked since the last call.
    std::vector<std::string> take() {
        std::vector<std::string> out;
        out.swap(done);
        return out;
    }
};

void assertDone(const std::vector<std::string>& expected, Recorder& r) {
    const std::vector<std::string> got = r.take();
    std::string all = "got:";
    for (const std::string& s : got) all += " [" + s + "]";
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(expected.size()), static_cast<int>(got.size()), all.c_str());
    for (size_t i = 0; i < expected.size(); ++i) TEST_ASSERT_EQUAL_STRING(expected[i].c_str(), got[i].c_str());
}

// Runs loop() every 100 ms from `from` up to `to` (exclusive).
void run(WakeStart& w, Recorder& r, uint32_t from, uint32_t to, bool linkReady, bool beltMoving) {
    for (uint32_t t = from; t < to; t += 100) w.loop(t, linkReady, beltMoving, r);
}

}  // namespace

void setUp() {}
void tearDown() {}

// The way it should go: Play wakes the treadmill, Play again starts the belt,
// and once Bluetooth is up only the mode's speed and incline are left.
void test_the_belt_is_started_by_radio() {
    WakeStart w;
    Recorder r;
    w.tap(0, 1000, r);
    assertDone({"play wake"}, r);
    TEST_ASSERT_TRUE(w.active());
    run(w, r, 1000, 1000 + WakeStart::kRadioStartAfterMs, false, false);
    assertDone({}, r);
    w.loop(1000 + WakeStart::kRadioStartAfterMs, false, false, r);
    assertDone({"play start"}, r);
    run(w, r, 3600, 12000, false, false);  // Bluetooth not up yet: nothing more
    assertDone({}, r);
    w.loop(12000, true, true, r);
    assertDone({"bluetooth mode 0, moving"}, r);
    TEST_ASSERT_FALSE(w.active());
    w.loop(12100, true, true, r);
    assertDone({}, r);
}

void test_a_plain_start_needs_nothing_more_once_moving() {
    WakeStart w;
    Recorder r;
    w.tap(std::nullopt, 0, r);
    run(w, r, 0, 9000, false, false);
    assertDone({"play wake", "play start"}, r);
    w.loop(9000, true, true, r);
    assertDone({"bluetooth start, moving"}, r);
}

// The radio start did not take: once its countdown would be over, the start
// goes over Bluetooth, as before.
void test_a_radio_start_that_did_not_take_goes_over_bluetooth() {
    WakeStart w;
    Recorder r;
    w.tap(1, 0, r);
    run(w, r, 0, 4000, false, false);
    assertDone({"play wake", "play start"}, r);
    const uint32_t radioStart = WakeStart::kRadioStartAfterMs;
    // Up early, the belt standing: its countdown may still run.
    run(w, r, 4000, radioStart + WakeStart::kRadioStartTakesMs, true, false);
    assertDone({}, r);
    TEST_ASSERT_TRUE(w.active());
    w.loop(radioStart + WakeStart::kRadioStartTakesMs, true, false, r);
    assertDone({"bluetooth mode 1, standing"}, r);
    TEST_ASSERT_FALSE(w.active());
}

// The belt set off while Bluetooth waited out the countdown.
void test_the_belt_moving_during_the_countdown_ends_the_wait() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    run(w, r, 0, 4000, false, false);
    r.take();
    w.loop(4000, true, false, r);
    assertDone({}, r);
    w.loop(5800, true, true, r);
    assertDone({"bluetooth mode 0, moving"}, r);
}

// Bluetooth up before the radio start was due: the treadmill was awake after
// all, so no second Play (it might pause a belt), the start goes over Bluetooth.
void test_no_radio_start_once_bluetooth_is_up() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    w.loop(1500, true, false, r);
    assertDone({"play wake", "bluetooth mode 0, standing"}, r);
    run(w, r, 1600, 10000, false, false);
    assertDone({}, r);
}

// Before it takes commands the last tap counts; one Play wakes it all the same.
void test_the_last_tap_counts() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    w.tap(1, 800, r);
    w.tap(std::nullopt, 1200, r);
    assertDone({"play wake"}, r);
    TEST_ASSERT_FALSE(w.mode().has_value());
    TEST_ASSERT_EQUAL_UINT32(0, w.tapMs());
    run(w, r, 1300, 4000, false, false);
    w.tap(1, 4000, r);  // after the radio start, still before Bluetooth
    run(w, r, 4000, 9000, false, false);
    assertDone({"play start"}, r);
    w.loop(9000, true, true, r);
    assertDone({"bluetooth mode 1, moving"}, r);
}

// Stop before the radio start: nothing is set off, nothing to stop.
void test_stop_before_the_radio_start_sends_nothing() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    r.take();
    w.cancel(false, r);
    assertDone({}, r);
    TEST_ASSERT_FALSE(w.active());
    run(w, r, 0, 20000, true, false);
    assertDone({}, r);
}

// Stop after the radio start, Bluetooth not up: the remote's Stop.
void test_stop_after_the_radio_start_stops_by_radio() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    run(w, r, 0, 3000, false, false);
    r.take();
    w.cancel(false, r);
    assertDone({"stop"}, r);
    run(w, r, 3000, 20000, true, true);
    assertDone({}, r);
}

// Stop with Bluetooth up: the caller stops the belt over it, no radio.
void test_stop_with_bluetooth_up_leaves_it_to_the_caller() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    run(w, r, 0, 4000, false, false);
    w.loop(4000, true, false, r);  // waiting out the countdown
    r.take();
    w.cancel(true, r);
    assertDone({}, r);
    TEST_ASSERT_FALSE(w.active());
}

void test_a_treadmill_that_never_comes_up_is_given_up() {
    WakeStart w;
    Recorder r;
    w.tap(0, 500, r);
    run(w, r, 500, 500 + WakeStart::kGiveUpMs, false, false);
    assertDone({"play wake", "play start"}, r);
    TEST_ASSERT_TRUE(w.active());
    w.loop(500 + WakeStart::kGiveUpMs, false, false, r);
    assertDone({"gave up"}, r);
    TEST_ASSERT_FALSE(w.active());
    w.loop(60000, true, false, r);
    assertDone({}, r);
}

// The Bluetooth connect is held back until the radio start goes out.
void test_the_connect_waits_for_the_radio_start() {
    WakeStart w;
    Recorder r;
    TEST_ASSERT_FALSE(w.radioStartPending());
    w.tap(0, 0, r);
    TEST_ASSERT_TRUE(w.radioStartPending());
    run(w, r, 0, WakeStart::kRadioStartAfterMs, false, false);
    TEST_ASSERT_TRUE(w.radioStartPending());
    w.loop(WakeStart::kRadioStartAfterMs, false, false, r);
    TEST_ASSERT_FALSE(w.radioStartPending());
    assertDone({"play wake", "play start"}, r);

    // Called off before it: nothing to hold back for.
    WakeStart stopped;
    stopped.tap(1, 0, r);
    stopped.cancel(false, r);
    TEST_ASSERT_FALSE(stopped.radioStartPending());
}

// A new tap after one was done or dropped wakes it again from the start.
void test_a_new_tap_after_the_last_one_ended_starts_over() {
    WakeStart w;
    Recorder r;
    w.tap(0, 0, r);
    run(w, r, 0, 9000, false, false);
    w.loop(9000, true, true, r);
    r.take();
    w.tap(1, 100000, r);
    assertDone({"play wake"}, r);
    TEST_ASSERT_EQUAL_UINT32(100000, w.tapMs());
    run(w, r, 100000, 100000 + WakeStart::kRadioStartAfterMs + 100, false, false);
    assertDone({"play start"}, r);
}

// millis() wraps after 49 days: the times still count right.
void test_times_across_the_millis_wrap() {
    WakeStart w;
    Recorder r;
    const uint32_t tap = 0xFFFFFFFFu - 1000;
    w.tap(0, tap, r);
    w.loop(tap + 2000, false, false, r);
    assertDone({"play wake"}, r);
    w.loop(tap + WakeStart::kRadioStartAfterMs, false, false, r);
    assertDone({"play start"}, r);
    w.loop(tap + WakeStart::kRadioStartAfterMs + 1000, true, false, r);
    assertDone({}, r);
    w.loop(tap + WakeStart::kRadioStartAfterMs + WakeStart::kRadioStartTakesMs, true, false, r);
    assertDone({"bluetooth mode 0, standing"}, r);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_belt_is_started_by_radio);
    RUN_TEST(test_a_plain_start_needs_nothing_more_once_moving);
    RUN_TEST(test_a_radio_start_that_did_not_take_goes_over_bluetooth);
    RUN_TEST(test_the_belt_moving_during_the_countdown_ends_the_wait);
    RUN_TEST(test_no_radio_start_once_bluetooth_is_up);
    RUN_TEST(test_the_last_tap_counts);
    RUN_TEST(test_stop_before_the_radio_start_sends_nothing);
    RUN_TEST(test_stop_after_the_radio_start_stops_by_radio);
    RUN_TEST(test_stop_with_bluetooth_up_leaves_it_to_the_caller);
    RUN_TEST(test_a_treadmill_that_never_comes_up_is_given_up);
    RUN_TEST(test_the_connect_waits_for_the_radio_start);
    RUN_TEST(test_a_new_tap_after_the_last_one_ended_starts_over);
    RUN_TEST(test_times_across_the_millis_wrap);
    return UNITY_END();
}
