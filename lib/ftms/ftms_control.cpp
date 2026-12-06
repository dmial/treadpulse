#include "ftms_control.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ftms {

namespace {

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
int16_t s16(const uint8_t* p) { return static_cast<int16_t>(u16(p)); }
uint32_t u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

// Target Setting Features bits (FTMS v1.0, 4.3.1.2).
constexpr uint32_t kSpeedTargetBit = 1u << 0;
constexpr uint32_t kInclineTargetBit = 1u << 1;

constexpr uint8_t kStopParam = 0x01, kPauseParam = 0x02;

Command make(uint8_t op) {
    Command c;
    c.bytes[0] = op;
    c.len = 1;
    return c;
}

Command make(uint8_t op, int value) {
    Command c;
    const uint16_t v = static_cast<uint16_t>(static_cast<int16_t>(value));
    c.bytes[0] = op;
    c.bytes[1] = static_cast<uint8_t>(v & 0xff);
    c.bytes[2] = static_cast<uint8_t>(v >> 8);
    c.len = 3;
    return c;
}

Command makeStopOrPause(uint8_t param) {
    Command c;
    c.bytes[0] = kStopOrPause;
    c.bytes[1] = param;
    c.len = 2;
    return c;
}

}  // namespace

int Range::clamp(int v) const {
    const int s = std::max(step, 1);
    // On the grid from min: 3.7 stays 3.7 for a range from 1.0 in steps of 0.1.
    const long k = std::lround(static_cast<double>(v - min) / s);
    v = min + static_cast<int>(k) * s;
    return std::min(std::max(v, min), max);
}

std::optional<Features> parseFeatures(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 8) return std::nullopt;
    const uint32_t targets = u32(data + 4);
    Features f;
    f.speedTarget = (targets & kSpeedTargetBit) != 0;
    f.inclineTarget = (targets & kInclineTargetBit) != 0;
    return f;
}

std::optional<Range> parseSpeedRange(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 6) return std::nullopt;
    Range r{u16(data), u16(data + 2), u16(data + 4)};
    if (r.max < r.min || r.step <= 0) return std::nullopt;
    return r;
}

std::optional<Range> parseInclineRange(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 6) return std::nullopt;
    Range r{s16(data), s16(data + 2), u16(data + 4)};
    if (r.max < r.min || r.step <= 0) return std::nullopt;
    return r;
}

std::optional<ControlAnswer> parseControlAnswer(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 3 || data[0] != kAnswerCode) return std::nullopt;
    return ControlAnswer{data[1], data[2]};
}

Command requestControl() { return make(kRequestControl); }
Command start() { return make(kStart); }
Command stop() { return makeStopOrPause(kStopParam); }
Command pause() { return makeStopOrPause(kPauseParam); }
Command setSpeed(int centiKmh) { return make(kSetSpeed, centiKmh); }
Command setIncline(int deciPct) { return make(kSetIncline, deciPct); }

const char* describe(const Command& c, char* buf, size_t size) {
    const int v = c.len >= 3 ? s16(c.bytes + 1) : 0;
    switch (c.op()) {
        case kRequestControl:
            snprintf(buf, size, "request control");
            break;
        case kSetSpeed:
            snprintf(buf, size, "set speed %.2f km/h", u16(c.bytes + 1) / 100.0);
            break;
        case kSetIncline:
            snprintf(buf, size, "set incline %.1f %%", v / 10.0);
            break;
        case kStart:
            snprintf(buf, size, "start");
            break;
        case kStopOrPause:
            snprintf(buf, size, "%s", c.len >= 2 && c.bytes[1] == kPauseParam ? "pause" : "stop");
            break;
        default:
            snprintf(buf, size, "op 0x%02x", c.op());
            break;
    }
    return buf;
}

const char* resultName(uint8_t result) {
    switch (result) {
        case kSuccess:
            return "success";
        case kNotSupported:
            return "not supported";
        case kInvalidParameter:
            return "invalid parameter";
        case kFailed:
            return "failed";
        case kNotPermitted:
            return "not permitted";
        default:
            return "unknown result";
    }
}

