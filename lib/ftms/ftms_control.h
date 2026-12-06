// Commands to the treadmill through the Fitness Machine Control Point (UUID
// 0x2AD9): what the treadmill offers, the commands' bytes, its answers, and a
// Controller that turns the screen's requests (a walking mode, a step of speed
// or incline, pause, resume, stop) into commands, one at a time, each after the
// treadmill answered the one before. Pure C++, no Arduino dependencies, so it
// can be unit-tested on the host.
//
// Speed and incline are kept in the units the commands carry: 0.01 km/h and
// 0.1 %, so a target compares exactly.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace ftms {

// Fitness Machine Feature (0x2ACC): the targets the treadmill accepts.
struct Features {
    bool speedTarget = false;
    bool inclineTarget = false;
};
std::optional<Features> parseFeatures(const uint8_t* data, size_t len);

// Supported Speed Range (0x2AD4) in 0.01 km/h, or Supported Inclination Range
// (0x2AD5) in 0.1 %.
struct Range {
    int min = 0;
    int max = 0;
    int step = 1;

    // `v` on the range's grid of steps, within the range.
    int clamp(int v) const;
};
std::optional<Range> parseSpeedRange(const uint8_t* data, size_t len);
std::optional<Range> parseInclineRange(const uint8_t* data, size_t len);

// Op codes and result codes of the control point (FTMS v1.0, 4.16).
enum ControlOp : uint8_t {
    kRequestControl = 0x00,
    kSetSpeed = 0x02,
    kSetIncline = 0x03,
    kStart = 0x07,  // start or resume
    kStopOrPause = 0x08,
    kAnswerCode = 0x80,
};
enum ControlResult : uint8_t {
    kSuccess = 0x01,
    kNotSupported = 0x02,
    kInvalidParameter = 0x03,
    kFailed = 0x04,
    kNotPermitted = 0x05,
};

// The treadmill's answer to a command, an indication on the control point.
struct ControlAnswer {
    uint8_t op = 0;
    uint8_t result = 0;
};
std::optional<ControlAnswer> parseControlAnswer(const uint8_t* data, size_t len);

// One write to the control point.
struct Command {
    uint8_t bytes[3] = {};
    uint8_t len = 0;

    uint8_t op() const { return bytes[0]; }
};
Command requestControl();
Command start();
Command stop();
Command pause();
Command setSpeed(int centiKmh);
Command setIncline(int deciPct);

// "set speed 3.70 km/h", "stop": for the log. `buf` gets the text.
const char* describe(const Command& c, char* buf, size_t size);
// "success", "not permitted"...
const char* resultName(uint8_t result);

// What the treadmill reports that tells whether it takes a start. The Merach
// W50 (measured 2026-12-06): after a pause or a stop ("post-workout") it
// ignores a start for about 5-6 s, answering it "success" all the same; after
// a pause, "manual mode" says it is ready again (after a stop nothing does);
// "started" or "pre-workout" right after a start says it took it.
enum class TreadmillEvent : uint8_t {
    WorkoutOver,  // Training Status "post-workout": paused or stopped
    Ready,        // Training Status "manual mode"
    StartTaken,   // Training Status "pre-workout", or Machine Status "started or resumed"
};
// From a Training Status (0x2AD3) or Fitness Machine Status (0x2ADA) payload.
std::optional<TreadmillEvent> trainingEvent(const uint8_t* data, size_t len);
std::optional<TreadmillEvent> statusEvent(const uint8_t* data, size_t len);

// The remote was tested on this treadmill, told by its Bluetooth name: the
// Merach W50 ("MRK-T25-..."). It also confirms every start it takes.
bool remoteTestedOn(const char* deviceName);

class Controller {
   public:
    // A command without an answer this long counts as failed.
    static constexpr uint32_t kAnswerTimeoutMs = 3000;
    // After a start, speed and incline wait at most this long for the belt to
    // move (the treadmill counts down first: about 3.3 s on the Merach W50).
    // Until then another tap on a mode sends no second start; after it, it does.
    static constexpr uint32_t kStartTimeoutMs = 6000;
    // One target at a time: a new incline waits until the treadmill shows the
    // speed sent before it, and the other way round, for this long at most. The
    // W50 drops a speed when an incline follows at once (seen 2026-12-06).
    static constexpr uint32_t kSettleMs = 6000;
    // A step counts from the treadmill's own value, except right after another
    // step: taps this close add up on the target the treadmill does not show yet.
    static constexpr uint32_t kQuickTapMs = 2000;
    // Failures in a row (no answer, refused) after which every request is
    // dropped. Granting control again does not end a run of failures.
    static constexpr int kMaxFailures = 3;
    // After a pause or stop no start goes for this long, unless the treadmill
    // says it is ready sooner (the W50 takes none for about 5-6 s).
    static constexpr uint32_t kNotReadyMs = 7000;
    // With a treadmill that confirms the starts it takes: a start it answered
    // but did not confirm this long after is sent again, while the tap that
    // asked for it is at most kStartRetryMs old. A start held back while the
    // treadmill is not ready waits as long. The W50 confirms one 0.2 s after.
    static constexpr uint32_t kStartTakenMs = 1200;
    static constexpr uint32_t kStartRetryMs = 10000;

