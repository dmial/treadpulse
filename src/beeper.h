// Short beeps on the onboard speaker, over whatever else plays (sound.h).
#pragma once

#include "sound.h"
#include "synth.h"

class Beeper {
   public:
    explicit Beeper(Sound& sound) : sound_(sound) {}

    void linkLost() { beep({tone(0.0f, 660, 0.15f), tone(0.23f, 660, 0.15f)}); }  // two low beeps
    void linkRestored() { beep({tone(0.0f, 1320, 0.1f)}); }                        // one short high beep

    // The pulse went over the base-walk ceiling (138): one longer middle beep.
    void pulseCeiling() { beep({tone(0.0f, 990, 0.25f)}); }
    // The pulse went over the interval line (156): two rising beeps.
    void pulseInterval() { beep({tone(0.0f, 990, 0.12f), tone(0.18f, 1480, 0.18f)}); }

   private:
    static synth::Note tone(float at, float hz, float dur) {
        return {at, hz, 0.0f, dur, 1.0f, synth::Wave::Sine, synth::Env::Tone};
    }
    void beep(const synth::Tune& t) { sound_.add(t); }

    Sound& sound_;
};