std::optional<TreadmillEvent> trainingEvent(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 2) return std::nullopt;
    switch (data[1]) {
        case 0x0F:
            return TreadmillEvent::WorkoutOver;
        case 0x0D:
            return TreadmillEvent::Ready;
        case 0x0E:
            return TreadmillEvent::StartTaken;
        default:
            return std::nullopt;
    }
}

std::optional<TreadmillEvent> statusEvent(const uint8_t* data, size_t len) {
    if (data == nullptr || len < 1 || data[0] != 0x04) return std::nullopt;
    return TreadmillEvent::StartTaken;
}

bool remoteTestedOn(const char* deviceName) {
    static constexpr char kMerachW50[] = "MRK-T25-";
    return deviceName != nullptr && std::strncmp(deviceName, kMerachW50, sizeof(kMerachW50) - 1) == 0;
}

// ---------------------------------------------------------------- Controller

void Controller::connected(const Features& f, const std::optional<Range>& speed,
                           const std::optional<Range>& incline) {
    disconnected();
    ready_ = true;
    features_ = f;
    speedRange_ = speed.value_or(kDefaultSpeed);
    inclineRange_ = incline.value_or(kDefaultIncline);
}

void Controller::disconnected() {
    ready_ = false;
    hasControl_ = false;
    failures_ = 0;
    wantStop_ = wantPause_ = wantStart_ = false;
    wantSpeed_.reset();
    wantIncline_.reset();
    startedMs_.reset();
    startTaken_ = false;
    startAskedMs_.reset();
    pauseAnswered_ = false;
    notReadySince_.reset();
    inFlight_.reset();
    sentSpeed_.reset();
    sentIncline_.reset();
}

void Controller::treadmillEvent(TreadmillEvent e, uint32_t nowMs) {
    switch (e) {
        case TreadmillEvent::WorkoutOver:
            notReadySince_ = nowMs;
            break;
        case TreadmillEvent::Ready:
            notReadySince_.reset();
            break;
        case TreadmillEvent::StartTaken:
            if (startedMs_ || (inFlight_ && inFlight_->op == kStart)) {
                startTaken_ = true;
                confirmsStarts_ = true;
            }
            break;
    }
}

bool Controller::readyForStart(uint32_t nowMs) const {
    return !notReadySince_ || nowMs - *notReadySince_ >= kNotReadyMs;
}

void Controller::belt(float speedKmh, float inclinePct, bool paused) {
    const bool wasMoving = moving();
    const bool pauseReported = paused && !paused_;
    // Reported paused, then no longer (stopped: the W50 ends a pause after 2 min).
    if (paused_ && !paused) pauseAnswered_ = false;
    speed_ = static_cast<int>(std::lround(speedKmh * 100.0f));
    incline_ = static_cast<int>(std::lround(inclinePct * 10.0f));
    paused_ = paused;
    if (sentSpeed_ && speed_ == *sentSpeed_) speedReached_ = true;
    if (sentIncline_ && incline_ == *sentIncline_) inclineReached_ = true;
    // A pause from the treadmill's own remote: its slowing down does not count.
    if (pauseReported) holdLast_ = true;
    if (!moving()) return;
    startedMs_.reset();
    startAskedMs_.reset();
    if (!wasMoving) {  // moving again
        holdLast_ = false;
        pauseAnswered_ = false;
    }
    if (!holdLast_) {
        lastSpeed_ = speed_;
        lastIncline_ = incline_;
    }
}

void Controller::mode(float kmh, float pct) {
    if (!ready_) return;
    wantStop_ = wantPause_ = false;
    // A second tap during the countdown asks for no second start.
    if (!moving() && !startedMs_) wantStart_ = true;
    if (features_.speedTarget) wantSpeed_ = speedRange_.clamp(static_cast<int>(std::lround(kmh * 100.0f)));
    if (features_.inclineTarget) {
        wantIncline_ = inclineRange_.clamp(static_cast<int>(std::lround(pct * 10.0f)));
    }
}

void Controller::start() {
    if (!ready_ || moving()) return;
    wantStop_ = wantPause_ = false;
    if (!startedMs_) wantStart_ = true;  // none twice during the countdown
}

void Controller::stepSpeed(int steps, uint32_t nowMs) {
    if (!canSetSpeed() || !moving()) return;
    wantSpeed_ = speedRange_.clamp(speedTarget(nowMs, kQuickTapMs) + steps * speedRange_.step);
}

