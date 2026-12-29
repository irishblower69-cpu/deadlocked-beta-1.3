// SPDX-License-Identifier: GPL-3.0-or-later
// See coop.h.
//
// Packets (UDP, little-endian): "DLCO", a type byte, then
//   Hello   (friend)  u32 protocol, u64 version, u64 code, u32 nonce
//   Refuse  (host)    u8 reason
//   Welcome (host)    u32 nonce, u32 session, i64 clock, u32 bytes of the card files
//   Want    (friend)  u32 session, u32 first chunk wanted
//   Chunk   (host)    u32 session, u32 chunk, its bytes
//   Ready   (friend)  u32 session, u32 round trip in ms
//   Start   (host)    u32 session, u32 delay in ticks
//   Pads              u32 session, u32 ack, u32 hash tick, u64 hash, u8 delay, u8 lowest margin, u16 margin * 256,
//                     u32 first tick, u8 count, 6 bytes each
//   Bye               u32 session
// Pads go out every few milliseconds with every tick the other has not acknowledged, so a lost packet
// costs nothing but the wait for the next.
//
// A margin is how many of the other's pads are here past the tick being played: at 0 the game stands
// still for the next packet. From both margins each copy knows whether it runs ahead of the other; that
// one plays a little slower until they are level. And each copy sends its pads later or earlier by the
// other's lowest margin, so a line that gets worse costs a little delay instead of a stutter.

#include "program/coop.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32")
using socklen_type = int;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
using socklen_type = socklen_t;
constexpr SOCKET INVALID_SOCKET = -1;
#define closesocket ::close
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <span>
#include <thread>
#include <vector>

#include "common/build_info.h"
#include "common/log.h"
#include "deadrac/coop.h"
#include "deadrac/game_lib.h"
#include "../lib/pad_report.h"
#include "deadrac/guest.h"

extern "C" std::int64_t (*deadrac_cd_shared_clock)(void);  // lib/cdvd.c

