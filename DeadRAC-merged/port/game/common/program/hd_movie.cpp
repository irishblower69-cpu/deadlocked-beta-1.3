// SPDX-License-Identifier: GPL-3.0-or-later

#include "program/hd_movie.h"

#include <algorithm>
#include <array>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include "common/log.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif

namespace deadrac::program {

void HdMovie::read_audio(std::span<std::int16_t> out) {
    const std::size_t count = std::min(out.size(), m_audio.size() - m_audio_at);

    std::copy_n(m_audio.begin() + static_cast<std::ptrdiff_t>(m_audio_at), count, out.begin());
    std::fill(out.begin() + static_cast<std::ptrdiff_t>(count), out.end(), std::int16_t{0});
    m_audio_at += count;
}

#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;

constexpr double kTicks = 10'000'000.0;  // Media Foundation counts time in 100 ns
constexpr DWORD kVideo = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr DWORD kAudio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
constexpr DWORD kAll = static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS);
constexpr int kLargest = 3840;

class MfMovie final : public HdMovie {
public:
    ~MfMovie() override {
        if (m_worker.joinable()) {
            {
                const std::scoped_lock hold(m_lock);
                m_stop = true;
            }
            m_room.notify_all();
            m_worker.join();
        }
        m_reader.Reset();
        if (m_started) {
            MFShutdown();
        }
        if (m_com) {
            CoUninitialize();
        }
    }

    // Returns what failed, or null.
    const char* open(const std::filesystem::path& file) {
        m_com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
            return "Windows' media support did not start";
        }
        m_started = true;

        ComPtr<IMFAttributes> wants;
        if (FAILED(MFCreateAttributes(&wants, 1))
            || FAILED(wants->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE))) {
            return "out of memory";
        }
        // The sound is read first, whole, by a reader of its own.
        ComPtr<IMFSourceReader> sound;
        if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), wants.Get(), &m_reader))
            || FAILED(MFCreateSourceReaderFromURL(file.c_str(), wants.Get(), &sound))) {
            return "Windows cannot read this kind of file";
        }
        read_sound(*sound.Get());

        ComPtr<IMFMediaType> type;
        if (FAILED(MFCreateMediaType(&type))
            || FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))
            || FAILED(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))
            || FAILED(m_reader->SetStreamSelection(kAll, FALSE))
            || FAILED(m_reader->SetStreamSelection(kVideo, TRUE))
            || FAILED(m_reader->SetCurrentMediaType(kVideo, nullptr, type.Get()))) {
            return "Windows has no decoder for its video";
        }
        if (!read_shape()) {
            return "its picture size is not one that can be shown";
        }
        // The first picture shows whether the file can be played; a thread of its own reads the
        // rest ahead, since one picture in HD takes about as long as a frame of the game.
        Picture first;
        if (!read_picture(first)) {
            return "it has no picture";
        }
        m_ready.push_back(std::move(first));
        m_worker = std::thread([this] { read_ahead(); });
        return nullptr;
    }

    const std::vector<std::uint8_t>& picture_at(double seconds) override {
        const std::scoped_lock hold(m_lock);

        // The last picture whose time has come is shown.
        while (!m_ready.empty() && m_ready.front().time <= seconds) {
            m_shown.swap(m_ready.front().pixels);
            m_ready.pop_front();
            m_room.notify_one();
        }
        return m_shown;
    }

    [[nodiscard]] bool video_finished() const override {
        const std::scoped_lock hold(m_lock);
        return m_ended && m_ready.empty();
    }