void Controller::stepIncline(int steps, uint32_t nowMs) {
    if (!canSetIncline() || !moving()) return;
    wantIncline_ = inclineRange_.clamp(inclineTarget(nowMs, kQuickTapMs) + steps * inclineRange_.step);
}

void Controller::pause(uint32_t nowMs) {
    if (!ready_ || !moving()) return;
    keepLast(nowMs);
    dropMotion();
    wantStop_ = false;
    wantPause_ = true;
    notReadySince_ = nowMs;
}

void Controller::resume() {
    if (!ready_ || moving()) return;
    wantStop_ = wantPause_ = false;
    wantStart_ = true;
    if (features_.speedTarget && lastSpeed_) wantSpeed_ = speedRange_.clamp(*lastSpeed_);
    if (features_.inclineTarget && lastIncline_) wantIncline_ = inclineRange_.clamp(*lastIncline_);
}

void Controller::stop(uint32_t nowMs) {
    if (!ready_) return;
    if (moving()) keepLast(nowMs);
    dropMotion();
    wantPause_ = false;
    wantStop_ = true;
    pauseAnswered_ = false;
    notReadySince_ = nowMs;
}

std::optional<Command> Controller::next(uint32_t nowMs) {
    if (!ready_) return std::nullopt;
    if (inFlight_) {
        if (nowMs - inFlight_->sentMs < kAnswerTimeoutMs) return std::nullopt;
        inFlight_.reset();  // no answer: sent again, up to kMaxFailures
        fail();
    }
    // A start answered long ago that never moved the belt is over.
    if (startedMs_ && !moving() && nowMs - *startedMs_ >= kStartTimeoutMs) startedMs_.reset();
    // Answered with no sign of being taken (the W50 does that while not ready):
    // sent again while the tap is recent, else given up.
    if (startedMs_ && !moving() && confirmsStarts_ && !startTaken_ && nowMs - *startedMs_ >= kStartTakenMs) {
        startedMs_.reset();
        if (startAskedMs_ && nowMs - *startAskedMs_ < kStartRetryMs) {
            wantStart_ = true;
        } else {
            dropMotion();
        }
    }
    if (!wantStart_ && !startedMs_) startAskedMs_.reset();
    if (wantStart_ && !startAskedMs_) startAskedMs_ = nowMs;
    // Speed and incline need the belt moving. They wait while a start is on
    // its way; with the belt standing for any other reason they are dropped.
    if ((wantSpeed_ || wantIncline_) && !moving()) {
        const bool starting = wantStart_ || startedMs_;
        if (!starting) {
            wantSpeed_.reset();
            wantIncline_.reset();
        }
    }
    if (!pending()) return std::nullopt;

    if (!hasControl_) return send(ftms::requestControl(), 0, nowMs);
    if (wantStop_) return send(ftms::stop(), kStopParam, nowMs);
    if (wantPause_) return send(ftms::pause(), kPauseParam, nowMs);
    if (wantStart_) {
        if (readyForStart(nowMs)) {
            startTaken_ = false;
            return send(ftms::start(), 0, nowMs);
        }
        // Not ready yet: held while the tap is recent.
        if (nowMs - *startAskedMs_ >= kStartRetryMs) dropMotion();
        return std::nullopt;
    }
    if (!moving()) return std::nullopt;
    // One target at a time: the other kind waits until the treadmill shows the
    // last one (a new target of the same kind replaces it at once).
    if (wantSpeed_ && !inclineSettling(nowMs)) return send(setSpeed(*wantSpeed_), *wantSpeed_, nowMs);
    if (wantIncline_ && !speedSettling(nowMs)) return send(setIncline(*wantIncline_), *wantIncline_, nowMs);
    return std::nullopt;
}

std::optional<Command> Controller::send(const Command& c, int value, uint32_t nowMs) {
    inFlight_ = InFlight{c.op(), value, nowMs};
    return c;
}