namespace deadrac::program::coop {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<std::uint8_t>;
using std::chrono::milliseconds;

constexpr std::uint32_t kProtocol = 2;
constexpr int kDefaultPort = 27465;
constexpr std::size_t kChunk = 1024;
constexpr std::size_t kCardMax = 16u << 20;
constexpr std::size_t kCardFiles = 256;
constexpr std::size_t kPacket = 1400;
constexpr std::uint32_t kRing = 4096;      // ticks kept; a power of two
constexpr std::uint32_t kAhead = 1024;     // how far ahead of this copy the other's pads may be
constexpr std::uint32_t kPerPacket = 120;  // pads in one packet
constexpr std::uint32_t kHashTicks = 120;
constexpr std::uint32_t kLeastDelay = 2, kMostDelay = 12;  // ticks a pad is sent ahead
constexpr std::uint8_t kNoMargin = 0xFF;                   // not measured (a level was loading)
constexpr auto kResend = milliseconds(8);
constexpr auto kLost = std::chrono::seconds(15);

enum class Type : std::uint8_t { Hello = 1, Refuse, Welcome, Want, Chunk, Ready, Start, Pads, Bye };
enum class Refusal : std::uint8_t { Code = 1, Version, Busy };

// One tick of a pad: two button bytes (active low) and four stick bytes.
using Pad = std::array<std::uint8_t, 6>;
constexpr Pad kRest{0xFF, 0xFF, 0x80, 0x80, 0x80, 0x80};

struct Writer {
    Bytes bytes{'D', 'L', 'C', 'O'};
    explicit Writer(Type type) { bytes.push_back(static_cast<std::uint8_t>(type)); }
    template <typename T> Writer& put(T value) {
        const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
        bytes.insert(bytes.end(), p, p + sizeof value);
        return *this;
    }
    Writer& put(std::span<const std::uint8_t> s) {
        bytes.insert(bytes.end(), s.begin(), s.end());
        return *this;
    }
};

// Reads what a packet holds; one too short makes `ok` false and gives zeros.
struct Reader {
    std::span<const std::uint8_t> left;
    bool ok = true;
    template <typename T> T get() {
        T value{};
        if (left.size() < sizeof value) {
            ok = false;
            left = {};
            return value;
        }
        std::memcpy(&value, left.data(), sizeof value);
        left = left.subspan(sizeof value);
        return value;
    }
};

std::uint64_t mix(std::uint64_t h, std::span<const std::uint8_t> bytes) {
    for (const std::uint8_t b : bytes) {
        h = (h ^ b) * 0x100000001b3ull;
    }
    return h;
}

std::uint64_t text_hash(std::string_view text) {
    return mix(0xcbf29ce484222325ull, {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
}

struct State {
    bool on = false;
    int local = 0;  // this PC's player
    SOCKET socket = INVALID_SOCKET;
    sockaddr_in peer{};
    std::uint32_t session = 0;
    std::uint32_t delay = 3;

    std::mutex mutex;  // everything below
    std::condition_variable arrived;
    std::array<Pad, kRing> mine{}, theirs{};
    std::uint32_t sent_to = 0;    // ticks of `mine` filled: [0, sent_to)
    std::uint32_t acked = 0;      // the other has [0, acked)
    std::uint32_t have = 0;       // ticks of `theirs` filled: [0, have)
    std::uint32_t now = 0;        // the tick this copy plays
    std::array<std::uint64_t, 16> hashes{};  // this copy's, by hash tick / kHashTicks
    std::uint32_t hash_tick = 0;
    std::uint64_t hash = 0;
    std::uint32_t their_hash_tick = 0, checked_tick = 0, checks = 0;
    std::uint64_t their_hash = 0;
    Clock::time_point heard{};
    bool gone = false, differ = false;
    std::atomic<bool> show_gone{false}, show_differ{false};  // for notice()

    // Evening out the two copies' pace.
    std::uint8_t low = kNoMargin, low_next = kNoMargin;  // the lowest margin of the last second or two
    float margin = 0.0f;                                 // the mean one
    std::uint32_t their_delay = 0;
    std::uint8_t their_low = kNoMargin;
    float their_margin = -1.0f;  // -1: not told yet
    std::uint32_t quiet_until = 0, delay_since = 0;
    std::optional<Pad> held;  // a pad left out as the delay went down: its presses go with the next
    std::uint32_t short_waits = 0, long_waits = 0;
    double waited_ms = 0.0;
    std::atomic<float> stretch{1.0f};

    std::array<Pad, 2> current{kRest, kRest};  // the game's thread only
    std::atomic<bool> stop{false};
    std::thread thread;
};

State& s() {
    static State state;
    return state;
}

bool same(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

void send_to(const sockaddr_in& to, const Bytes& bytes) {
    ::sendto(
        s().socket, reinterpret_cast<const char*>(bytes.data()), static_cast<int>(bytes.size()), 0,
        reinterpret_cast<const sockaddr*>(&to), sizeof to
    );
}

// Waits up to `wait` for one of our packets. False when none came.
bool receive(milliseconds wait, sockaddr_in& from, Type& type, Bytes& body) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s().socket, &set);
    timeval time{static_cast<long>(wait.count() / 1000), static_cast<long>(wait.count() % 1000 * 1000)};

    if (::select(static_cast<int>(s().socket) + 1, &set, nullptr, nullptr, &time) <= 0) {
        return false;
    }

    std::array<std::uint8_t, kPacket + 1> buffer;
    socklen_type size = sizeof from;
    const auto n = ::recvfrom(
        s().socket, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
        reinterpret_cast<sockaddr*>(&from), &size
    );

    if (n < 5 || static_cast<std::size_t>(n) > kPacket || std::memcmp(buffer.data(), "DLCO", 4) != 0) {
        return false;
    }
    type = static_cast<Type>(buffer[4]);
    body.assign(buffer.begin() + 5, buffer.begin() + n);
    return true;
}

// ---- The memory card's files ----

Bytes pack_cards(const fs::path& folder) {
    Bytes out;
    std::error_code error;
    std::vector<fs::path> files;

    for (auto it = fs::recursive_directory_iterator(folder, error); !error && it != fs::end(it); it.increment(error)) {
        if (it->is_regular_file(error)) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        std::ifstream in(file, std::ios::binary);
        const Bytes data{std::istreambuf_iterator<char>(in), {}};
        const std::string name = file.lexically_relative(folder).generic_string();
        const auto put32 = [&](std::uint32_t v) {
            const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
            out.insert(out.end(), p, p + 4);
        };
        put32(static_cast<std::uint32_t>(name.size()));
        out.insert(out.end(), name.begin(), name.end());
        put32(static_cast<std::uint32_t>(data.size()));
        out.insert(out.end(), data.begin(), data.end());
    }
    return out;
}

// A name from the network: letters, digits and "-_." in parts of at most 64, no part of dots alone, and
// none of the names Windows keeps for devices.
bool safe_name(const std::string& name) {
    std::size_t start = 0, parts = 0;

    if (name.empty() || name.size() > 200) {
        return false;
    }
    while (start <= name.size()) {
        const std::size_t end = std::min(name.find('/', start), name.size());
        const std::string part = name.substr(start, end - start);

        if (part.empty() || part.size() > 64 || ++parts > 3 || part.back() == '.' || part.front() == '.') {
            return false;
        }
        for (const char c : part) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) {
                return false;
            }
        }
        std::string stem = part.substr(0, part.find('.'));
        for (char& c : stem) {
            c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
        }
        if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL"
            || (stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT")))) {
            return false;
        }
        start = end + 1;
    }
    return true;
}

