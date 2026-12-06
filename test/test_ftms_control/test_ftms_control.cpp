// Commands to the treadmill: the bytes, the treadmill's answers and the order
// the Controller sends them in. The values in the first tests were read from a
// Merach W50 on 2026-12-06 (a probe from the Mac, then a live start / speed /
// incline / stop that all answered "success").
#include <unity.h>

#include <vector>

#include "ftms.h"
#include "ftms_control.h"

using ftms::Command;
using ftms::ControlAnswer;
using ftms::Controller;

namespace {

std::vector<uint8_t> bytes(const Command& c) { return std::vector<uint8_t>(c.bytes, c.bytes + c.len); }

void assertBytes(const std::vector<uint8_t>& want, const std::optional<Command>& c) {
    TEST_ASSERT_TRUE_MESSAGE(c.has_value(), "no command");
    TEST_ASSERT_EQUAL_UINT8_ARRAY_MESSAGE(want.data(), c->bytes, want.size(), "bytes");
    TEST_ASSERT_EQUAL_UINT8(want.size(), c->len);
}

// The W50: speed and incline targets, 1.0-6.5 km/h by 0.1, 0-12 % by 1.
Controller w50() {
    Controller c;
    c.connected(ftms::Features{true, true}, ftms::Range{100, 650, 10}, ftms::Range{0, 120, 10});
    return c;
}

ControlAnswer ok(uint8_t op) { return ControlAnswer{op, ftms::kSuccess}; }

// Sends the command due now and answers it with success; returns what was sent.
std::vector<uint8_t> sendOk(Controller& c, uint32_t now) {
    const std::optional<Command> cmd = c.next(now);
    TEST_ASSERT_TRUE_MESSAGE(cmd.has_value(), "nothing to send");
    c.answer(ok(cmd->op()), now);
    return bytes(*cmd);
}

// Control already granted, the belt at `kmh` and `pct`.
Controller walking(float kmh, float pct) {
    Controller c = w50();
    c.belt(kmh, pct, false);
    c.stepSpeed(0, 0);  // something to send: the request for control comes first
    TEST_ASSERT_EQUAL_UINT8(ftms::kRequestControl, sendOk(c, 0)[0]);
    sendOk(c, 0);  // the no-op speed
    return c;
}

}  // namespace

void test_features_and_ranges_from_the_w50() {
    const std::vector<uint8_t> feature = {0x1c, 0x16, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00};
    const auto f = ftms::parseFeatures(feature.data(), feature.size());
    TEST_ASSERT_TRUE(f.has_value());
    TEST_ASSERT_TRUE(f->speedTarget);
    TEST_ASSERT_TRUE(f->inclineTarget);

    const std::vector<uint8_t> speed = {0x64, 0x00, 0x8a, 0x02, 0x0a, 0x00};
    const auto s = ftms::parseSpeedRange(speed.data(), speed.size());
    TEST_ASSERT_TRUE(s.has_value());
    TEST_ASSERT_EQUAL_INT(100, s->min);
    TEST_ASSERT_EQUAL_INT(650, s->max);
    TEST_ASSERT_EQUAL_INT(10, s->step);

    const std::vector<uint8_t> incline = {0x00, 0x00, 0x78, 0x00, 0x0a, 0x00};
    const auto i = ftms::parseInclineRange(incline.data(), incline.size());
    TEST_ASSERT_TRUE(i.has_value());
    TEST_ASSERT_EQUAL_INT(0, i->min);
    TEST_ASSERT_EQUAL_INT(120, i->max);
    TEST_ASSERT_EQUAL_INT(10, i->step);

    TEST_ASSERT_FALSE(ftms::parseFeatures(feature.data(), 7).has_value());
    TEST_ASSERT_FALSE(ftms::parseSpeedRange(speed.data(), 5).has_value());
}

