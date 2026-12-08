// The synthesizer: notes in time, at their pitch, within full scale, silent after.
#include <unity.h>

#include <cmath>
#include <cstdlib>
#include <vector>

#include "synth.h"

using synth::Env;
using synth::Note;
using synth::Synth;
using synth::Tune;
using synth::Wave;

namespace {

std::vector<int16_t> render(Synth& s, float seconds) {
    std::vector<int16_t> out(static_cast<size_t>(seconds * synth::kSampleRate));
    s.render(out.data(), out.size());
    return out;
}

int peak(const std::vector<int16_t>& v, size_t from, size_t to) {
    int p = 0;
    for (size_t i = from; i < to && i < v.size(); ++i) p = std::max(p, std::abs(static_cast<int>(v[i])));
    return p;
}

// Upward zero crossings per second over [from, to).
float pitch(const std::vector<int16_t>& v, size_t from, size_t to) {
    int n = 0;
    for (size_t i = from + 1; i < to; ++i) n += v[i - 1] < 0 && v[i] >= 0;
    return n * static_cast<float>(synth::kSampleRate) / static_cast<float>(to - from);
}

constexpr size_t ms(int m) { return static_cast<size_t>(m) * synth::kSampleRate / 1000; }

}  // namespace

void setUp() {}
void tearDown() {}

void test_midi_pitches() {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 440.0f, synth::midiHz(69));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 880.0f, synth::midiHz(81));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 261.63f, synth::midiHz(60));
}

void test_a_beep_sounds_at_its_pitch_and_level_then_stops() {
    Synth s;
    s.play({{0.0f, 1000.0f, 0.0f, 0.1f, 1.0f, Wave::Sine, Env::Tone}});
    TEST_ASSERT_TRUE(s.playing());
    const std::vector<int16_t> out = render(s, 0.2f);
    TEST_ASSERT_INT_WITHIN(60, static_cast<int>(synth::kAmplitude), peak(out, ms(20), ms(80)));
    TEST_ASSERT_FLOAT_WITHIN(30.0f, 1000.0f, pitch(out, ms(10), ms(90)));
    TEST_ASSERT_EQUAL(0, peak(out, ms(101), ms(200)));
    TEST_ASSERT_FALSE(s.playing());
}

void test_a_note_waits_for_its_start() {
    Synth s;
    s.play({{0.05f, 800.0f, 0.0f, 0.05f, 1.0f, Wave::Triangle, Env::Voice}});
    const std::vector<int16_t> out = render(s, 0.12f);
    TEST_ASSERT_EQUAL(0, peak(out, 0, ms(50)));
    TEST_ASSERT_TRUE(peak(out, ms(55), ms(95)) > 2000);
}

void test_a_slide_ends_at_its_pitch() {
    Synth s;
    s.play({{0.0f, 500.0f, 0.0f, 0.5f, 1.0f, Wave::Sine, Env::Tone},
            {0.5f, 500.0f, 2000.0f, 0.5f, 1.0f, Wave::Sine, Env::Tone}});
    const std::vector<int16_t> out = render(s, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(40.0f, 500.0f, pitch(out, ms(100), ms(400)));
    TEST_ASSERT_FLOAT_WITHIN(150.0f, 1900.0f, pitch(out, ms(940), ms(995)));
}

void test_a_struck_note_dies_away() {
    Synth s;
    s.play({{0.0f, 600.0f, 0.0f, 1.0f, 1.0f, Wave::Sine, Env::Bell}});
    const std::vector<int16_t> out = render(s, 1.0f);
    TEST_ASSERT_TRUE(peak(out, 0, ms(50)) > 5000);
    TEST_ASSERT_TRUE(peak(out, ms(900), ms(1000)) < 300);
}

void test_many_notes_stay_within_full_scale() {
    Tune loud;
    for (int i = 0; i < 12; ++i) loud.push_back({0.0f, 300.0f + 50.0f * i, 0.0f, 0.3f, 1.0f, Wave::Square, Env::Tone});
    Synth s;
    s.play(loud);
    const std::vector<int16_t> out = render(s, 0.3f);
    TEST_ASSERT_TRUE(peak(out, 0, out.size()) <= 32000);
}

void test_add_mixes_over_what_plays_and_play_replaces_it() {
    Synth s;
    s.play({{0.0f, 400.0f, 0.0f, 1.0f, 1.0f, Wave::Sine, Env::Tone}});
    render(s, 0.5f);
    s.add({{0.0f, 1200.0f, 0.0f, 0.1f, 1.0f, Wave::Sine, Env::Tone}});
    std::vector<int16_t> out = render(s, 0.1f);
    TEST_ASSERT_TRUE(peak(out, ms(20), ms(80)) > 8000);  // both at once
    s.play({{0.0f, 700.0f, 0.0f, 0.05f, 1.0f, Wave::Sine, Env::Tone}});
    out = render(s, 0.2f);
    TEST_ASSERT_EQUAL(0, peak(out, ms(60), ms(200)));  // the long note went with the play()
}

void test_length_is_the_last_end() {
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0f, synth::length({}));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 2.5f,
                             synth::length({{2.0f, 400.0f, 0.0f, 0.5f}, {0.0f, 400.0f, 0.0f, 1.0f}}));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_midi_pitches);
    RUN_TEST(test_a_beep_sounds_at_its_pitch_and_level_then_stops);
    RUN_TEST(test_a_note_waits_for_its_start);
    RUN_TEST(test_a_slide_ends_at_its_pitch);
    RUN_TEST(test_a_struck_note_dies_away);
    RUN_TEST(test_many_notes_stay_within_full_scale);
    RUN_TEST(test_add_mixes_over_what_plays_and_play_replaces_it);
    RUN_TEST(test_length_is_the_last_end);
    return UNITY_END();
}
