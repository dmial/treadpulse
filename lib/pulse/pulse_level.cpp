#include "pulse_level.h"

#include <algorithm>

namespace pulse {

Level levelOf(const std::vector<float>& samples, int first, int end, size_t minCount) {
    first = std::max(first, 0);
    end = std::min(end, static_cast<int>(samples.size()));

    std::vector<float> pulse;
    for (int i = first; i < end; ++i) {
        if (samples[i] > 0.0f) pulse.push_back(samples[i]);
    }
    Level l;
    if (pulse.empty() || pulse.size() < minCount) return l;

    float sum = 0.0f;
    for (float b : pulse) sum += b;
    const auto [lowest, highest] = std::minmax_element(pulse.begin(), pulse.end());
    l.valid = true;
    l.mean = sum / static_cast<float>(pulse.size());
    l.low = *lowest;
    l.high = *highest;
    return l;
}

}  // namespace pulse