void test_command_bytes_and_answers() {
    assertBytes({0x00}, ftms::requestControl());
    assertBytes({0x07}, ftms::start());
    assertBytes({0x08, 0x01}, ftms::stop());
    assertBytes({0x08, 0x02}, ftms::pause());
    assertBytes({0x02, 0xc8, 0x00}, ftms::setSpeed(200));  // 2.00 km/h, as in the live test
    assertBytes({0x03, 0x0a, 0x00}, ftms::setIncline(10));  // 1.0 %
    assertBytes({0x03, 0xf6, 0xff}, ftms::setIncline(-10));

    const std::vector<uint8_t> answer = {0x80, 0x00, 0x01};
    const auto a = ftms::parseControlAnswer(answer.data(), answer.size());
    TEST_ASSERT_TRUE(a.has_value());
    TEST_ASSERT_EQUAL_UINT8(ftms::kRequestControl, a->op);
    TEST_ASSERT_EQUAL_UINT8(ftms::kSuccess, a->result);
    const std::vector<uint8_t> notAnswer = {0x02, 0x01};
    TEST_ASSERT_FALSE(ftms::parseControlAnswer(notAnswer.data(), notAnswer.size()).has_value());

    char buf[40];
    TEST_ASSERT_EQUAL_STRING("set speed 3.70 km/h", ftms::describe(ftms::setSpeed(370), buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("set incline 11.0 %", ftms::describe(ftms::setIncline(110), buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("pause", ftms::describe(ftms::pause(), buf, sizeof(buf)));
}

void test_range_keeps_values_on_its_grid() {
    const ftms::Range speed{100, 650, 10};
    TEST_ASSERT_EQUAL_INT(370, speed.clamp(370));
    TEST_ASSERT_EQUAL_INT(380, speed.clamp(375));
    TEST_ASSERT_EQUAL_INT(650, speed.clamp(700));
    TEST_ASSERT_EQUAL_INT(100, speed.clamp(50));
    const ftms::Range incline{0, 120, 10};
    TEST_ASSERT_EQUAL_INT(0, incline.clamp(-10));
    TEST_ASSERT_EQUAL_INT(110, incline.clamp(110));
}

// A mode with the belt standing: control, start, then speed and incline once
// the belt moves, as the live test did.
void test_mode_from_standstill_starts_then_sets() {
    Controller c = w50();
    c.belt(0.0f, 0.0f, false);
    c.mode(3.7f, 1.0f);
    TEST_ASSERT_TRUE(c.busy());

    TEST_ASSERT_EQUAL_UINT8(ftms::kRequestControl, sendOk(c, 0)[0]);
    TEST_ASSERT_EQUAL_UINT8(ftms::kStart, sendOk(c, 10)[0]);
    // The countdown: nothing to send while the belt stands.
    TEST_ASSERT_FALSE(c.next(1000).has_value());
    TEST_ASSERT_FALSE(c.next(3000).has_value());
    c.belt(1.0f, 0.0f, false);
    TEST_ASSERT_TRUE(sendOk(c, 3300) == (std::vector<uint8_t>{0x02, 0x72, 0x01}));  // 3.70 km/h
    // The incline once the treadmill shows the speed.
    TEST_ASSERT_FALSE(c.next(3400).has_value());
    c.belt(3.7f, 0.0f, false);
    TEST_ASSERT_TRUE(sendOk(c, 4100) == (std::vector<uint8_t>{0x03, 0x0a, 0x00}));  // 1.0 %
    TEST_ASSERT_FALSE(c.busy());
}

void test_mode_while_walking_only_sets() {
    Controller c = walking(3.7f, 1.0f);
    c.mode(4.7f, 11.0f);
    TEST_ASSERT_TRUE(sendOk(c, 100) == (std::vector<uint8_t>{0x02, 0xd6, 0x01}));  // 4.70
    c.belt(4.7f, 1.0f, false);
    TEST_ASSERT_TRUE(sendOk(c, 900) == (std::vector<uint8_t>{0x03, 0x6e, 0x00}));  // 11.0
    TEST_ASSERT_FALSE(c.busy());
}

// The W50 drops a speed when an incline follows before it shows that speed
// (board log 2026-12-06: five modes in a row, only the incline changed). So
// the other kind of target waits until the treadmill shows the last one, up
// to kSettleMs; a new target of the same kind goes at once.
void test_one_target_at_a_time() {
    Controller c = walking(1.0f, 0.0f);
    c.mode(4.7f, 11.0f);
    assertBytes({0x02, 0xd6, 0x01}, c.next(100));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 100);
    TEST_ASSERT_FALSE(c.next(200).has_value());
    TEST_ASSERT_FALSE(c.next(900).has_value());
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(1000));  // 11.0
    c.answer(ok(ftms::kSetIncline), 1000);
    // A speed step while the deck climbs waits for it too.
    c.belt(4.7f, 3.0f, false);
    c.stepSpeed(+1, 1500);
    TEST_ASSERT_FALSE(c.next(1500).has_value());
    c.belt(4.7f, 11.0f, false);
    assertBytes({0x02, 0xe0, 0x01}, c.next(2500));  // 4.80
    c.answer(ok(ftms::kSetSpeed), 2500);
    // Never shown: the incline goes after kSettleMs all the same.
    c.stepIncline(-1, 2600);
    TEST_ASSERT_FALSE(c.next(2500 + Controller::kSettleMs - 1).has_value());
    assertBytes({0x03, 0x64, 0x00}, c.next(2500 + Controller::kSettleMs));  // 10.0
}

// Quick taps count from the target on its way, not from the treadmill's value,
// which has not caught up yet.
void test_quick_steps_add_up() {
    Controller c = walking(3.7f, 1.0f);
    c.stepSpeed(+1, 1000);
    const auto first = c.next(1000);
    assertBytes({0x02, 0x7c, 0x01}, first);  // 3.80
    c.stepSpeed(+1, 1100);                   // while 3.80 is on its way
    c.answer(ok(ftms::kSetSpeed), 1200);
    assertBytes({0x02, 0x86, 0x01}, c.next(1200));  // 3.90
    c.answer(ok(ftms::kSetSpeed), 1300);
    // The treadmill still says 3.7: the next tap goes on from 3.90.
    c.stepSpeed(+1, 1500);
    assertBytes({0x02, 0x90, 0x01}, c.next(1500));  // 4.00
    c.answer(ok(ftms::kSetSpeed), 1600);
    // Once the treadmill got there, its own value counts again (here changed
    // on its remote).
    c.belt(4.0f, 1.0f, false);
    c.belt(3.0f, 1.0f, false);
    c.stepSpeed(-1, 2000);
    assertBytes({0x02, 0x22, 0x01}, c.next(2000));  // 2.90
}

// A tap that is not quick counts from what the treadmill shows, even when it
// never showed the target sent before: no jump from a target it dropped
// (board log 2026-12-06: + went from 1.0 to 3.80 km/h at once).
void test_a_slow_tap_counts_from_what_the_treadmill_shows() {
    Controller c = walking(1.0f, 1.0f);
    c.mode(3.7f, 1.0f);
    sendOk(c, 100);  // 3.70, dropped: the treadmill stays at 1.0
    c.stepSpeed(+1, 100 + Controller::kQuickTapMs);
    assertBytes({0x02, 0x6e, 0x00}, c.next(100 + Controller::kQuickTapMs));  // 1.10
}

void test_steps_stay_in_range_and_need_a_moving_belt() {
    Controller c = walking(6.5f, 12.0f);
    c.stepSpeed(+1, 1000);
    assertBytes({0x02, 0x8a, 0x02}, c.next(1000));  // still 6.50
    c.answer(ok(ftms::kSetSpeed), 1000);
    c.stepIncline(+1, 1000);
    assertBytes({0x03, 0x78, 0x00}, c.next(1000));  // still 12.0
    c.answer(ok(ftms::kSetIncline), 1000);

    c.belt(0.0f, 0.0f, false);
    c.stepSpeed(+1, 2000);
    c.stepIncline(-1, 2000);
    TEST_ASSERT_FALSE(c.busy());
}

void test_stop_overrides_what_waits() {
    Controller c = walking(3.7f, 1.0f);
    c.mode(4.7f, 11.0f);
    c.stop(50);
    assertBytes({0x08, 0x01}, c.next(100));
    c.answer(ok(ftms::kStopOrPause), 100);
    TEST_ASSERT_FALSE(c.busy());
}

// Resume brings back the speed and incline from before the pause: the W50
// starts again at 1.0 km/h by itself.
void test_resume_restores_speed_and_incline() {
    Controller c = walking(4.7f, 11.0f);
    c.pause(100);
    assertBytes({0x08, 0x02}, c.next(100));
    c.answer(ok(ftms::kStopOrPause), 100);
    // The treadmill slows down and lowers the deck first: none of that counts.
    c.belt(2.5f, 6.0f, false);
    c.belt(1.0f, 2.0f, false);
    c.belt(0.0f, 0.0f, true);
    TEST_ASSERT_TRUE(c.paused());

    c.resume();
    assertBytes({0x07}, c.next(5000));
    c.answer(ok(ftms::kStart), 5000);
    TEST_ASSERT_FALSE(c.next(6000).has_value());
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(8000));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 8000);
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(8800));  // 11.0
}

