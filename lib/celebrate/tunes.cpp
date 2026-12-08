#include "tunes.h"

#include <cstdint>
#include <initializer_list>
#include <utility>

namespace celebrate {

namespace {

using synth::Env;
using synth::Note;
using synth::Tune;
using synth::Wave;

// Notes laid end to end: {MIDI note (0 a rest), beats}, `beat` seconds a beat;
// each sounds `gap` of its beats.
void line(Tune& t, std::initializer_list<std::pair<int, float>> notes, float beat, float at, Wave w,
          float vel = 1.0f, Env env = Env::Voice, float gap = 0.9f) {
    for (const auto& [m, beats] : notes) {
        if (m > 0) t.push_back({at, synth::midiHz(static_cast<float>(m)), 0.0f, beats * beat * gap, vel, w, env});
        at += beats * beat;
    }
}

void note(Tune& t, float at, float midi, float dur, float vel, Wave w, Env env) {
    t.push_back({at, synth::midiHz(midi), 0.0f, dur, vel, w, env});
}

void slide(Tune& t, float at, float hz, float hzEnd, float dur, float vel, Wave w) {
    t.push_back({at, hz, hzEnd, dur, vel, w, Env::Pluck});
}

// A bird: `n` quick chirps sliding up or down, the same every time for a seed.
void birds(Tune& t, float at, int n, uint32_t seed) {
    uint64_t s = seed;
    auto rnd = [&s] { return static_cast<float>(s = s * 16807 % 2147483647) / 2147483647.0f; };
    for (int k = 0; k < n; ++k) {
        const float hz = 2700.0f + rnd() * 1300.0f;
        const bool up = rnd() > 0.5f;
        slide(t, at, hz, up ? hz * 1.35f : hz * 0.72f, 0.06f + rnd() * 0.05f, 0.35f, Wave::Sine);
        at += 0.09f + rnd() * 0.05f;
    }
}

Tune gameDayStart() {
    Tune t;
    for (float at = 0.3f; at < 1.6f; at += 0.24f) slide(t, at, 220.0f, 150.0f, 0.035f, 0.35f, Wave::Square);
    slide(t, 1.7f, 330.0f, 990.0f, 0.18f, 0.5f, Wave::Square);  // the jump
    line(t, {{79, 1}, {83, 1}, {86, 1}, {91, 2}, {0, 0.6f}, {88, 1.2f}, {90, 1.2f}, {91, 5}}, 0.08f, 2.0f,
         Wave::Square);
    line(t, {{67, 3}, {74, 3}, {67, 6}}, 0.12f, 2.0f, Wave::Triangle, 0.8f);
    return t;
}

Tune gameGoal() {
    Tune t;
    slide(t, 0.2f, 900.0f, 300.0f, 0.25f, 0.35f, Wave::Square);  // LEVEL COMPLETE drops in
    for (float at = 1.3f; at < 2.4f; at += 0.045f) note(t, at, 93, 0.02f, 0.25f, Wave::Square, Env::Pluck);  // minutes
    for (float at = 2.5f; at < 3.4f; at += 0.04f) note(t, at, 96, 0.02f, 0.25f, Wave::Square, Env::Pluck);   // steps
    note(t, 3.6f, 88, 0.25f, 0.6f, Wave::Square, Env::Pluck);  // three stars
    note(t, 3.9f, 91, 0.25f, 0.6f, Wave::Square, Env::Pluck);
    note(t, 4.2f, 96, 0.25f, 0.6f, Wave::Square, Env::Pluck);
    line(t, {{84, 1}, {79, 1}, {84, 1}, {88, 1}, {91, 3}, {88, 1}, {91, 7}}, 0.1f, 4.45f, Wave::Square);
    line(t, {{60, 4}, {55, 4}, {60, 7}}, 0.1f, 4.45f, Wave::Triangle, 0.8f);
    return t;
}

Tune gardenDayStart() {
    Tune t;
    birds(t, 0.2f, 3, 1);
    birds(t, 0.9f, 2, 2);
    birds(t, 2.3f, 4, 3);
    birds(t, 3.4f, 2, 4);
    note(t, 1.4f, 88, 0.6f, 0.5f, Wave::Triangle, Env::Pluck);  // the seed lands
    note(t, 1.8f, 83, 1.4f, 0.45f, Wave::Sine, Env::Bell);      // and sprouts
    note(t, 2.0f, 88, 1.6f, 0.4f, Wave::Sine, Env::Bell);
    return t;
}

Tune gardenGoal() {
    Tune t;
    float at = 0.8f;
    for (int m : {72, 76, 79, 84, 88, 91, 96}) {  // a harp up while the flower grows
        note(t, at, static_cast<float>(m), 0.9f, 0.7f, Wave::Triangle, Env::Pluck);
        at += 0.27f;
    }
    for (int m : {84, 88, 91}) note(t, 2.7f, static_cast<float>(m), 2.4f, 0.5f, Wave::Sine, Env::Bell);  // it opens
    note(t, 2.7f, 96, 2.6f, 0.45f, Wave::Sine, Env::Bell);
    birds(t, 3.4f, 3, 7);
    birds(t, 4.3f, 4, 8);
    return t;
}

}  // namespace

synth::Tune tune(Theme theme, Moment moment) {
    if (theme == Theme::Game) return moment == Moment::DayStart ? gameDayStart() : gameGoal();
    return moment == Moment::DayStart ? gardenDayStart() : gardenGoal();
}

float showSeconds(Theme theme, Moment moment) {
    if (theme == Theme::Game) return moment == Moment::DayStart ? 4.8f : 7.0f;
    return moment == Moment::DayStart ? 5.2f : 7.5f;
}

}  // namespace celebrate
