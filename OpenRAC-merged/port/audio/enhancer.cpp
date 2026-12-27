// SPDX-License-Identifier: GPL-3.0-or-later

#include "audio/enhancer.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "audio/mixer.h"

namespace openrac::audio {

namespace {
constexpr float kRate = static_cast<float>(kOutputRate);

// Tuned by ear's usual ranges and checked with the game's own mix (levels before and after).
constexpr float kBassHz = 105.0f, kBassDb = 4.0f;
constexpr float kMudHz = 320.0f, kMudDb = -1.5f;            // the boxy range the console mix is heavy in
constexpr float kPresenceHz = 4200.0f, kPresenceDb = 1.5f;
constexpr float kBandHz = 3500.0f, kHighsHz = 7500.0f, kHighsTopHz = 16000.0f;
constexpr float kHighs = 0.55f;                            // how much of the new highs is added
constexpr float kDrive = 3.0f;
constexpr float kSideHz = 220.0f, kWidth = 0.35f;          // the side signal's gain above the bass
constexpr float kThreshold = 0.35f, kRatio = 0.35f;        // above it, a third of the rise is kept off
constexpr float kAttack = 0.004f, kRelease = 0.18f;        // seconds
constexpr float kMakeup = 0.92f;                           // back to about the loudness before
constexpr float kFade = 0.01f;                             // the switch's, in seconds
}  // namespace

float Enhancer::Biquad::run(float x, int channel) {
    const auto c = static_cast<std::size_t>(channel);
    const float y = b0 * x + z1[c];

    z1[c] = b1 * x - a1 * y + z2[c];
    z2[c] = b2 * x - a2 * y;
    // Very small numbers slow the processor down and are not heard.
    if (std::abs(z1[c]) < 1e-15f) {
        z1[c] = 0;
    }
    if (std::abs(z2[c]) < 1e-15f) {
        z2[c] = 0;
    }
    return y;
}

// The filters are Robert Bristow-Johnson's audio cookbook's.
Enhancer::Biquad Enhancer::low_shelf(float hz, float db) {
    const float a = std::pow(10.0f, db / 40.0f), w = 2 * std::numbers::pi_v<float> * hz / kRate;
    const float c = std::cos(w), s = std::sin(w) * std::numbers::sqrt2_v<float> / 2;
    const float r = 2 * std::sqrt(a) * s, a0 = (a + 1) + (a - 1) * c + r;
    Biquad f;

    f.b0 = a * ((a + 1) - (a - 1) * c + r) / a0;
    f.b1 = 2 * a * ((a - 1) - (a + 1) * c) / a0;
    f.b2 = a * ((a + 1) - (a - 1) * c - r) / a0;
    f.a1 = -2 * ((a - 1) + (a + 1) * c) / a0;
    f.a2 = ((a + 1) + (a - 1) * c - r) / a0;
    return f;
}

Enhancer::Biquad Enhancer::high_pass(float hz) {
    const float w = 2 * std::numbers::pi_v<float> * hz / kRate, c = std::cos(w);
    const float s = std::sin(w) * std::numbers::sqrt2_v<float> / 2, a0 = 1 + s;
    Biquad f;

    f.b0 = f.b2 = (1 + c) / 2 / a0;
    f.b1 = -(1 + c) / a0;
    f.a1 = -2 * c / a0;
    f.a2 = (1 - s) / a0;
    return f;
}

Enhancer::Biquad Enhancer::low_pass(float hz) {
    const float w = 2 * std::numbers::pi_v<float> * hz / kRate, c = std::cos(w);
    const float s = std::sin(w) * std::numbers::sqrt2_v<float> / 2, a0 = 1 + s;
    Biquad f;

    f.b0 = f.b2 = (1 - c) / 2 / a0;
    f.b1 = (1 - c) / a0;
    f.a1 = -2 * c / a0;
    f.a2 = (1 - s) / a0;
    return f;
}

Enhancer::Biquad Enhancer::peak(float hz, float q, float db) {
    const float a = std::pow(10.0f, db / 40.0f), w = 2 * std::numbers::pi_v<float> * hz / kRate;
    const float c = std::cos(w), s = std::sin(w) / (2 * q), a0 = 1 + s / a;
    Biquad f;

    f.b0 = (1 + s * a) / a0;
    f.b1 = f.a1 = -2 * c / a0;
    f.b2 = (1 - s * a) / a0;
    f.a2 = (1 - s / a) / a0;
    return f;
}

Enhancer::Enhancer()
    : m_bass(low_shelf(kBassHz, kBassDb)),
      m_mud(peak(kMudHz, 0.8f, kMudDb)),
      m_presence(peak(kPresenceHz, 0.7f, kPresenceDb)),
      m_band(high_pass(kBandHz)),
      m_highs(high_pass(kHighsHz)),
      m_smooth(low_pass(kHighsTopHz)),
      m_side(high_pass(kSideHz)) {}

void Enhancer::process(std::span<float> interleaved, bool on) {
    static const float attack = 1 - std::exp(-1 / (kAttack * kRate));
    static const float release = 1 - std::exp(-1 / (kRelease * kRate));

    // Off, and faded out: the sound goes by untouched.
    if (!on && m_wet <= 0) {
        return;
    }

    for (std::size_t i = 0; i + 1 < interleaved.size(); i += 2) {
        std::array<float, 2> out{};

        for (int c = 0; c < 2; ++c) {
            const float x = interleaved[i + static_cast<std::size_t>(c)];
            // The band above 3.5 kHz bent (its harmonics land where the samples have nothing), and
            // only what is new and high of it is kept.
            const float band = m_band.run(x, c);
            const float bent = band * std::abs(band) * kDrive / (1 + kDrive * std::abs(band));
            const float highs = m_smooth.run(m_highs.run(bent, c), c);

            out[static_cast<std::size_t>(c)] =
                m_presence.run(m_mud.run(m_bass.run(x, c), c), c) + highs * kHighs;
        }

        // Wider above the bass, which stays in the middle.
        const float side = m_side.run((out[0] - out[1]) * 0.5f, 0) * kWidth;

        out[0] += side;
        out[1] -= side;

        // The loudest moments come down a little, both sides alike.
        const float level = std::max(std::abs(out[0]), std::abs(out[1]));

        m_level += (level - m_level) * (level > m_level ? attack : release);
        const float gain =
            (m_level > kThreshold ? std::pow(kThreshold / m_level, kRatio) : 1.0f) * kMakeup;

        m_wet = std::clamp(m_wet + (on ? 1.0f : -1.0f) / (kFade * kRate), 0.0f, 1.0f);
        interleaved[i] += (out[0] * gain - interleaved[i]) * m_wet;
        interleaved[i + 1] += (out[1] * gain - interleaved[i + 1]) * m_wet;
    }
}

}  // namespace openrac::audio