// Paused on the treadmill's own remote: its status says so while the belt
// slows down, and the speed from before still comes back.
void test_resume_after_a_pause_on_the_treadmill() {
    Controller c = walking(4.7f, 11.0f);
    c.belt(4.0f, 11.0f, true);
    c.belt(1.0f, 3.0f, true);
    c.belt(0.0f, 0.0f, true);
    c.resume();
    sendOk(c, 5000);  // start
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(8000));  // 4.70
}

// Asked for while the belt was still heading to its last target: that target
// comes back.
void test_resume_brings_back_a_target_on_its_way() {
    Controller c = walking(3.7f, 1.0f);
    c.mode(4.7f, 11.0f);
    sendOk(c, 100);  // 4.70
    c.belt(4.7f, 1.0f, false);
    sendOk(c, 900);  // 11.0
    c.belt(4.7f, 5.0f, false);  // the deck still climbing
    c.pause(2000);
    sendOk(c, 2000);
    c.belt(0.0f, 0.0f, true);
    c.resume();
    sendOk(c, 5000);
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(8000));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 8000);
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(8800));  // 11.0
}

void test_not_permitted_asks_for_control_again() {
    Controller c = walking(3.7f, 1.0f);
    c.stepIncline(+1, 1000);
    assertBytes({0x03, 0x14, 0x00}, c.next(1000));
    c.answer(ControlAnswer{ftms::kSetIncline, ftms::kNotPermitted}, 1000);
    assertBytes({0x00}, c.next(1100));
    c.answer(ok(ftms::kRequestControl), 1100);
    assertBytes({0x03, 0x14, 0x00}, c.next(1200));
}

