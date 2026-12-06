// Bluetooth link to the treadmill: finds a device advertising the Fitness
// Machine Service, subscribes to Treadmill Data (and, when the treadmill has
// it, Fitness Machine Status) and reconnects on its own. When the treadmill
// has a Fitness Machine Control Point, it also takes commands from the screen
// (start, speed, incline, pause, stop), sent by loop().
#pragma once

#include <Arduino.h>

#include <array>

#include "ble_link.h"
#include "ftms.h"
#include "ftms_control.h"

class TreadmillLink {
   public:
    // Plain data only: copied under a spinlock between the NimBLE task and loop().
    struct Snapshot {
        bool connected = false;
        bool hasData = false;       // at least one notification since boot
        uint32_t lastNotifyMs = 0;  // millis() of the last notification
        ftms::TreadmillState state;
        // Stops the treadmill reported since boot (stop pressed or safety key
        // pulled); it grows by one per stop.
        uint32_t stopCount = 0;
        // The treadmill reported a pause, and no start or stop since.
        bool paused = false;
    };

    // Connects to the first one found. Scanning and reconnects run from
    // BleLink::loopAll(). The remote drives a treadmill it was tested on (see
    // ftms::remoteTestedOn) and, with `remoteOnOtherTreadmills`, any other one.
    void begin(bool remoteOnOtherTreadmills);
    Snapshot snapshot();
    bool connected() const { return link_.connected(); }
    // Neither connected nor heard advertising for this long (asleep, or out of
    // reach); counted from begin(), 0 while connected.
    uint32_t silentMs() const { return link_.silentMs(); }
    // While on, the treadmill found is not connected to yet (BleLink::holdConnect()).
    void holdConnect(bool on) { link_.holdConnect(on); }

    // Call often from loop(): passes the treadmill's answers to the controller
    // and writes the command due, if any.
    void loop(uint32_t nowMs);
    // The screen's requests go here; loop() sends them. Use from loop() only.
    ftms::Controller& control() { return control_; }

   private:
    static constexpr size_t kMaxAnswers = 4;
    static constexpr size_t kMaxEvents = 8;

    void onNotify(const uint8_t* data, size_t len);
    void onStatus(const uint8_t* data, size_t len);
    void onControlAnswer(const uint8_t* data, size_t len);
    void onTraining(const uint8_t* data, size_t len);
    void addEvent(ftms::TreadmillEvent e);
    void setupControl(NimBLEClient* client);

    BleLink link_{"ble", 0x1826 /* Fitness Machine */, 0x2ACD /* Treadmill Data */};
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    Snapshot shared_;
    ftms::ZeroGlitchFilter glitchFilter_;  // used under mux_
    // The treadmill's answers to commands, from the NimBLE task to loop(); under mux_.
    std::array<ftms::ControlAnswer, kMaxAnswers> answers_{};
    size_t answerCount_ = 0;
    // What the treadmill reported about its state, the same way; under mux_.
    std::array<ftms::TreadmillEvent, kMaxEvents> events_{};
    size_t eventCount_ = 0;

    // loop() only
    ftms::Controller control_;
    NimBLERemoteCharacteristic* controlPoint_ = nullptr;  // null: no commands
    bool remoteOnOther_ = false;
};
