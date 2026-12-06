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

void test_start_from_standstill_only_starts() {
    Controller c = w50();
    c.belt(0.0f, 0.0f, false);
    c.start();
    TEST_ASSERT_EQUAL_UINT8(ftms::kRequestControl, sendOk(c, 0)[0]);
    TEST_ASSERT_EQUAL_UINT8(ftms::kStart, sendOk(c, 10)[0]);
    c.start();  // a second tap during the countdown
    TEST_ASSERT_FALSE(c.next(1000).has_value());
    c.belt(1.0f, 0.0f, false);
    TEST_ASSERT_FALSE(c.next(3300).has_value());  // the treadmill's own speed stays
    TEST_ASSERT_FALSE(c.busy());
}

void test_start_after_a_stop_brings_nothing_back() {
    Controller c = walking(4.7f, 11.0f);
    c.stop(100);
    assertBytes({0x08, 0x01}, c.next(100));
    c.answer(ok(ftms::kStopOrPause), 100);
    c.belt(0.0f, 0.0f, false);
    c.start();
    TEST_ASSERT_FALSE(c.next(5000).has_value());  // not ready yet after the stop
    assertBytes({0x07}, c.next(100 + Controller::kNotReadyMs));
    c.answer(ok(ftms::kStart), 7100);
    c.belt(1.0f, 0.0f, false);
    TEST_ASSERT_FALSE(c.next(8000).has_value());  // no 4.7 km/h, no 11 %
}

void test_start_while_walking_does_nothing() {
    Controller c = walking(3.7f, 1.0f);
    c.start();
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
    TEST_ASSERT_FALSE(c.next(5000).has_value());  // not ready yet after the pause
    assertBytes({0x07}, c.next(100 + Controller::kNotReadyMs));
    c.answer(ok(ftms::kStart), 7100);
    TEST_ASSERT_FALSE(c.next(8000).has_value());
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(10000));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 10000);
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(10800));  // 11.0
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
    sendOk(c, 2000 + Controller::kNotReadyMs);  // start
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0xd6, 0x01}, c.next(12000));  // 4.70
    c.answer(ok(ftms::kSetSpeed), 12000);
    c.belt(4.7f, 0.0f, false);
    assertBytes({0x03, 0x6e, 0x00}, c.next(12800));  // 11.0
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

// The W50 after a pause (Mac test 2026-12-06): "post-workout", about 5.5 s
// in which a start is answered "success" and ignored, then "manual mode".
// No start goes before that; modes and resume are offered again after it.
void test_no_start_while_the_treadmill_is_not_ready() {
    using ftms::TreadmillEvent;
    Controller c = walking(4.7f, 11.0f);
    c.pause(1000);
    TEST_ASSERT_FALSE(c.readyForStart(1000));
    sendOk(c, 1000);
    TEST_ASSERT_FALSE(c.paused());  // still slowing down
    c.treadmillEvent(TreadmillEvent::WorkoutOver, 1400);
    c.belt(0.0f, 0.0f, false);
    TEST_ASSERT_TRUE(c.paused());  // before the treadmill says so (6 s later on the W50)
    c.resume();  // the screen offers no resume yet; held all the same
    TEST_ASSERT_FALSE(c.next(2000).has_value());
    TEST_ASSERT_FALSE(c.next(6000).has_value());
    TEST_ASSERT_TRUE(c.starting());
    c.treadmillEvent(TreadmillEvent::Ready, 6800);
    TEST_ASSERT_TRUE(c.readyForStart(6800));
    assertBytes({0x07}, c.next(6800));
}