// Control granted every time, the command refused every time: given up after
// kMaxFailures, not asked for forever.
void test_not_permitted_again_and_again_gives_up() {
    Controller c = walking(3.7f, 1.0f);
    c.stepIncline(+1, 1000);
    uint32_t now = 1000;
    for (int i = 0; i < Controller::kMaxFailures; ++i) {
        assertBytes({0x03, 0x14, 0x00}, c.next(now));
        c.answer(ControlAnswer{ftms::kSetIncline, ftms::kNotPermitted}, now);
        if (i + 1 < Controller::kMaxFailures) {
            assertBytes({0x00}, c.next(now + 10));
            c.answer(ok(ftms::kRequestControl), now + 10);
        }
        now += 100;
    }
    TEST_ASSERT_FALSE(c.busy());
    TEST_ASSERT_FALSE(c.next(now).has_value());
}

// A refused stop is sent again, up to kMaxFailures; a refused pause is not.
void test_a_refused_stop_is_sent_again() {
    Controller c = walking(3.7f, 1.0f);
    c.stop(100);
    for (int i = 0; i < Controller::kMaxFailures; ++i) {
        assertBytes({0x08, 0x01}, c.next(100 + i));
        c.answer(ControlAnswer{ftms::kStopOrPause, ftms::kFailed}, 100 + i);
    }
    TEST_ASSERT_FALSE(c.busy());

    Controller d = walking(3.7f, 1.0f);
    d.pause(100);
    assertBytes({0x08, 0x02}, d.next(100));
    d.answer(ControlAnswer{ftms::kStopOrPause, ftms::kFailed}, 100);
    TEST_ASSERT_FALSE(d.busy());
}

