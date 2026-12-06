#include "treadmill_link.h"

#include "board_log.h"

namespace {

constexpr uint16_t kFitnessMachine = 0x1826;
constexpr uint16_t kFeature = 0x2ACC;
constexpr uint16_t kSpeedRange = 0x2AD4;
constexpr uint16_t kInclineRange = 0x2AD5;
constexpr uint16_t kControlPoint = 0x2AD9;

// A characteristic's value, empty when the service lacks it or it cannot be read.
NimBLEAttValue readValue(NimBLERemoteService* service, uint16_t uuid) {
    NimBLERemoteCharacteristic* c = service->getCharacteristic(NimBLEUUID(uuid));
    return c && c->canRead() ? c->readValue() : NimBLEAttValue();
}

}  // namespace

void TreadmillLink::begin(bool remoteOnOtherTreadmills) {
    remoteOnOther_ = remoteOnOtherTreadmills;
    link_.listenAlso(0x2ADA /* Fitness Machine Status */,
                     [this](const uint8_t* data, size_t len) { onStatus(data, len); });
    // What the treadmill is doing (pre-workout, manual mode...): tells when it
    // takes a start again after a pause or stop.
    link_.listenAlso(0x2AD3 /* Training Status */,
                     [this](const uint8_t* data, size_t len) { onTraining(data, len); });
    link_.onConnect([this](NimBLEClient* client) { setupControl(client); });
    link_.begin([this](const uint8_t* data, size_t len) { onNotify(data, len); });
}

void TreadmillLink::onNotify(const uint8_t* data, size_t len) {
    auto parsed = ftms::parseTreadmillData(data, len);
    if (!parsed) return;
    const uint32_t now = millis();

    portENTER_CRITICAL(&mux_);
    // A held-back glitch still shows the link is alive.
    if (glitchFilter_.pass(shared_.state, *parsed, now)) shared_.state.merge(*parsed);
    shared_.hasData = true;
    shared_.lastNotifyMs = now;
    portEXIT_CRITICAL(&mux_);
}

void TreadmillLink::onStatus(const uint8_t* data, size_t len) {
    char text[40];
    boardlog::printf("[ble] status: %s\n", ftms::describeMachineStatus(data, len, text, sizeof(text)));
    if (const auto e = ftms::statusEvent(data, len)) addEvent(*e);
    const auto event = ftms::parseMachineStatus(data, len);
    if (!event || *event == ftms::MachineEvent::Other) return;
    const bool stopped = *event == ftms::MachineEvent::Stopped || *event == ftms::MachineEvent::SafetyStop;

    portENTER_CRITICAL(&mux_);
    if (stopped) ++shared_.stopCount;
    shared_.paused = *event == ftms::MachineEvent::Paused;
    portEXIT_CRITICAL(&mux_);
}

void TreadmillLink::onTraining(const uint8_t* data, size_t len) {
    char text[40];
    boardlog::printf("[ble] training: %s\n", ftms::describeTrainingStatus(data, len, text, sizeof(text)));
    if (const auto e = ftms::trainingEvent(data, len)) addEvent(*e);
}

void TreadmillLink::addEvent(ftms::TreadmillEvent e) {
    portENTER_CRITICAL(&mux_);
    if (eventCount_ < kMaxEvents) events_[eventCount_++] = e;
    portEXIT_CRITICAL(&mux_);
}

void TreadmillLink::onControlAnswer(const uint8_t* data, size_t len) {
    const auto answer = ftms::parseControlAnswer(data, len);
    if (!answer) return;
    portENTER_CRITICAL(&mux_);
    if (answerCount_ < kMaxAnswers) answers_[answerCount_++] = *answer;
    portEXIT_CRITICAL(&mux_);
}

TreadmillLink::Snapshot TreadmillLink::snapshot() {
    portENTER_CRITICAL(&mux_);
    Snapshot copy = shared_;
    portEXIT_CRITICAL(&mux_);
    copy.connected = link_.connected();
    return copy;
}