// After a stop the W50 says nothing when it is ready: kNotReadyMs from the
// last "post-workout" (or from the tap on stop).
void test_after_a_stop_no_start_for_a_while() {
    using ftms::TreadmillEvent;
    Controller c = walking(4.7f, 12.0f);
    c.stop(1000);
    sendOk(c, 1000);
    c.treadmillEvent(TreadmillEvent::WorkoutOver, 1400);
    c.belt(0.0f, 0.0f, false);
    TEST_ASSERT_FALSE(c.paused());
    TEST_ASSERT_FALSE(c.readyForStart(1400 + Controller::kNotReadyMs - 1));
    TEST_ASSERT_TRUE(c.readyForStart(1400 + Controller::kNotReadyMs));
    c.mode(3.7f, 1.0f);
    assertBytes({0x07}, c.next(1400 + Controller::kNotReadyMs));
}

// A start held back longer than kStartRetryMs after the tap is given up: the
// belt never sets off long after the tap.
void test_a_held_start_is_given_up() {
    using ftms::TreadmillEvent;
    Controller c = walking(3.7f, 1.0f);
    c.pause(1000);
    sendOk(c, 1000);
    c.belt(0.0f, 0.0f, true);
    c.resume();
    TEST_ASSERT_FALSE(c.next(1100).has_value());  // the tap counts from here
    c.treadmillEvent(TreadmillEvent::WorkoutOver, 6000);  // not ready again
    TEST_ASSERT_FALSE(c.next(1100 + Controller::kStartRetryMs).has_value());
    TEST_ASSERT_FALSE(c.busy());
    TEST_ASSERT_FALSE(c.next(20000).has_value());
}

// The W50 confirms a start it took within a second ("pre-workout",
// "started"); one answered without that was ignored and goes again, while
// the tap is recent.
void test_an_ignored_start_is_sent_again() {
    using ftms::TreadmillEvent;
    Controller c = w50();
    c.confirmsStarts();
    c.mode(3.7f, 1.0f);
    sendOk(c, 100);                    // control
    assertBytes({0x07}, c.next(200));  // the tap counts from here
    c.answer(ok(ftms::kStart), 300);
    TEST_ASSERT_FALSE(c.next(300 + Controller::kStartTakenMs - 1).has_value());
    assertBytes({0x07}, c.next(300 + Controller::kStartTakenMs));  // no sign: again
    c.answer(ok(ftms::kStart), 2400);
    c.treadmillEvent(TreadmillEvent::StartTaken, 2800);
    TEST_ASSERT_FALSE(c.next(5000).has_value());  // taken: the countdown runs
    c.belt(1.0f, 0.0f, false);
    assertBytes({0x02, 0x72, 0x01}, c.next(5600));  // 3.70
}

void test_an_ignored_start_is_given_up_after_kStartRetryMs() {
    Controller c = w50();
    c.confirmsStarts();
    c.mode(3.7f, 1.0f);
    sendOk(c, 100);  // control
    uint32_t now = 200;
    int starts = 0;
    while (now < 200 + Controller::kStartRetryMs + 5000) {
        const auto cmd = c.next(now);
        if (cmd) {
            TEST_ASSERT_EQUAL_UINT8(ftms::kStart, cmd->op());
            ++starts;
            c.answer(ok(ftms::kStart), now);
        }
        now += 100;
    }
    TEST_ASSERT_EQUAL(9, starts);  // every 1.2 s from the tap: at 0, 1.2 ... 9.6 s
    TEST_ASSERT_FALSE(c.busy());
}

// "Started" may come in before the answer to the start is handled.
void test_a_sign_before_the_answer_counts() {
    using ftms::TreadmillEvent;
    Controller c = w50();
    c.confirmsStarts();
    c.mode(3.7f, 1.0f);
    sendOk(c, 100);
    assertBytes({0x07}, c.next(200));
    c.treadmillEvent(TreadmillEvent::StartTaken, 300);
    c.answer(ok(ftms::kStart), 300);
    TEST_ASSERT_FALSE(c.next(300 + Controller::kStartTakenMs).has_value());
}