    // For a treadmill that does not tell its ranges.
    static constexpr Range kDefaultSpeed{100, 2000, 10};
    static constexpr Range kDefaultIncline{0, 150, 10};

    // The treadmill connected with a control point; what it offers. Control
    // is asked for anew before the first command.
    void connected(const Features& f, const std::optional<Range>& speed, const std::optional<Range>& incline);
    // The link is gone: every request with it.
    void disconnected();

    bool ready() const { return ready_; }
    bool canSetSpeed() const { return ready_ && features_.speedTarget; }
    bool canSetIncline() const { return ready_ && features_.inclineTarget; }
    const Range& speedRange() const { return speedRange_; }
    const Range& inclineRange() const { return inclineRange_; }

    // The treadmill's latest values; `paused` from its status reports.
    void belt(float speedKmh, float inclinePct, bool paused);
    bool moving() const { return speed_ > 0; }
    // Paused: reported by the treadmill, or a pause from here it took.
    bool paused() const { return (paused_ || pauseAnswered_) && !moving(); }
    // The treadmill reported something (see TreadmillEvent).
    void treadmillEvent(TreadmillEvent e, uint32_t nowMs);
    // The treadmill is known to confirm every start it takes (the W50): an
    // unconfirmed start is sent again from the first one. Otherwise that
    // begins once it has confirmed one.
    void confirmsStarts() { confirmsStarts_ = true; }
    // It takes a start now: not in the while after a pause or stop. Modes,
    // steps and resume are offered only then.
    bool readyForStart(uint32_t nowMs) const;
    // A start is asked for, or answered and the belt not moving yet (the
    // treadmill counts down first).
    bool starting() const { return wantStart_ || startedMs_.has_value(); }

    // Requests. A mode starts the belt if it stands (or resumes it after a
    // pause), then sets its speed and incline. Start only starts it: the
    // treadmill's slowest, the incline as it is. Steps (+1 / -1) work while the
    // belt moves. Resume brings back the speed and incline from before the
    // pause (where the belt was heading, not its slowing down): the treadmill
    // itself starts again at its slowest. A refused stop is sent again.
    void mode(float kmh, float pct);
    void start();
    void stepSpeed(int steps, uint32_t nowMs);
    void stepIncline(int steps, uint32_t nowMs);
    void pause(uint32_t nowMs);
    void resume();
    void stop(uint32_t nowMs);

    // The command to write now, if any. It then waits for its answer.
    std::optional<Command> next(uint32_t nowMs);
    // The treadmill answered.
    void answer(const ControlAnswer& a, uint32_t nowMs);
    // Writing the command next() gave failed.
    void writeFailed();

    // Something waits to be sent or answered.
    bool busy() const { return pending() || inFlight_.has_value(); }

   private:
    struct InFlight {
        uint8_t op = 0;
        int value = 0;  // speed or incline target; 1 stop, 2 pause
        uint32_t sentMs = 0;
    };

    bool pending() const { return wantStop_ || wantPause_ || wantStart_ || wantSpeed_ || wantIncline_; }
    std::optional<Command> send(const Command& c, int value, uint32_t nowMs);
    int speedTarget(uint32_t nowMs, uint32_t followMs) const;
    int inclineTarget(uint32_t nowMs, uint32_t followMs) const;
    bool speedSettling(uint32_t nowMs) const;
    bool inclineSettling(uint32_t nowMs) const;
    void keepLast(uint32_t nowMs);
    void dropMotion();
    void fail();

    bool ready_ = false;
    Features features_;
    Range speedRange_ = kDefaultSpeed;
    Range inclineRange_ = kDefaultIncline;

    int speed_ = 0;    // 0.01 km/h
    int incline_ = 0;  // 0.1 %
    bool paused_ = false;
    // While the belt last moved: what a resume brings back. Held from a pause
    // or stop until the belt moves again, so the slowing down does not count.
    std::optional<int> lastSpeed_;
    std::optional<int> lastIncline_;
    bool holdLast_ = false;

    bool hasControl_ = false;
    int failures_ = 0;

    bool wantStop_ = false;
    bool wantPause_ = false;
    bool wantStart_ = false;
    std::optional<int> wantSpeed_;
    std::optional<int> wantIncline_;
    std::optional<uint32_t> startedMs_;  // a start was answered; the belt is due to move
    bool startTaken_ = false;            // ...and the treadmill showed it took it
    std::optional<uint32_t> startAskedMs_;  // the tap that asked for the start under way
    bool pauseAnswered_ = false;
    // Since a pause or stop, until the treadmill is ready again or kNotReadyMs.
    std::optional<uint32_t> notReadySince_;
    // The treadmill confirms the starts it takes; kept over reconnects.
    bool confirmsStarts_ = false;

    std::optional<InFlight> inFlight_;
    // The targets answered last, and whether the treadmill has got there.
    std::optional<int> sentSpeed_;
    uint32_t sentSpeedMs_ = 0;
    bool speedReached_ = false;
    std::optional<int> sentIncline_;
    uint32_t sentInclineMs_ = 0;
    bool inclineReached_ = false;
};

}  // namespace ftms