private:
    struct Picture {
        std::vector<std::uint8_t> pixels;
        double time = 0;
    };
    static constexpr std::size_t kAhead = 4;  // pictures read ahead (33 MB each in 4K)

    void read_ahead() {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));

        for (;;) {
            Picture picture;
            const bool read = read_picture(picture);
            std::unique_lock hold(m_lock);

            if (!read) {
                m_ended = true;
                break;
            }
            m_room.wait(hold, [this] { return m_stop || m_ready.size() < kAhead; });
            if (m_stop) {
                break;
            }
            m_ready.push_back(std::move(picture));
        }
        if (com) {
            CoUninitialize();
        }
    }

    bool read_shape() {
        ComPtr<IMFMediaType> type;
        UINT32 w = 0, h = 0;

        if (FAILED(m_reader->GetCurrentMediaType(kVideo, &type))
            || FAILED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &w, &h)) || w == 0 || h == 0
            || w > kLargest || h > kLargest) {
            return false;
        }
        const UINT32 coded = w;
        m_rows = h;

        // H.264 stores whole blocks of 16 rows: the part to show is told apart (1080 of 1088).
        MFVideoArea area{};
        ComPtr<IMFMediaType> file;
        const auto shown = [&area](IMFMediaType* from) {
            return SUCCEEDED(from->GetBlob(
                       MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&area), sizeof(area),
                       nullptr
                   ))
                && area.OffsetX.value == 0 && area.OffsetY.value == 0 && area.Area.cx > 0
                && area.Area.cy > 0;
        };
        if (shown(type.Get())
            || (SUCCEEDED(m_reader->GetNativeMediaType(kVideo, 0, &file)) && shown(file.Get()))) {
            w = std::min(w, static_cast<UINT32>(area.Area.cx));
            h = std::min(h, static_cast<UINT32>(area.Area.cy));
        } else if (UINT32 fw = 0, fh = 0;
                   file && SUCCEEDED(MFGetAttributeSize(file.Get(), MF_MT_FRAME_SIZE, &fw, &fh))
                   && fw > 0 && fh > 0) {
            w = std::min(w, fw);
            h = std::min(h, fh);
        }
        // The size is told once, before the worker starts; the game keeps its texture.
        if (m_width == 0) {
            m_width = static_cast<int>(w);
            m_height = static_cast<int>(h);
        } else if (w != static_cast<UINT32>(m_width) || h != static_cast<UINT32>(m_height)) {
            return false;
        }

        UINT32 stride = 0;
        m_stride = SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))
            ? static_cast<LONG>(stride)
            : static_cast<LONG>(coded * 4);
        return true;
    }

    // Reads the next picture. False at the end of the file.
    bool read_picture(Picture& picture) {
        for (;;) {
            DWORD flags = 0;
            LONGLONG time = 0;
            ComPtr<IMFSample> sample;

            if (FAILED(m_reader->ReadSample(kVideo, 0, nullptr, &flags, &time, &sample))
                || (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0
                || ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) != 0 && !read_shape())) {
                return false;
            }
            if (sample && keep(*sample.Get(), picture.pixels)) {
                picture.time = static_cast<double>(time) / kTicks;
                return true;
            }
        }
    }

    bool keep(IMFSample& sample, std::vector<std::uint8_t>& pixels) {
        ComPtr<IMFMediaBuffer> buffer;
        ComPtr<IMF2DBuffer> plane;
        BYTE* rows = nullptr;
        LONG pitch = 0;
        const auto w = static_cast<std::size_t>(m_width), h = static_cast<std::size_t>(m_height);

        if (FAILED(sample.ConvertToContiguousBuffer(&buffer))) {
            return false;
        }
        if (FAILED(buffer.As(&plane)) || FAILED(plane->Lock2D(&rows, &pitch))) {
            // Plain memory, which has no row length of its own: the picture's type tells it. A
            // negative one means that the bottom row comes first.
            DWORD size = 0;

            plane.Reset();
            if (FAILED(buffer->Lock(&rows, nullptr, &size))) {
                return false;
            }
            pitch = m_stride;
            const auto row = static_cast<std::size_t>(pitch < 0 ? -pitch : pitch);
            if (row < w * 4 || size < row * m_rows) {
                buffer->Unlock();
                return false;
            }
            if (pitch < 0) {
                rows += row * (m_rows - 1);
            }
        }

        pixels.resize(w * h * 4);
        for (std::size_t y = 0; y < h; ++y) {
            const BYTE* from = rows + static_cast<std::ptrdiff_t>(y) * pitch;
            std::uint8_t* to = pixels.data() + y * w * 4;

            // Blue, green, red, nothing, to red, green, blue, opaque.
            for (std::size_t x = 0; x < w; ++x, from += 4, to += 4) {
                to[0] = from[2];
                to[1] = from[1];
                to[2] = from[0];
                to[3] = 255;
            }
        }
        if (plane) {
            plane->Unlock2D();
        } else {
            buffer->Unlock();
        }
        return true;
    }

    void read_sound(IMFSourceReader& reader) {
        ComPtr<IMFMediaType> type;

        // A file without sound plays silent.
        if (FAILED(MFCreateMediaType(&type))
            || FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
            || FAILED(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM))
            || FAILED(type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16))
            || FAILED(type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000))
            || FAILED(type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2))
            || FAILED(type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4))
            || FAILED(type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 48000 * 4))
            || FAILED(reader.SetStreamSelection(kAll, FALSE))
            || FAILED(reader.SetStreamSelection(kAudio, TRUE))
            || FAILED(reader.SetCurrentMediaType(kAudio, nullptr, type.Get()))) {
            return;
        }
        for (;;) {
            DWORD flags = 0;
            ComPtr<IMFSample> sample;
            ComPtr<IMFMediaBuffer> buffer;
            BYTE* bytes = nullptr;
            DWORD size = 0;

            if (FAILED(reader.ReadSample(kAudio, 0, nullptr, &flags, nullptr, &sample))
                || (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) != 0) {
                return;
            }
            if (sample && SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))
                && SUCCEEDED(buffer->Lock(&bytes, nullptr, &size))) {
                const auto* from = reinterpret_cast<const std::int16_t*>(bytes);
                m_audio.insert(m_audio.end(), from, from + size / 4 * 2);
                buffer->Unlock();
            }
        }
    }

    bool m_com = false, m_started = false, m_ended = false;
    ComPtr<IMFSourceReader> m_reader;
    std::vector<std::uint8_t> m_shown;
    std::thread m_worker;
    mutable std::mutex m_lock;  // m_ready, m_stop and m_ended
    std::condition_variable m_room;
    std::deque<Picture> m_ready;
    bool m_stop = false;
    UINT32 m_rows = 0;  // rows in memory, with those not shown
    LONG m_stride = 0;  // bytes from one row to the next in plain memory; negative: bottom first
};
}  // namespace
#endif

std::unique_ptr<HdMovie> open_hd_movie(const std::filesystem::path& data, std::uint32_t lsn) {
#ifdef _WIN32
    for (const char* kind : {".mp4", ".mkv", ".wmv", ".avi"}) {
        const std::filesystem::path file = data / "movies" / (std::to_string(lsn) + kind);
        std::error_code none;

        if (!std::filesystem::is_regular_file(file, none)) {
            continue;
        }
        auto movie = std::make_unique<MfMovie>();
        if (const char* why = movie->open(file)) {
            log::warn("replacement movie {}: {}; the disc's movie plays", file.filename().string(), why);
            return nullptr;
        }
        log::info(
            "movie at sector {}: replaced by {} ({}x{})",
            lsn, file.filename().string(), movie->width(), movie->height()
        );
        return movie;
    }
#endif
    (void)data;
    (void)lsn;
    return nullptr;
}

}  // namespace deadrac::program