// A treadmill not known to confirm starts: none is sent twice (a second one
// might restart its countdown) until it has confirmed one.
void test_no_second_start_before_one_was_confirmed() {
    using ftms::TreadmillEvent;
    Controller c;
    c.connected(ftms::Features{true, true}, std::nullopt, std::nullopt);
    c.treadmillEvent(TreadmillEvent::Ready, 0);  // reports its state, but no start yet
    c.mode(3.7f, 1.0f);
    sendOk(c, 100);                    // control
    assertBytes({0x07}, c.next(200));
    c.answer(ok(ftms::kStart), 300);
    TEST_ASSERT_FALSE(c.next(300 + Controller::kStartTakenMs).has_value());
    TEST_ASSERT_FALSE(c.next(300 + Controller::kStartTimeoutMs).has_value());  // given up
    // A start it confirms: from then on an unconfirmed one goes again.
    c.mode(3.7f, 1.0f);
    assertBytes({0x07}, c.next(7000));
    c.treadmillEvent(TreadmillEvent::StartTaken, 7200);
    c.answer(ok(ftms::kStart), 7200);
    c.belt(1.0f, 0.0f, false);
    c.belt(0.0f, 0.0f, false);  // stood again
    c.mode(3.7f, 1.0f);
    assertBytes({0x07}, c.next(20000));
    c.answer(ok(ftms::kStart), 20000);
    assertBytes({0x07}, c.next(20000 + Controller::kStartTakenMs));
}

void test_remote_tested_on_the_w50_only() {
    TEST_ASSERT_TRUE(ftms::remoteTestedOn("MRK-T25-0594"));
    TEST_ASSERT_FALSE(ftms::remoteTestedOn("MRK-T2"));
    TEST_ASSERT_FALSE(ftms::remoteTestedOn("WalkingPad"));
    TEST_ASSERT_FALSE(ftms::remoteTestedOn(""));
    TEST_ASSERT_FALSE(ftms::remoteTestedOn(nullptr));
}

void test_treadmill_events_from_the_w50() {
    const uint8_t post[] = {0x01, 0x0f}, manual[] = {0x01, 0x0d}, pre[] = {0x01, 0x0e}, idle[] = {0x01, 0x01};
    TEST_ASSERT_TRUE(ftms::trainingEvent(post, 2) == ftms::TreadmillEvent::WorkoutOver);
    TEST_ASSERT_TRUE(ftms::trainingEvent(manual, 2) == ftms::TreadmillEvent::Ready);
    TEST_ASSERT_TRUE(ftms::trainingEvent(pre, 2) == ftms::TreadmillEvent::StartTaken);
    TEST_ASSERT_FALSE(ftms::trainingEvent(idle, 2).has_value());
    const uint8_t started[] = {0x04}, paused[] = {0x02, 0x02}, speed[] = {0x05, 0xd6, 0x01};
    TEST_ASSERT_TRUE(ftms::statusEvent(started, 1) == ftms::TreadmillEvent::StartTaken);
    TEST_ASSERT_FALSE(ftms::statusEvent(paused, 2).has_value());
    TEST_ASSERT_FALSE(ftms::statusEvent(speed, 3).has_value());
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
    RUN_TEST(test_start_from_standstill_only_starts);
    RUN_TEST(test_start_after_a_stop_brings_nothing_back);
    RUN_TEST(test_start_while_walking_does_nothing);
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
    RUN_TEST(test_no_start_while_the_treadmill_is_not_ready);
    RUN_TEST(test_after_a_stop_no_start_for_a_while);
    RUN_TEST(test_a_held_start_is_given_up);
    RUN_TEST(test_an_ignored_start_is_sent_again);
    RUN_TEST(test_an_ignored_start_is_given_up_after_kStartRetryMs);
    RUN_TEST(test_a_sign_before_the_answer_counts);
    RUN_TEST(test_no_second_start_before_one_was_confirmed);
    RUN_TEST(test_remote_tested_on_the_w50_only);
    RUN_TEST(test_treadmill_events_from_the_w50);
    RUN_TEST(test_status_descriptions);
    return UNITY_END();
}