void Controller::answer(const ControlAnswer& a, uint32_t nowMs) {
    if (!inFlight_ || a.op != inFlight_->op) return;  // late, or not ours
    const InFlight f = *inFlight_;
    inFlight_.reset();

    if (a.result == kSuccess) {
        // Control granted again after "not permitted" does not end a run of
        // failures: a treadmill that keeps refusing is given up on.
        if (f.op != kRequestControl) failures_ = 0;
        switch (f.op) {
            case kRequestControl:
                hasControl_ = true;
                break;
            case kStopOrPause:
                (f.value == kPauseParam ? wantPause_ : wantStop_) = false;
                pauseAnswered_ = f.value == kPauseParam;
                startedMs_.reset();
                break;
            case kStart:
                wantStart_ = false;
                startedMs_ = nowMs;
                break;
            case kSetSpeed:
                if (wantSpeed_ == f.value) wantSpeed_.reset();  // a newer target stays
                sentSpeed_ = f.value;
                sentSpeedMs_ = nowMs;
                speedReached_ = speed_ == f.value;
                break;
            case kSetIncline:
                if (wantIncline_ == f.value) wantIncline_.reset();
                sentIncline_ = f.value;
                sentInclineMs_ = nowMs;
                inclineReached_ = incline_ == f.value;
                break;
            default:
                break;
        }
        return;
    }

    if (a.result == kNotPermitted) {
        hasControl_ = false;  // asked for again, then the same command again
    } else {
        // Refused: drop this request, except a stop, which is sent again until
        // the failures run out. A refused start takes its speed and incline
        // with it, unless the belt moves anyway.
        switch (f.op) {
            case kStopOrPause:
                if (f.value == kPauseParam) wantPause_ = false;
                break;
            case kStart:
                wantStart_ = false;
                if (!moving()) dropMotion();
                break;
            case kSetSpeed:
                if (wantSpeed_ == f.value) wantSpeed_.reset();
                break;
            case kSetIncline:
                if (wantIncline_ == f.value) wantIncline_.reset();
                break;
            default:
                break;
        }
    }
    fail();
}

void Controller::writeFailed() {
    inFlight_.reset();
    hasControl_ = false;
    fail();
}

// Where the speed is heading: a target waiting or on its way, the one sent
// last if the treadmill does not show it yet and it is at most `followMs` old,
// otherwise the treadmill's own value.
int Controller::speedTarget(uint32_t nowMs, uint32_t followMs) const {
    if (wantSpeed_) return *wantSpeed_;
    if (inFlight_ && inFlight_->op == kSetSpeed) return inFlight_->value;
    if (sentSpeed_ && !speedReached_ && nowMs - sentSpeedMs_ < followMs) return *sentSpeed_;
    return speed_;
}

int Controller::inclineTarget(uint32_t nowMs, uint32_t followMs) const {
    if (wantIncline_) return *wantIncline_;
    if (inFlight_ && inFlight_->op == kSetIncline) return inFlight_->value;
    if (sentIncline_ && !inclineReached_ && nowMs - sentInclineMs_ < followMs) return *sentIncline_;
    return incline_;
}

bool Controller::speedSettling(uint32_t nowMs) const {
    if (inFlight_ && inFlight_->op == kSetSpeed) return true;
    return sentSpeed_ && !speedReached_ && nowMs - sentSpeedMs_ < kSettleMs;
}

bool Controller::inclineSettling(uint32_t nowMs) const {
    if (inFlight_ && inFlight_->op == kSetIncline) return true;
    return sentIncline_ && !inclineReached_ && nowMs - sentInclineMs_ < kSettleMs;
}

// Before a pause or stop: where the belt was heading is what a resume brings
// back, kept through the slowing down.
void Controller::keepLast(uint32_t nowMs) {
    lastSpeed_ = speedTarget(nowMs, kSettleMs);
    lastIncline_ = inclineTarget(nowMs, kSettleMs);
    holdLast_ = true;
}

void Controller::dropMotion() {
    wantStart_ = false;
    wantSpeed_.reset();
    wantIncline_.reset();
    startedMs_.reset();
    startAskedMs_.reset();
}

void Controller::fail() {
    if (++failures_ < kMaxFailures) return;
    // The treadmill keeps refusing or not answering: give up on everything.
    failures_ = 0;
    hasControl_ = false;
    wantStop_ = wantPause_ = false;
    dropMotion();
}

}  // namespace ftms
