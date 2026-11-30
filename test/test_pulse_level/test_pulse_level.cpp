// The pulse level over the last minutes: average and the band from lowest to highest.
#include <unity.h>

#include <vector>

#include "pulse_level.h"

void test_mean_and_band_of_steady_pulse() {
    // 120..130 once each: the band spans all of it.
    std::vector<float> s;
    for (int b = 120; b <= 130; ++b) s.push_back(static_cast<float>(b));
    const pulse::Level l = pulse::levelOf(s, 0, static_cast<int>(s.size()), 1);
    TEST_ASSERT_TRUE(l.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 125.0f, l.mean);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 120.0f, l.low);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 130.0f, l.high);
}

void test_band_goes_by_value_not_order() {
    const std::vector<float> s = {131, 124, 140, 118, 126};
    const pulse::Level l = pulse::levelOf(s, 0, 5, 1);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 118.0f, l.low);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 140.0f, l.high);
}

// The band frames the line: one sample out of 30 still reaches its edge.
void test_short_spike_reaches_the_band_edge() {
    std::vector<float> s(30, 128.0f);
    s[10] = 150.0f;
    const pulse::Level l = pulse::levelOf(s, 0, 30, 1);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 150.0f, l.high);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 128.0f, l.low);
}

// Gaps are no pulse, not a pulse of 0: they never pull the band's bottom down.
void test_gaps_stay_out_of_the_band() {
    const std::vector<float> s = {0, 120, 0, 0, 130, 0};
    const pulse::Level l = pulse::levelOf(s, 0, 6, 1);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 120.0f, l.low);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 130.0f, l.high);
}

void test_gaps_without_pulse_are_skipped() {
    const std::vector<float> s = {0, 120, 0, 0, 130, 0};
    const pulse::Level l = pulse::levelOf(s, 0, 6, 1);
    TEST_ASSERT_TRUE(l.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 125.0f, l.mean);
}

void test_only_the_range_counts() {
    const std::vector<float> s = {90, 90, 90, 130, 132, 134};
    const pulse::Level l = pulse::levelOf(s, 3, 6, 1);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 132.0f, l.mean);
}

void test_range_is_clamped() {
    const std::vector<float> s = {130, 134};
    const pulse::Level l = pulse::levelOf(s, -5, 99, 1);
    TEST_ASSERT_TRUE(l.valid);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 132.0f, l.mean);
}

void test_too_little_pulse_is_not_valid() {
    const std::vector<float> s = {0, 0, 128, 0, 129};
    TEST_ASSERT_FALSE(pulse::levelOf(s, 0, 5, 3).valid);
    TEST_ASSERT_TRUE(pulse::levelOf(s, 0, 5, 2).valid);
}

void test_no_pulse_is_never_valid() {
    const std::vector<float> s = {0, 0, 0};
    TEST_ASSERT_FALSE(pulse::levelOf(s, 0, 3, 0).valid);
    TEST_ASSERT_FALSE(pulse::levelOf({}, 0, 0, 0).valid);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_mean_and_band_of_steady_pulse);
    RUN_TEST(test_band_goes_by_value_not_order);
    RUN_TEST(test_short_spike_reaches_the_band_edge);
    RUN_TEST(test_gaps_stay_out_of_the_band);
    RUN_TEST(test_gaps_without_pulse_are_skipped);
    RUN_TEST(test_only_the_range_counts);
    RUN_TEST(test_range_is_clamped);
    RUN_TEST(test_too_little_pulse_is_not_valid);
    RUN_TEST(test_no_pulse_is_never_valid);
    return UNITY_END();
}