// Writes the host's card files into `folder`, in place of the co-op card files there. Everything is
// checked before the first is written.
bool unpack_cards(const Bytes& packed, const fs::path& folder) {
    std::vector<std::pair<std::string, std::span<const std::uint8_t>>> files;
    Reader r{packed};

    while (r.ok && !r.left.empty()) {
        const auto name_size = r.get<std::uint32_t>();
        if (!r.ok || name_size > r.left.size() || files.size() >= kCardFiles) {
            return false;
        }
        const std::string name(reinterpret_cast<const char*>(r.left.data()), name_size);
        r.left = r.left.subspan(name_size);
        const auto size = r.get<std::uint32_t>();
        if (!r.ok || size > r.left.size() || !safe_name(name)) {
            return false;
        }
        files.emplace_back(name, r.left.first(size));
        r.left = r.left.subspan(size);
    }
    std::error_code error;
    fs::create_directories(folder, error);
    // The same files as last time: nothing to write, and nothing to move aside.
    if (pack_cards(folder) == packed) {
        return true;
    }
    // A file the host does not have would make the two games differ: moved aside, not deleted.
    std::vector<fs::path> old;
    for (const auto& entry : fs::directory_iterator(folder, error)) {
        old.push_back(entry.path());
    }
    if (error) {
        return false;
    }
    if (!old.empty()) {
        // Beside the folder, one per join, so nothing of the player's is ever lost.
        const fs::path aside = folder.string() + "-before-" + std::to_string(std::time(nullptr));
        fs::create_directories(aside, error);
        for (const fs::path& path : old) {
            fs::rename(path, aside / path.filename(), error);
            if (error) {
                return false;
            }
        }
    }
    for (const auto& [name, data] : files) {
        const fs::path path = folder / fs::path(name);
        fs::create_directories(path.parent_path(), error);
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!out) {
            return false;
        }
    }
    return true;
}

// ---- The start ----

bool open_socket(int port, std::string& why) {
#ifdef _WIN32
    static WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        why = "Windows' network did not start";
        return false;
    }
#endif
    s().socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    if (s().socket == INVALID_SOCKET
        || ::bind(s().socket, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
        why = "UDP port " + std::to_string(port) + " cannot be opened (another co-op game may be using it)";
        return false;
    }
#ifdef _WIN32
    // Without this a packet to a friend who has not started yet makes the next receive fail.
    BOOL off = FALSE;
    DWORD done = 0;
    WSAIoctl(s().socket, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, nullptr, 0, &done, nullptr, nullptr);
#endif
    return true;
}

std::uint32_t random32() {
    std::random_device device;
    return device();
}

// The game's clock online: the host's at the start, then on by the game's ticks, 60 a second. Each PC's
// own clock would read another second now and then, and the game keeps what it reads in its saves.
std::int64_t g_clock = 0;

std::int64_t shared_clock() {
    return g_clock + s().now / 60;
}

void set_clock(std::int64_t clock) {
    g_clock = clock;
    deadrac_cd_shared_clock = shared_clock;
}

void say(const std::string& text) {
    log::info("co-op: {}", text);
    std::fprintf(stdout, "%s\n", text.c_str());
    std::fflush(stdout);
}

// The host's clock as the game shows it: local time, as if it were UTC.
std::int64_t local_clock() {
    const std::time_t now = std::time(nullptr);
    std::tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &now);
    return _mkgmtime(&parts);
#else
    localtime_r(&now, &parts);
    return timegm(&parts);
#endif
}