void test_no_answer_retries_then_gives_up() {
    Controller c = walking(3.7f, 1.0f);
    c.stop(1000);
    const uint32_t wait = Controller::kAnswerTimeoutMs;
    assertBytes({0x08, 0x01}, c.next(1000));
    TEST_ASSERT_FALSE(c.next(1000 + wait - 1).has_value());
    assertBytes({0x08, 0x01}, c.next(1000 + wait));  // sent again
    TEST_ASSERT_FALSE(c.next(1000 + 2 * wait - 1).has_value());
    assertBytes({0x08, 0x01}, c.next(1000 + 2 * wait));
    // The third time without an answer: dropped.
    TEST_ASSERT_FALSE(c.next(20000).has_value());
    TEST_ASSERT_FALSE(c.busy());
}

void test_a_belt_that_never_moves_drops_speed_and_incline() {
    Controller c = w50();
    c.mode(3.7f, 1.0f);
    sendOk(c, 0);   // control
    sendOk(c, 10);  // start
    TEST_ASSERT_TRUE(c.busy());
    TEST_ASSERT_FALSE(c.next(10 + Controller::kStartTimeoutMs).has_value());
    TEST_ASSERT_FALSE(c.busy());
}

// A second tap on a mode during the countdown: one start, the latest mode.
void test_second_tap_during_countdown_sends_one_start() {
    Controller c = w50();
    c.mode(3.7f, 1.0f);
    sendOk(c, 0);   // control
    sendOk(c, 10);  // start
    c.mode(4.7f, 11.0f);
    TEST_ASSERT_FALSE(c.next(1000).has_value());
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(3300));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 3300);
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(4100));
    c.answer(ok(ftms::kSetIncline), 4100);
    TEST_ASSERT_FALSE(c.busy());
    // The belt stopped since: a mode starts it again.
    c.belt(0.0f, 0.0f, false);
    c.mode(3.7f, 1.0f);
    assertBytes({0x07}, c.next(4000));
}

void test_a_refused_start_drops_speed_and_incline() {
    Controller c = w50();
    c.mode(3.7f, 1.0f);
    sendOk(c, 0);
    assertBytes({0x07}, c.next(10));
    c.answer(ControlAnswer{ftms::kStart, ftms::kFailed}, 20);
    TEST_ASSERT_FALSE(c.next(30).has_value());
    TEST_ASSERT_FALSE(c.busy());
}

// The belt started anyway (on the treadmill's remote) while the start was on
// its way: the mode's speed and incline still go.
void test_a_refused_start_with_the_belt_moving_keeps_the_mode() {
    Controller c = w50();
    c.mode(3.7f, 1.0f);
    sendOk(c, 0);
    assertBytes({0x07}, c.next(10));
    c.belt(1.0f, 0.0f, false);
    c.answer(ControlAnswer{ftms::kStart, ftms::kFailed}, 20);
    assertBytes({0x02, 0x72, 0x01}, c.next(30));  // 3.70
}

// Stop during the countdown: no speed or incline after it.
void test_stop_cancels_a_start() {
    Controller c = w50();
    TEST_ASSERT_FALSE(c.starting());
    c.mode(3.7f, 1.0f);
    TEST_ASSERT_TRUE(c.starting());
    sendOk(c, 0);   // control
    sendOk(c, 10);  // start
    TEST_ASSERT_TRUE(c.starting());
    c.stop(1000);
    TEST_ASSERT_FALSE(c.starting());
    assertBytes({0x08, 0x01}, c.next(1000));
    c.answer(ok(ftms::kStopOrPause), 1000);
    c.belt(1.0f, 0.0f, false);  // had the treadmill started all the same
    TEST_ASSERT_FALSE(c.next(4000).has_value());
}

void test_disconnect_forgets_everything() {
    Controller c = walking(3.7f, 1.0f);
    c.stepSpeed(+1, 100);
    c.disconnected();
    TEST_ASSERT_FALSE(c.ready());
    TEST_ASSERT_FALSE(c.busy());
    c.mode(4.7f, 11.0f);
    TEST_ASSERT_FALSE(c.next(200).has_value());
}

