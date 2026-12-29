// SPDX-License-Identifier: GPL-3.0-or-later
//
// Replacement movies: a video file of the player's own (movies/<sector>.mp4 in the data folder, or
// .mkv, .wmv, .avi) plays instead of the disc's movie at that sector. Windows decodes it (Media
// Foundation, part of the system). Elsewhere there are none.

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace deadrac::program {

// An open replacement movie. The thread that opened it uses it.
class HdMovie {
public:
    virtual ~HdMovie() = default;

    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }

    // The picture due at `seconds`, as RGBA, rows top to bottom; empty before the first.
    virtual const std::vector<std::uint8_t>& picture_at(double seconds) = 0;
    [[nodiscard]] virtual bool video_finished() const = 0;

    // The sound, 48 kHz stereo; empty without any.
    [[nodiscard]] const std::vector<std::int16_t>& audio() const { return m_audio; }

    // Copies the next of the sound into `out`; silence past its end.
    void read_audio(std::span<std::int16_t> out);

protected:
    int m_width = 0, m_height = 0;
    std::vector<std::int16_t> m_audio;
    std::size_t m_audio_at = 0;
};

// The replacement of the movie at sector `lsn` under `data`, or null: none there, or one that cannot
// be read (warned about; the disc's own movie then plays).
std::unique_ptr<HdMovie> open_hd_movie(const std::filesystem::path& data, std::uint32_t lsn);

}  // namespace deadrac::program