bool host(const Request& request, std::string& why) {
    std::string code = request.code;
    if (code.empty()) {
        code = std::to_string(100000 + random32() % 900000);
    }
    if (!open_socket(request.host_port, why)) {
        return false;
    }
    const Bytes cards = pack_cards(request.cards);
    if (cards.size() > kCardMax) {
        why = "the co-op memory card folder is too large to send";
        return false;
    }
    const std::int64_t clock = local_clock();
    s().session = random32() | 1u;
    s().local = 0;
    say("Waiting for your friend on UDP port " + std::to_string(request.host_port) + ". Join code: " + code);

    sockaddr_in from{};
    Type type{};
    Bytes body;
    bool known = false;
    int wrong = 0;
    std::uint32_t nonce = 0;
    Clock::time_point heard = Clock::now();

    for (;;) {
        // One who stopped answering before the start leaves the place free.
        if (known && Clock::now() - heard > kLost) {
            known = false;
            say("Your friend stopped answering; waiting again");
        }
        if (!receive(milliseconds(100), from, type, body)) {
            continue;
        }
        Reader r{body};
        if (type == Type::Hello) {
            const auto protocol = r.get<std::uint32_t>();
            const auto version = r.get<std::uint64_t>();
            const auto their_code = r.get<std::uint64_t>();
            const auto their_nonce = r.get<std::uint32_t>();
            if (!r.ok || wrong >= 50) {
                continue;  // fifty wrong codes: someone is guessing
            }
            Refusal refusal{};
            if (their_code != text_hash(code)) {
                ++wrong;
                refusal = Refusal::Code;
            } else if (protocol != kProtocol || version != text_hash(build_info::game_sources())) {
                refusal = Refusal::Version;
            } else if (known && !same(from, s().peer)) {
                refusal = Refusal::Busy;
            }
            if (refusal != Refusal{}) {
                send_to(from, Writer(Type::Refuse).put(static_cast<std::uint8_t>(refusal)).bytes);
                continue;
            }
            if (!known) {
                say("Your friend is connecting");
            }
            known = true;
            s().peer = from;
            nonce = their_nonce;
            heard = Clock::now();
            send_to(from, Writer(Type::Welcome).put(nonce).put(s().session).put(clock)
                              .put(static_cast<std::uint32_t>(cards.size())).bytes);
            continue;
        }
        if (!known || !same(from, s().peer) || r.get<std::uint32_t>() != s().session || !r.ok) {
            continue;
        }
        heard = Clock::now();
        if (type == Type::Want) {
            const auto first = r.get<std::uint32_t>();
            for (std::uint32_t i = first; r.ok && i < first + 32u && i * kChunk < cards.size(); ++i) {
                const std::size_t at = i * kChunk;
                send_to(from, Writer(Type::Chunk).put(s().session).put(i)
                                  .put(std::span(cards).subspan(at, std::min(kChunk, cards.size() - at))).bytes);
            }
        } else if (type == Type::Ready) {
            const auto trip = std::min(r.get<std::uint32_t>(), 1000u);
            // Half the round trip in ticks, and one and a half for the packets' spacing.
            s().delay = std::clamp((trip * 60u / 2000u) + 2u, 2u, 12u);
            say("Round trip " + std::to_string(trip) + " ms: controls " + std::to_string(s().delay) + " ticks behind");
            break;
        }
    }
    set_clock(clock);
    return true;
}

