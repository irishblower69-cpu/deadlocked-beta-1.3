// SPDX-License-Identifier: GPL-3.0-or-later
//
// See coop_start.h.

#include "program/coop_start.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <random>
#include <utility>

#include "common/log.h"
#include "program/program.h"

namespace deadrac::program::coop_start {

namespace {

namespace fs = std::filesystem;

constexpr int kPort = 27465;

struct State {
    Status status;
    int ticks = 0;
#ifdef _WIN32
    HANDLE process = nullptr;
    HANDLE job = nullptr;
#endif
};

State& s() {
    static State state;
    return state;
}

// What a player types goes on a command line: letters, digits and the marks of an address only.
std::string only(const std::string& text, const char* marks) {
    std::string out;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) != 0 || std::string(marks).find(c) != std::string::npos) {
            out += c;
        }
    }
    return out;
}

fs::path said_path() {
    return g_options.data / "co-op-status.txt";
}

void fail(const std::string& why) {
    s().status.stage = Stage::Failed;
    s().status.line = why;
    log::warn("co-op menu: {}", why);
}

#ifdef _WIN32

void close_handles() {
    State& c = s();
    if (c.process != nullptr) {
        CloseHandle(c.process);
        c.process = nullptr;
    }
    if (c.job != nullptr) {
        CloseHandle(c.job);
        c.job = nullptr;
    }
}

std::wstring quoted(const fs::path& path) {
    std::wstring text = path.wstring();
    // A backslash before the closing quote would escape it.
    while (!text.empty() && text.back() == L'\\') {
        text.pop_back();
    }
    return L" \"" + text + L"\"";
}

bool start(const char* cards, const std::string& what) {
    State& c = s();
    wchar_t exe[MAX_PATH * 4]{};
    GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));

    fs::path own = fs::absolute(g_options.cards);
    if (!own.has_filename()) {
        own = own.parent_path();
    }
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --data" + quoted(fs::absolute(g_options.data)) + L" --levels"
                        + quoted(fs::absolute(g_options.levels)) + L" --cards" + quoted(own.parent_path() / cards)
                        + L" --window " + std::wstring(what.begin(), what.end());

    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    const HANDLE said = CreateFileW(
        said_path().c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &inherit,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr
    );
    if (said == INVALID_HANDLE_VALUE) {
        fail("the data folder cannot be written to");
        return false;
    }

    // Until it is connected the waiting copy ends with this one, however this one ends.
    c.job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(c.job, JobObjectExtendedLimitInformation, &limit, sizeof limit);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = said;
    si.hStdError = said;
    PROCESS_INFORMATION pi{};
    const BOOL made = CreateProcessW(
        nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi
    );
    CloseHandle(said);
    if (made == 0) {
        fail("the co-op game could not be started (error " + std::to_string(GetLastError()) + ")");
        close_handles();
        return false;
    }
    AssignProcessToJobObject(c.job, pi.hProcess);
    AllowSetForegroundWindow(pi.dwProcessId);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    c.process = pi.hProcess;
    c.status.stage = Stage::Waiting;
    c.ticks = 0;
    log::info("co-op menu: started the co-op game (process {})", pi.dwProcessId);
    return true;
}

#else

void close_handles() {}

bool start(const char*, const std::string&) {
    fail("only on Windows: start the game with --coop-host or --coop-join");
    return false;
}

#endif

}  // namespace

bool host() {
    State& c = s();
    if (c.status.stage == Stage::Waiting || c.status.stage == Stage::Connected) {
        return false;
    }
    c.status = {};
    c.status.hosting = true;
    c.status.code = std::to_string(100000 + std::random_device{}() % 900000);
    c.status.line = "Starting";
    return start("cards-coop", "--coop-host " + std::to_string(kPort) + " --coop-code " + c.status.code);
}

bool join(const std::string& address, const std::string& code) {
    State& c = s();
    if (c.status.stage == Stage::Waiting || c.status.stage == Stage::Connected) {
        return false;
    }
    c.status = {};
    const std::string to = only(address, ".:-");
    const std::string with = only(code, "");
    if (to.empty() || with.empty()) {
        fail("type your friend's address and the join code first");
        return false;
    }
    c.status.line = "Starting";
    return start("cards-coop-joined", "--coop-join " + to + " --coop-code " + with);
}

void cancel() {
#ifdef _WIN32
    if (s().status.stage == Stage::Waiting && s().process != nullptr) {
        TerminateProcess(s().process, 0);  // the copy this menu started
    }
#endif
    close_handles();
    s().status = {};
}

const Status& poll() {
    State& c = s();
    if (c.status.stage != Stage::Waiting || c.ticks++ % 10 != 0) {
        return c.status;
    }

    bool ended = false;
#ifdef _WIN32
    ended = WaitForSingleObject(c.process, 0) == WAIT_OBJECT_0;
#endif
    std::ifstream in(said_path());
    constexpr std::string_view kMark = "co-op: ";
    bool connected = false;
    for (std::string line; std::getline(in, line);) {
        const std::size_t at = line.find(kMark);
        if (at == std::string::npos) {
            continue;
        }
        std::string text = line.substr(at + kMark.size());
        while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) {
            text.pop_back();
        }
        connected = connected || text.starts_with("Connected");
        c.status.line = std::move(text);
    }

    if (ended) {
        fail(c.status.line == "Starting" ? "the co-op game closed before it could start" : c.status.line);
        close_handles();
    } else if (connected) {
#ifdef _WIN32
        // It goes on without this copy from here.
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION none{};
        SetInformationJobObject(c.job, JobObjectExtendedLimitInformation, &none, sizeof none);
#endif
        close_handles();
        c.status.stage = Stage::Connected;
    }
    return c.status;
}

const std::vector<std::string>& addresses() {
    static const std::vector<std::string> found = [] {
        std::vector<std::string> out;
#ifdef _WIN32
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            return out;
        }
        // The address this PC uses to reach `target`: connecting a UDP socket sends nothing. The PC's other
        // addresses (a virtual machine's network) are no use to a friend and are left out.
        const auto towards = [](const char* target) {
            const SOCKET probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            sockaddr_in to{};
            sockaddr_in own{};
            int size = sizeof own;
            char text[INET_ADDRSTRLEN]{};
            to.sin_family = AF_INET;
            to.sin_port = htons(static_cast<u_short>(kPort));
            inet_pton(AF_INET, target, &to.sin_addr);
            if (connect(probe, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0
                && getsockname(probe, reinterpret_cast<sockaddr*>(&own), &size) == 0) {
                inet_ntop(AF_INET, &own.sin_addr, text, sizeof text);
            }
            closesocket(probe);
            return std::pair{std::string(text), ntohl(own.sin_addr.s_addr)};
        };
        // Tailscale gives out 100.64.0.0/10, and answers names at 100.100.100.100 itself.
        const auto [tail, tail_ip] = towards("100.100.100.100");
        // With Tailscale off this is the home address, which is listed below.
        const bool tailscale = (tail_ip >> 22) == (0x64400000u >> 22);
        if (tailscale) {
            out.push_back(tail + "  (Tailscale, works over the internet)");
        }
        const auto [home, home_ip] = towards("192.0.2.1");
        if (home_ip != 0 && (home_ip >> 24) != 127 && !(tailscale && home == tail)) {
            out.push_back(home + "  (only inside your home network)");
        }
#endif
        return out;
    }();
    return found;
}

}  // namespace deadrac::program::coop_start