void test_only_offered_targets_are_set() {
    Controller c;
    c.connected(ftms::Features{true, false}, std::nullopt, std::nullopt);
    c.belt(2.0f, 0.0f, false);
    c.mode(4.7f, 11.0f);
    sendOk(c, 0);                                   // control
    assertBytes({0x02, 0xd6, 0x01}, c.next(100));   // speed, within the default range
    c.answer(ok(ftms::kSetSpeed), 100);
    TEST_ASSERT_FALSE(c.busy());                    // no incline
    c.stepIncline(+1, 200);
    TEST_ASSERT_FALSE(c.busy());
}

void test_answers_to_something_else_are_ignored() {
    Controller c = walking(3.7f, 1.0f);
    c.stepSpeed(+1, 100);
    assertBytes({0x02, 0x7c, 0x01}, c.next(100));
    c.answer(ok(ftms::kStart), 150);  // not what is on its way
    TEST_ASSERT_FALSE(c.next(200).has_value());
    c.answer(ok(ftms::kSetSpeed), 250);
    TEST_ASSERT_FALSE(c.busy());
}

// For the log, from the Mac's recording of the W50.
void test_status_descriptions() {
    char buf[40];
    const uint8_t speed[] = {0x05, 0xc8, 0x00};
    TEST_ASSERT_EQUAL_STRING("target speed 2.00 km/h", ftms::describeMachineStatus(speed, 3, buf, sizeof(buf)));
    const uint8_t incline[] = {0x06, 0x0a, 0x00};
    TEST_ASSERT_EQUAL_STRING("target incline 1.0 %", ftms::describeMachineStatus(incline, 3, buf, sizeof(buf)));
    const uint8_t stop[] = {0x02, 0x01};
    TEST_ASSERT_EQUAL_STRING("stopped by the user", ftms::describeMachineStatus(stop, 2, buf, sizeof(buf)));
    const uint8_t odd[] = {0x42, 0x01};
    TEST_ASSERT_EQUAL_STRING("42 01", ftms::describeMachineStatus(odd, 2, buf, sizeof(buf)));
    const uint8_t manual[] = {0x01, 0x0d};
    TEST_ASSERT_EQUAL_STRING("manual mode", ftms::describeTrainingStatus(manual, 2, buf, sizeof(buf)));
    const uint8_t pre[] = {0x01, 0x0e};
    TEST_ASSERT_EQUAL_STRING("pre-workout", ftms::describeTrainingStatus(pre, 2, buf, sizeof(buf)));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_features_and_ranges_from_the_w50);
    RUN_TEST(test_command_bytes_and_answers);
    RUN_TEST(test_range_keeps_values_on_its_grid);
    RUN_TEST(test_mode_from_standstill_starts_then_sets);
    RUN_TEST(test_mode_while_walking_only_sets);
    RUN_TEST(test_quick_steps_add_up);
    RUN_TEST(test_one_target_at_a_time);
    RUN_TEST(test_a_slow_tap_counts_from_what_the_treadmill_shows);
    RUN_TEST(test_steps_stay_in_range_and_need_a_moving_belt);
    RUN_TEST(test_stop_overrides_what_waits);
    RUN_TEST(test_resume_restores_speed_and_incline);
    RUN_TEST(test_resume_after_a_pause_on_the_treadmill);
    RUN_TEST(test_resume_brings_back_a_target_on_its_way);
    RUN_TEST(test_not_permitted_asks_for_control_again);
    RUN_TEST(test_not_permitted_again_and_again_gives_up);
    RUN_TEST(test_a_refused_stop_is_sent_again);
    RUN_TEST(test_no_answer_retries_then_gives_up);
    RUN_TEST(test_a_belt_that_never_moves_drops_speed_and_incline);
    RUN_TEST(test_second_tap_during_countdown_sends_one_start);
    RUN_TEST(test_a_refused_start_drops_speed_and_incline);
    RUN_TEST(test_a_refused_start_with_the_belt_moving_keeps_the_mode);
    RUN_TEST(test_stop_cancels_a_start);
    RUN_TEST(test_disconnect_forgets_everything);
    RUN_TEST(test_only_offered_targets_are_set);
    RUN_TEST(test_answers_to_something_else_are_ignored);
    RUN_TEST(test_status_descriptions);
    return UNITY_END();
}