bool join(const Request& request, std::string& why) {
    std::string name = request.join;
    int port = kDefaultPort;
    if (const auto colon = name.rfind(':'); colon != std::string::npos) {
        port = std::atoi(name.c_str() + colon + 1);
        name.resize(colon);
    }
    if (!open_socket(0, why)) {
        return false;
    }
    addrinfo hints{};
    addrinfo* found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (port <= 0 || port > 65535 || ::getaddrinfo(name.c_str(), nullptr, &hints, &found) != 0 || found == nullptr) {
        why = "the address \"" + request.join + "\" is not known";
        return false;
    }
    std::memcpy(&s().peer, found->ai_addr, sizeof s().peer);
    s().peer.sin_port = htons(static_cast<std::uint16_t>(port));
    ::freeaddrinfo(found);
    s().local = 1;
    say("Connecting to " + request.join);

    const auto began = Clock::now();
    const std::uint32_t nonce = random32();
    sockaddr_in from{};
    Type type{};
    Bytes body, cards;
    std::int64_t clock = 0;
    std::uint32_t size = 0, trip = 1000;

    while (s().session == 0) {
        const auto asked = Clock::now();
        if (asked - began > std::chrono::minutes(5)) {
            why = "nobody answered. Check the address, and that your friend is waiting and their firewall lets the game in";
            return false;
        }
        send_to(s().peer, Writer(Type::Hello).put(kProtocol).put(text_hash(build_info::game_sources()))
                              .put(text_hash(request.code)).put(nonce).bytes);
        if (!receive(milliseconds(500), from, type, body) || !same(from, s().peer)) {
            continue;
        }
        Reader r{body};
        if (type == Type::Refuse) {
            const auto reason = static_cast<Refusal>(r.get<std::uint8_t>());
            why = reason == Refusal::Code      ? "the join code is wrong"
                  : reason == Refusal::Version ? "you and your friend have different versions of the game"
                                               : "someone else has joined already";
            return false;
        }
        if (type == Type::Welcome && r.get<std::uint32_t>() == nonce) {
            const auto session = r.get<std::uint32_t>();
            clock = r.get<std::int64_t>();
            size = r.get<std::uint32_t>();
            if (r.ok && size <= kCardMax) {
                s().session = session;
            }
        }
    }
    // The host's memory card, 32 pieces asked for at a time.
    cards.resize(size);
    const std::uint32_t chunks = static_cast<std::uint32_t>((size + kChunk - 1) / kChunk);
    std::vector<bool> got(chunks);
    std::uint32_t next = 0;
    auto heard = Clock::now();
    while (next < chunks) {
        const auto asked = Clock::now();
        if (asked - heard > kLost) {
            why = "the connection was lost while the saves were copied";
            return false;
        }
        send_to(s().peer, Writer(Type::Want).put(s().session).put(next).bytes);
        const std::uint32_t last = std::min(next + 32u, chunks);
        while (next < last && Clock::now() - asked < milliseconds(400)) {
            if (!receive(milliseconds(50), from, type, body) || !same(from, s().peer) || type != Type::Chunk) {
                continue;
            }
            Reader r{body};
            const auto session = r.get<std::uint32_t>();
            const auto i = r.get<std::uint32_t>();
            if (!r.ok || session != s().session || i >= chunks
                || r.left.size() != std::min<std::size_t>(kChunk, size - i * kChunk)) {
                continue;
            }
            std::memcpy(cards.data() + i * kChunk, r.left.data(), r.left.size());
            got[i] = true;
            heard = Clock::now();
            while (next < chunks && got[next]) {
                ++next;
            }
        }
    }
    if (!unpack_cards(cards, request.cards)) {
        why = "the host's saves could not be written to the co-op card folder";
        return false;
    }
    // The round trip, the best of five Hello/Welcome pairs.
    for (int i = 0; i < 5; ++i) {
        const auto asked = Clock::now();
        send_to(s().peer, Writer(Type::Hello).put(kProtocol).put(text_hash(build_info::game_sources()))
                              .put(text_hash(request.code)).put(nonce + 1u + static_cast<std::uint32_t>(i)).bytes);
        while (Clock::now() - asked < milliseconds(1000)) {
            if (receive(milliseconds(100), from, type, body) && same(from, s().peer) && type == Type::Welcome) {
                Reader r{body};
                if (r.get<std::uint32_t>() == nonce + 1u + static_cast<std::uint32_t>(i)) {
                    trip = std::min(trip, static_cast<std::uint32_t>(
                                              std::chrono::duration_cast<milliseconds>(Clock::now() - asked).count()));
                    break;
                }
            }
        }
    }
    heard = Clock::now();
    for (;;) {
        if (Clock::now() - heard > kLost) {
            why = "the connection was lost before the start";
            return false;
        }
        send_to(s().peer, Writer(Type::Ready).put(s().session).put(trip).bytes);
        if (receive(milliseconds(100), from, type, body) && same(from, s().peer) && type == Type::Start) {
            Reader r{body};
            const auto session = r.get<std::uint32_t>();
            const auto delay = r.get<std::uint32_t>();
            if (r.ok && session == s().session && delay >= 1 && delay <= 60) {
                s().delay = delay;
                break;
            }
        }
    }
    set_clock(clock);
    return true;
}

// ---- The game ----

void send_pads() {
    State& c = s();
    const std::uint32_t first = c.acked;
    const std::uint32_t count = std::min(c.sent_to - first, kPerPacket);
    Writer w(Type::Pads);

    w.put(c.session).put(c.have).put(c.hash_tick).put(c.hash)
        .put(static_cast<std::uint8_t>(c.sent_to > c.now ? c.sent_to - c.now : 0)).put(c.low)
        .put(static_cast<std::uint16_t>(std::clamp(c.margin, 0.0f, 255.0f) * 256.0f)).put(first).put(static_cast<std::uint8_t>(count));
    for (std::uint32_t i = 0; i < count; ++i) {
        w.put(std::span<const std::uint8_t>(c.mine[(first + i) % kRing]));
    }
    send_to(c.peer, w.bytes);
}

