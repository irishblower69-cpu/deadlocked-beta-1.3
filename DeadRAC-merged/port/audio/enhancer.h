// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Enhanced sound": the game's mix made fuller, before the output's limiter. The console's samples
// were stored at low rates and small sizes: they have little below 100 Hz and next to nothing above
// 10 kHz. This adds weight to the bass, works out new highs from the ones there are, opens the
// stereo picture above the bass, and evens the loudest moments out, at about the same loudness.
// Silence stays silence.

#pragma once

#include <array>
#include <span>

namespace deadrac::audio {

// Works on one stream of sound; one thread calls it.
class Enhancer {
public:
    Enhancer();

    // Interleaved stereo at 48 kHz, in place. `on` false changes nothing once the switch has faded
    // (a hundredth of a second), so that it can be turned while sound plays.
    void process(std::span<float> interleaved, bool on);

private:
    // A second-order filter, its state for two channels.
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<float, 2> z1{}, z2{};

        float run(float x, int channel);
    };

    static Biquad low_shelf(float hz, float db);
    static Biquad high_pass(float hz);
    static Biquad low_pass(float hz);
    static Biquad peak(float hz, float q, float db);

    Biquad m_bass, m_mud, m_presence;       // the tone
    Biquad m_band, m_highs, m_smooth;       // the new highs: what they are made from, and what is kept
    Biquad m_side;                          // the side signal above the bass
    float m_level = 0;                      // the compressor's follower
    float m_wet = 0;                        // 0 off, 1 on
};

}  // namespace deadrac::audio
