// SPDX-License-Identifier: GPL-3.0-or-later
// Enhanced sound: silence stays silence, off changes nothing, the output stays bounded, bass and
// new highs are added, and the loudness stays about the same.

#include "audio/enhancer.h"

#include <cmath>
#include <vector>

#include "tests/check.h"

namespace {
constexpr float kTau = 6.2831853f;

std::vector<float> tone(float hz, float gain, std::size_t frames = 48000) {
    std::vector<float> s(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        s[i * 2] = s[i * 2 + 1] = gain * std::sin(kTau * hz * static_cast<float>(i) / 48000.0f);
    }
    return s;
}

// The strength of `hz` in the left side of the second half.
float strength(const std::vector<float>& s, float hz) {
    float a = 0, b = 0;
    const std::size_t from = s.size() / 4, to = s.size() / 2;
    for (std::size_t i = from; i < to; ++i) {
        a += s[i * 2] * std::sin(kTau * hz * static_cast<float>(i) / 48000.0f);
        b += s[i * 2] * std::cos(kTau * hz * static_cast<float>(i) / 48000.0f);
    }
    return 2 * std::sqrt(a * a + b * b) / static_cast<float>(to - from);
}
}  // namespace

int main() {
    using openrac::audio::Enhancer;
    {
        Enhancer e;
        std::vector<float> s(9600);
        e.process(s, true);
        for (const float x : s) CHECK(x == 0.0f);
    }
    {
        Enhancer e;
        auto s = tone(440, 0.5f);
        const auto was = s;
        e.process(s, false);
        CHECK(s == was);
    }
    {
        Enhancer e;
        auto s = tone(60, 0.2f);
        e.process(s, true);
        CHECK(strength(s, 60) > 0.24f && strength(s, 60) < 0.34f);
    }
    {
        Enhancer e;
        auto s = tone(1000, 0.2f);
        e.process(s, true);
        CHECK(strength(s, 1000) > 0.15f && strength(s, 1000) < 0.23f);
    }
    {
        Enhancer e;
        auto s = tone(4000, 0.3f);
        e.process(s, true);
        CHECK(strength(s, 12000) > 0.002f);  // new, where there was nothing
    }
    {
        Enhancer e;
        auto s = tone(90, 4.0f);
        e.process(s, true);
        for (const float x : s) CHECK(std::isfinite(x) && std::abs(x) < 8.0f);
    }
    return openrac::test::result();
}