// Compares the two copies' memory at the last tick both have a hash of.
void check_hash() {
    State& c = s();
    const std::uint32_t tick = c.their_hash_tick;
    if (tick == 0 || tick <= c.checked_tick || tick > c.hash_tick
        || c.hash_tick - tick >= kHashTicks * c.hashes.size()) {
        return;
    }
    c.checked_tick = tick;
    ++c.checks;
    if (c.hashes[tick / kHashTicks % c.hashes.size()] != c.their_hash && !c.differ) {
        c.differ = true;
        c.show_differ = true;
        log::error("co-op: the two games are no longer the same since tick {} or a little before", tick);
    } else if (!c.differ && tick % 3600 == 0) {
        log::info("co-op: the two games are the same at tick {}", tick);
    }
}

void take_pads(Reader r) {
    State& c = s();
    const auto ack = r.get<std::uint32_t>();
    const auto hash_tick = r.get<std::uint32_t>();
    const auto hash = r.get<std::uint64_t>();
    const auto delay = r.get<std::uint8_t>();
    const auto low = r.get<std::uint8_t>();
    const auto margin = r.get<std::uint16_t>();
    const auto first = r.get<std::uint32_t>();
    const auto count = r.get<std::uint8_t>();

    if (!r.ok || r.left.size() != count * sizeof(Pad)) {
        return;
    }
    // Not an older packet that came late.
    if (ack >= c.acked) {
        c.their_delay = delay;
        c.their_low = low;
        c.their_margin = static_cast<float>(margin) / 256.0f;
    }
    if (ack > c.acked && ack <= c.sent_to) {
        c.acked = ack;
    }
    if (hash_tick > c.their_hash_tick && hash_tick % kHashTicks == 0) {
        c.their_hash_tick = hash_tick;
        c.their_hash = hash;
        check_hash();
    }
    // Only the ticks that follow on from those here, and not too far ahead.
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint32_t tick = first + i;
        if (tick == c.have && tick < c.now + kAhead) {
            std::memcpy(c.theirs[tick % kRing].data(), r.left.data() + i * sizeof(Pad), sizeof(Pad));
            ++c.have;
        }
    }
    c.arrived.notify_all();
}

// The network's own thread, so that a copy that is loading still answers.
void run() {
    State& c = s();
    sockaddr_in from{};
    Type type{};
    Bytes body;
    Clock::time_point sent{};

    while (!c.stop.load()) {
        const bool got = receive(milliseconds(2), from, type, body);
        const std::lock_guard lock(c.mutex);
        if (got && same(from, c.peer)) {
            Reader r{body};
            if (r.get<std::uint32_t>() == c.session && r.ok) {
                c.heard = Clock::now();
                if (type == Type::Pads) {
                    take_pads(r);
                } else if (type == Type::Ready && c.local == 0) {
                    // The Start was lost.
                    send_to(c.peer, Writer(Type::Start).put(c.session).put(c.delay).bytes);
                } else if (type == Type::Bye) {
                    c.gone = true;
                    c.arrived.notify_all();
                }
            }
        }
        if (!c.gone && Clock::now() - c.heard > kLost) {
            c.gone = true;
            c.arrived.notify_all();
        }
        if (!c.gone && Clock::now() - sent >= kResend) {
            sent = Clock::now();
            send_pads();
        }
    }
}

// OPENRAC_COOP_PLAIN=1 leaves the pace and the delay as they start, for comparison.
bool evens_out() {
    static const bool plain = std::getenv("OPENRAC_COOP_PLAIN") != nullptr;
    return !plain;
}

// Sends this tick's pad: one for each tick, two when the delay goes up by one, none when it goes down.
void push_pad(State& c, Pad pad) {
    if (c.held) {
        pad[0] &= (*c.held)[0];  // active low: a press in either is a press
        pad[1] &= (*c.held)[1];
        c.held.reset();
    }
    const std::uint32_t delay = c.sent_to + 1 - c.now;
    int pads = 1;

    if (evens_out() && c.now >= c.quiet_until && c.their_low != kNoMargin) {
        if (c.their_low == 0 && delay < kMostDelay && c.now - c.delay_since >= 90) {
            pads = 2;
        } else if (c.their_low >= 3 && delay > kLeastDelay && c.now - c.delay_since >= 600) {
            pads = 0;
        }
    }
    if (pads != 1) {
        c.delay_since = c.now;
    }
    if (pads == 0) {
        c.held = pad;
    }
    for (; pads > 0; --pads) {
        c.mine[c.sent_to % kRing] = pad;
        ++c.sent_to;
    }
}