// On loop(), right after every connect.
void TreadmillLink::setupControl(NimBLEClient* client) {
    controlPoint_ = nullptr;
    control_.disconnected();
    portENTER_CRITICAL(&mux_);
    answerCount_ = 0;
    eventCount_ = 0;
    shared_.paused = false;  // the treadmill reports its state anew on subscribe
    portEXIT_CRITICAL(&mux_);

    const bool tested = ftms::remoteTestedOn(link_.deviceName().c_str());
    if (!tested && !remoteOnOther_) {
        boardlog::println("[ble] remote off: tested on the Merach W50 only (kRemoteOnOtherTreadmills)");
        return;
    }

    NimBLERemoteService* service = client->getService(NimBLEUUID(kFitnessMachine));
    NimBLERemoteCharacteristic* cp = service ? service->getCharacteristic(NimBLEUUID(kControlPoint)) : nullptr;
    const bool subscribed =
        cp && cp->canWrite() && cp->canIndicate() &&
        cp->subscribe(false /* indications */, [this](NimBLERemoteCharacteristic*, uint8_t* bytes, size_t len,
                                                    bool) { onControlAnswer(bytes, len); });
    if (!subscribed) {
        boardlog::println("[ble] no control point: the screen cannot drive the treadmill");
        return;
    }

    const NimBLEAttValue feature = readValue(service, kFeature);
    const NimBLEAttValue speed = readValue(service, kSpeedRange);
    const NimBLEAttValue incline = readValue(service, kInclineRange);
    // Without the feature characteristic only start, pause and stop are offered.
    const ftms::Features features = ftms::parseFeatures(feature.data(), feature.size()).value_or(ftms::Features{});
    control_.connected(features, ftms::parseSpeedRange(speed.data(), speed.size()),
                       ftms::parseInclineRange(incline.data(), incline.size()));
    if (tested) control_.confirmsStarts();
    controlPoint_ = cp;

    const ftms::Range& s = control_.speedRange();
    const ftms::Range& i = control_.inclineRange();
    boardlog::printf("[ble] control point: speed %s %.1f-%.1f km/h by %.1f, incline %s %.0f-%.0f %% by %.0f\n",
                     features.speedTarget ? "yes" : "no", s.min / 100.0, s.max / 100.0, s.step / 100.0,
                     features.inclineTarget ? "yes" : "no", i.min / 10.0, i.max / 10.0, i.step / 10.0);
}

void TreadmillLink::loop(uint32_t nowMs) {
    if (!link_.connected()) {
        if (control_.ready()) control_.disconnected();
        controlPoint_ = nullptr;
        return;
    }
    if (!controlPoint_) return;

    std::array<ftms::ControlAnswer, kMaxAnswers> answers;
    std::array<ftms::TreadmillEvent, kMaxEvents> events;
    portENTER_CRITICAL(&mux_);
    const size_t count = answerCount_;
    answers = answers_;
    answerCount_ = 0;
    const size_t eventCount = eventCount_;
    events = events_;
    eventCount_ = 0;
    const float speed = shared_.state.speedKmh;
    const float incline = shared_.state.inclinePct;
    const bool paused = shared_.paused;
    portEXIT_CRITICAL(&mux_);

    control_.belt(speed, incline, paused);
    for (size_t i = 0; i < count; ++i) {
        const ftms::ControlAnswer& a = answers[i];
        if (a.result != ftms::kSuccess) {
            boardlog::printf("[ble] treadmill answered op 0x%02x: %s\n", a.op, ftms::resultName(a.result));
        }
        control_.answer(a, nowMs);
    }
    // After the answers: "started" comes after the answer to the start it follows.
    for (size_t i = 0; i < eventCount; ++i) control_.treadmillEvent(events[i], nowMs);

    const std::optional<ftms::Command> cmd = control_.next(nowMs);
    if (!cmd) return;
    char text[40];
    boardlog::printf("[ble] -> %s\n", ftms::describe(*cmd, text, sizeof(text)));
    if (!controlPoint_->writeValue(cmd->bytes, cmd->len, true)) {
        boardlog::println("[ble] control point write failed");
        control_.writeFailed();
    }
}
