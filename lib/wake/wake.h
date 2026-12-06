// Waking the treadmill for a tap on the screen's remote, and starting its belt.
//
// Asleep, the Merach W50 has its Bluetooth (FTMS) off and hears only its own
// radio remote: Play wakes it, and a second Play starts the belt, as with the
// remote in hand. Bluetooth comes up only seconds later (found 2 s after the
// waking Play, taking commands after 5-6 s on 2026-12-06), so the belt is
// started by radio, and Bluetooth then only sets the mode's speed and incline.
// A radio start that did not take is made up for over Bluetooth, as before.
//
// Play starts a standing belt but pauses a moving one, so it goes only to a
// treadmill gone quiet (the caller checks) and only before Bluetooth is up.
// No Arduino dependencies: tested on the computer (env:native).
#pragma once

#include <cstdint>
#include <optional>

namespace wake {

class WakeStart {
   public:
    // From the waking Play to the starting one: the treadmill takes a start
    // only once awake.
    static constexpr uint32_t kRadioStartAfterMs = 2500;
    // From the starting Play until the belt moves at the latest (the W50 counts
    // down about 3.3 s). Until then a standing belt may still set off, and gets
    // no start over Bluetooth.
    static constexpr uint32_t kRadioStartTakesMs = 6000;
    // Not taking commands this long after the tap: the tap is dropped.
    static constexpr uint32_t kGiveUpMs = 40000;

    // What it asks for; the caller carries it out.
    class Actions {
       public:
        virtual ~Actions() = default;
        // The radio remote's Play: `start` false wakes the treadmill, true starts its belt.
        virtual void radioPlay(bool start) = 0;
        // The radio remote's Stop.
        virtual void radioStop() = 0;
        // The treadmill takes commands: the tap goes to it over Bluetooth. With
        // the belt moving (the radio start took) a mode has only its speed and
        // incline left to set, and a plain start is done.
        virtual void overBluetooth(std::optional<int> mode, bool beltMoving) = 0;
        // Not taking commands within kGiveUpMs: the tap is dropped.
        virtual void gaveUp() = 0;
    };

    // A mode (its index) or a plain start (nullopt) tapped while the treadmill
    // sleeps. The first wakes it; another before it takes commands replaces
    // the one waiting: the last tap counts.
    void tap(std::optional<int> mode, uint32_t nowMs, Actions& a);
    // Stop tapped while waiting: nothing is started. A belt the radio start may
    // have set off is stopped by radio while Bluetooth is not up (`linkReady`
    // false); with it up, the caller stops it over Bluetooth as usual.
    void cancel(bool linkReady, Actions& a);
    // Call often. `linkReady`: the treadmill takes commands; `beltMoving`: its belt moves.
    void loop(uint32_t nowMs, bool linkReady, bool beltMoving, Actions& a);

    // A tap waits for the treadmill.
    bool active() const { return active_; }
    // The tap waiting, or the last one: a mode's index, or nullopt for a plain start.
    std::optional<int> mode() const { return mode_; }
    // When the first tap came, the one that woke the treadmill.
    uint32_t tapMs() const { return tapMs_; }
    // The radio start is still to go out. Meanwhile the caller holds back the
    // Bluetooth connect: it holds loop() up for seconds, and the start would
    // wait behind it. On 2026-12-06 the treadmill was found 1-2 s after the
    // waking Play, its connect ran past the start's time, and Bluetooth
    // started the belt instead, seconds later.
    bool radioStartPending() const { return active_ && !radioStartMs_; }

   private:
    bool active_ = false;
    std::optional<int> mode_;
    uint32_t tapMs_ = 0;
    std::optional<uint32_t> radioStartMs_;
};

}  // namespace wake