// Before a tick is played: this copy's margin, and how much slower it plays while it is ahead.
void measure_pace(State& c, std::uint32_t at) {
    const std::uint32_t margin = c.have > at ? c.have - at - 1 : 0;
    const bool short_of = c.have <= at;

    // The first two seconds after a load say nothing of the line.
    if (at < c.quiet_until) {
        c.low = c.low_next = kNoMargin;
        c.margin = static_cast<float>(margin);
        c.stretch = 1.0f;
        return;
    }
    // 0: the game had to wait. 1 and up: pads to spare.
    const auto seen = static_cast<std::uint8_t>(short_of ? 0u : std::min(margin + 1, 200u));

    c.low = std::min(c.low, seen);
    c.low_next = std::min(c.low_next, seen);
    if (at % 60 == 0) {
        c.low = c.low_next;
        c.low_next = kNoMargin;
    }
    c.margin += (static_cast<float>(margin) - c.margin) / 30.0f;
    if (!evens_out() || c.their_margin < 0.0f) {
        return;
    }
    const float ahead = ((c.their_margin - static_cast<float>(c.sent_to - c.now))
                         - (c.margin - static_cast<float>(c.their_delay))) * 0.5f;

    c.stretch = ahead > 0.25f ? 1.0f + std::min((ahead - 0.25f) * 0.03f, 0.05f) : 1.0f;
}

// Where the game keeps copies of its picture (deadrac_coop_picture_read), sorted, 8 bytes to a step.
// The game thread's alone.
std::vector<std::pair<std::uint32_t, std::uint32_t>> g_pictures;

std::uint64_t memory_hash() {
    const std::uint8_t* ram = deadrac_guest_base;
    std::uint64_t h = 0xcbf29ce484222325ull;
    // From the program's start to the end of the console's 32 MB.
    for (std::uint32_t at = 0x100000u; at < 0x2000000u; at += 8u) {
        // A copy of the picture is each PC's own.
        for (const auto& [first, last] : g_pictures) {
            if (at >= first && at < last) {
                at = last;
            }
        }
        if (at >= 0x2000000u) {
            break;
        }
        std::uint64_t v = 0;
        std::memcpy(&v, ram + at, 8);
        h = (h ^ v) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    return h;
}

}  // namespace

bool connect(const Request& request, std::string& why) {
    State& c = s();
    std::error_code error;
    fs::create_directories(request.cards, error);
    if (!(request.join.empty() ? host(request, why) : join(request, why))) {
        return false;
    }
    c.on = true;
    // The first ticks, before any pad can have arrived, have both at rest.
    c.mine.fill(kRest);
    c.theirs.fill(kRest);
    c.sent_to = c.have = c.acked = c.delay;
    c.heard = Clock::now();
    if (c.local == 0) {
        send_to(c.peer, Writer(Type::Start).put(c.session).put(c.delay).bytes);
    }
    c.thread = std::thread(run);
    say(c.local == 0 ? "Connected. You are player 1" : "Connected. You are player 2");
    return true;
}

