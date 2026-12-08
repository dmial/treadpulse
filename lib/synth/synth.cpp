#include "synth.h"

#include <algorithm>
#include <cmath>

namespace synth {

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr float kDieAway = -6.90775528f;  // ln(0.001): down to a thousandth by the note's end
constexpr float kStrike = 0.004f;          // a struck note's rise
constexpr float kRamp = 0.005f;            // a beep's ends
constexpr float kSquareGain = 0.45f;       // a square sounds about as loud as a sine at this

float wave(Wave w, float phase) {
    switch (w) {
        case Wave::Triangle:
            return 1.0f - 4.0f * std::fabs(phase - 0.5f);
        case Wave::Square:
            return phase < 0.5f ? kSquareGain : -kSquareGain;
        case Wave::Sine:
            break;
    }
    return std::sin(kTwoPi * phase);
}

// Loudness 0..1 of a note `t` seconds in.
float envelope(Env env, float t, float dur) {
    switch (env) {
        case Env::Tone:
            return std::min({1.0f, t / kRamp, (dur - t) / kRamp});
        case Env::Voice: {
            const float rise = 0.012f, settle = 0.1f;
            const float level = t < rise ? t / rise : t < settle ? 1.0f - 0.3f * (t - rise) / (settle - rise) : 0.7f;
            const float release = std::min(0.06f, dur * 0.3f);
            return level * std::min(1.0f, (dur - t) / release);
        }
        case Env::Pad: {
            const float rise = std::min(0.5f, dur * 0.3f), hold = dur * 0.6f;
            if (t < rise) return t / rise;
            if (t < hold) return 1.0f;
            return (dur - t) / (dur - hold);
        }
        case Env::Pluck:
        case Env::Bell:
            if (t < kStrike) return t / kStrike;
            return std::exp(kDieAway * (t - kStrike) / std::max(0.001f, dur - kStrike));
    }
    return 0.0f;
}

}  // namespace

float midiHz(float m) { return 440.0f * std::pow(2.0f, (m - 69.0f) / 12.0f); }

float length(const Tune& tune) {
    float end = 0.0f;
    for (const Note& n : tune) end = std::max(end, n.at + n.dur);
    return end;
}

void Synth::play(const Tune& tune) {
    voices_.clear();
    now_ = 0;
    add(tune);
}

void Synth::add(const Tune& tune) {
    for (const Note& n : tune) {
        if (n.dur <= 0.0f || n.hz <= 0.0f) continue;
        Voice v;
        v.note = n;
        v.start = now_ + static_cast<uint32_t>(std::max(0.0f, n.at) * kSampleRate);
        v.len = std::max<uint32_t>(1, static_cast<uint32_t>(n.dur * kSampleRate));
        v.hz = n.hz;
        if (n.hzEnd > 0.0f) v.slide = std::pow(n.hzEnd / n.hz, 1.0f / static_cast<float>(v.len));
        voices_.push_back(v);
    }
}

void Synth::stop() { voices_.clear(); }

float Synth::sample(Voice& v, float t) {
    const Note& n = v.note;
    float hz = v.hz;
    v.hz *= v.slide;
    // A slow vibrato on a long sung note, as a flute would.
    if (n.env == Env::Voice && n.dur > 0.5f && t > 0.2f) hz *= 1.0f + 0.004f * std::sin(kTwoPi * 5.0f * (t - 0.2f));
    v.phase += hz / kSampleRate;
    v.phase -= std::floor(v.phase);
    float s = wave(n.wave, v.phase) * envelope(n.env, t, n.dur);
    if (n.env == Env::Bell) {
        v.phase2 += hz * 2.76f / kSampleRate;
        v.phase2 -= std::floor(v.phase2);
        s += 0.25f * std::sin(kTwoPi * v.phase2) * std::exp(kDieAway * t / (0.4f * n.dur));
    }
    return s * n.vel;
}

void Synth::render(int16_t* out, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        float sum = 0.0f;
        for (Voice& v : voices_) {
            if (now_ < v.start || now_ >= v.start + v.len) continue;
            sum += sample(v, static_cast<float>(now_ - v.start) / kSampleRate);
        }
        const float x = std::max(-32000.0f, std::min(32000.0f, sum * kAmplitude));
        out[i] = static_cast<int16_t>(x);
        ++now_;
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                 [this](const Voice& v) { return now_ >= v.start + v.len; }),
                  voices_.end());
}

}  // namespace synth
