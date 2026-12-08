// A small synthesizer for the speaker: a tune is a list of notes, mixed into
// 16-bit mono samples. The board plays it from a task of its own (sound.h), so
// a tune never holds up the screen or Bluetooth.
// Pure C++, no Arduino dependencies, so it can be unit-tested on the host.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace synth {

constexpr uint32_t kSampleRate = 16000;
// A note at loudness 1 peaks here: well below full scale, the speaker is loud.
constexpr float kAmplitude = 6000.0f;

enum class Wave : uint8_t { Sine, Triangle, Square };

// How a note's loudness moves:
//   Tone:  flat, with 5 ms ramps at both ends (a plain beep)
//   Voice: a quick rise settling to 70 %, a slow vibrato on long notes
//   Pad:   swells in, holds, fades out
//   Pluck: struck, then dying away (with a slide, also a chirp or a thud)
//   Bell:  struck and dying away, with a quiet overtone that makes it ring
enum class Env : uint8_t { Tone, Voice, Pad, Pluck, Bell };

struct Note {
    float at = 0.0f;     // start, seconds from the tune's start
    float hz = 440.0f;   // pitch at the start
    float hzEnd = 0.0f;  // slides to this pitch by the end; 0: stays
    float dur = 0.1f;    // seconds
    float vel = 1.0f;    // loudness, 1 = a plain beep
    Wave wave = Wave::Sine;
    Env env = Env::Tone;
};

using Tune = std::vector<Note>;

// The pitch of a MIDI note number (69 = A4 = 440 Hz).
float midiHz(float midiNote);

// Seconds until the last note of `tune` ends.
float length(const Tune& tune);

class Synth {
   public:
    // Starts `tune` now, ending whatever played.
    void play(const Tune& tune);
    // Adds `tune` to what plays, starting now: a beep over a tune.
    void add(const Tune& tune);
    void stop();
    // Something still sounds or is yet to start.
    bool playing() const { return !voices_.empty(); }
    // The next `n` samples; silence once everything ended.
    void render(int16_t* out, size_t n);

   private:
    struct Voice {
        Note note;
        uint32_t start = 0;  // in samples on the synth's clock
        uint32_t len = 0;
        float hz = 0.0f;     // now, sliding by `slide` each sample
        float slide = 1.0f;
        float phase = 0.0f;  // 0..1
        float phase2 = 0.0f;  // the bell's overtone
    };
    float sample(Voice& v, float t);

    std::vector<Voice> voices_;
    uint32_t now_ = 0;  // samples since the last play()
};

}  // namespace synth