void tick() {
    State& c = s();
    if (!c.on) {
        return;
    }
    // This PC's player: whatever pad, keys or mouse the controls give player 1 here.
    std::array<std::uint8_t, 18> report{};
    deadrac_pad_report(0, report.data());
    const std::uint32_t at = c.now + 1;
    const std::uint64_t hash = at % kHashTicks == 0 ? memory_hash() : 0;

    // OPENRAC_COOP_DUMP=TICK,TICK,...:PREFIX writes the game's memory at those ticks, to compare the two.
    static const char* const dump = std::getenv("OPENRAC_COOP_DUMP");
    if (dump != nullptr) {
        const char* prefix = std::strchr(dump, ':');
        for (const char* p = dump; prefix != nullptr && p != nullptr && p < prefix;) {
            if (std::strtoul(p, nullptr, 10) == at) {
                std::ofstream out(prefix + 1 + std::to_string(at) + ".ram", std::ios::binary);
                out.write(reinterpret_cast<const char*>(deadrac_guest_base), 0x2000000);
            }
            p = std::strchr(p, ',');
            p = p != nullptr ? p + 1 : nullptr;
        }
    }

    std::unique_lock lock(c.mutex);
    c.now = at;
    Pad pad{};
    std::copy_n(report.begin(), sizeof(Pad), pad.begin());
    push_pad(c, pad);
    if (at % kHashTicks == 0) {
        c.hashes[at / kHashTicks % c.hashes.size()] = hash;
        c.hash_tick = at;
        c.hash = hash;
        check_hash();
    }
    if (!c.gone) {
        send_pads();
    }
    measure_pace(c, at);
    const auto began = Clock::now();
    c.arrived.wait(lock, [&] { return c.have > at || c.gone; });
    const auto waited = Clock::now() - began;
    if (waited > milliseconds(250)) {
        c.quiet_until = at + 120;
    } else if (at >= c.quiet_until && waited > milliseconds(2)) {
        ++(waited > milliseconds(12) ? c.long_waits : c.short_waits);
        c.waited_ms += std::chrono::duration<double, std::milli>(waited).count();
    }
    if (waited > milliseconds(250)) {
        log::info("co-op: waited {} ms for the other player at tick {}",
                  std::chrono::duration_cast<milliseconds>(waited).count(), at);
    }
    const bool here = c.have > at;
    if (!here && c.gone) {
        static bool said = false;
        if (!said) {
            said = true;
            c.show_gone = true;
            say("Your friend has left; the game goes on without them");
        }
    }
    c.current[static_cast<std::size_t>(c.local)] = c.mine[at % kRing];
    c.current[static_cast<std::size_t>(1 - c.local)] = here ? c.theirs[at % kRing] : kRest;
}

float stretch() {
    return s().on ? s().stretch.load() : 1.0f;
}

std::string notice() {
    if (s().show_gone) {
        return "Your friend has left. Save, and start again to play together";
    }
    if (s().show_differ) {
        return "The two games no longer match. Player 1 should save, then both start again";
    }
    return {};
}

void close() {
    State& c = s();
    if (!c.on || !c.thread.joinable()) {
        return;
    }
    c.stop = true;
    c.thread.join();
    log::info("co-op: {} comparisons of the two games' memory up to tick {} of {}, {}{}", c.checks, c.checked_tick,
              c.now, c.differ ? "they came apart" : "all the same", c.gone ? "; the other player had left" : "");
    log::info("co-op: stood still for a late packet {} times under 12 ms and {} times longer, {:.0f} ms in all; "
              "controls {} ticks behind at the end", c.short_waits, c.long_waits, c.waited_ms, c.sent_to - c.now);
    for (int i = 0; i < 3; ++i) {
        send_to(c.peer, Writer(Type::Bye).put(c.session).bytes);
    }
    closesocket(c.socket);
    c.socket = INVALID_SOCKET;
}

}  // namespace deadrac::program::coop

extern "C" {

void deadrac_coop_picture_read(uint32_t at, uint32_t bytes) {
    using namespace deadrac::program::coop;
    at &= 0x01FFFFFFu;
    if (!s().on || bytes == 0 || bytes > 0x400000u) {
        return;
    }
    const std::pair<std::uint32_t, std::uint32_t> range{at & ~7u, (at + bytes + 7u) & ~7u};
    if (std::find(g_pictures.begin(), g_pictures.end(), range) == g_pictures.end()) {
        g_pictures.push_back(range);
        std::sort(g_pictures.begin(), g_pictures.end());
    }
}

int deadrac_coop_on(void) {
    return deadrac::program::coop::s().on ? 1 : 0;
}

int deadrac_coop_local_port(void) {
    return deadrac::program::coop::s().local;
}

int deadrac_coop_pad(int port, uint8_t out[18]) {
    using namespace deadrac::program::coop;
    if (!s().on || port < 0 || port > 1) {
        return 0;
    }
    // The twelve pressures follow from the buttons, as lib/pad.c gives them.
    static constexpr std::array<unsigned, 12> bit{5, 7, 4, 6, 12, 13, 14, 15, 10, 11, 8, 9};
    const Pad& pad = s().current[static_cast<std::size_t>(port)];
    const unsigned buttons = pad[0] | static_cast<unsigned>(pad[1]) << 8;
    std::copy(pad.begin(), pad.end(), out);
    for (std::size_t i = 0; i < bit.size(); ++i) {
        out[6 + i] = (buttons >> bit[i]) & 1u ? 0 : 0xFF;
    }
    return 1;
}
}
