// The treadmill's own radio remote, through the board's Bluetooth: hears its
// presses and sends its Play to wake the treadmill and start the belt, and its
// Stop. Asleep (about 10 minutes after the last walk) the Merach W50 turns its
// Bluetooth (FTMS) off, so the FTMS link cannot start it, but it still hears
// the remote (radio_remote.h).
//
// Every press heard and every press sent goes to the log as "[radio]". It can
// send only after hearing the remote once, now or before a restart (it is kept
// in flash): then it sends from the remote's own address, in the remote's own
// advertisement, with the next press counter. From the board's own address the
// W50 did not wake (4 tries); from the remote's it did (2026-12-06). Its Play
// is the remote press after which the treadmill woke, once it has seen one;
// until then Play as recorded.
#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <array>

#include "radio_remote.h"

class RadioRemoteLink {
   public:
    // Loads the remote heard last (flash) and listens to the shared scanner
    // (BleLink); call before the first BleLink::begin().
    void begin();
    // Call often from loop(): logs the presses heard, sends the ones asked for.
    // treadmillUp: the treadmill is connected (for which press woke it).
    void loop(bool treadmillUp, uint32_t nowMs);

    // The remote was heard at least once: its presses can be sent.
    bool known() const { return known_; }
    // What a press is for. Wake and Start both send Play (the press that woke
    // the treadmill before, once one was seen); Stop sends Stop.
    enum class Press : uint8_t { Wake, Start, Stop };
    // Sent from loop(), each for kBurstMs, one after another. A Stop drops a
    // Start still waiting to go.
    void press(Press p);
    // A press waits to go, or is on the air.
    bool sending() const;
    // The treadmill did not come up after a wake: a press kept from the
    // remote is dropped, so the next wake sends the recorded Play.
    void wakeFailed();

   private:
    static constexpr size_t kMaxAdvert = 31;

    struct Heard {
        uint8_t address[6] = {};  // as the stack keeps it: least significant byte first
        uint8_t addressType = 0;  // 0 public, 1 random
        uint8_t advertType = 0;   // BLE_HCI_ADV_TYPE_*
        int8_t rssi = 0;
        uint8_t advert[kMaxAdvert] = {};  // the raw advertisement, AD structures
        uint8_t advertLen = 0;
        radioremote::Packet packet;
    };

    void onAdvert(const NimBLEAdvertisedDevice* dev);  // NimBLE host task
    void logPress(const Heard& h);
    void send(Press p);
    void load();
    void save();

    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    // From the host task to loop(), one entry per press (not per advert).
    std::array<Heard, 4> queue_{};
    size_t queued_ = 0;
    radioremote::Packet lastQueued_;  // host task only: the adverts of one press are alike

    bool known_ = false;
    Heard remote_;  // the press heard last: its address and advertisement
    // The counter of the press heard or sent last; a Play goes with the next one.
    uint8_t counter_ = 0;
    bool advertLogged_ = false;  // the raw advertisement goes to the log once per boot
    // The press that woke the treadmill, repeated to wake it (kept in flash).
    bool wakeKnown_ = false;
    radioremote::Packet wakePacket_;
    // The last press heard while the treadmill was away.
    bool hasCandidate_ = false;
    radioremote::Packet candidate_;
    uint32_t candidateMs_ = 0;
    bool wasUp_ = false;
    // Presses waiting to go, oldest first (loop() only).
    std::array<Press, 4> presses_{};
    size_t pressCount_ = 0;
};
