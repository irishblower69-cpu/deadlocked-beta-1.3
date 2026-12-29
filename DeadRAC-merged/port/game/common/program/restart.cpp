// SPDX-License-Identifier: GPL-3.0-or-later
//
// See restart.h.

#include "program/restart.h"

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>

#include <string>
#endif

#include "common/log.h"

namespace deadrac::program {

bool restart_game() {
#ifdef _WIN32
    // Scripted presses would act again in the new process.
    for (const char* name : {"OPENRAC_PRESS", "OPENRAC_RAC4_NEXT", "OPENRAC_SAVESTATE_LOAD", "OPENRAC_SAVESTATE_SAVE"}) {
        SetEnvironmentVariableA(name, nullptr);
    }

    std::wstring line = GetCommandLineW();
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    // Out of this process's job, if it is in one: a job that closes with this process would take the
    // new one with it. A job that allows no breakaway refuses it.
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_BREAKAWAY_FROM_JOB, nullptr, nullptr, &si, &pi)
        && !CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        log::error("restart: the game could not be started again (error {})", GetLastError());
        return false;
    }
    log::info("restart: started the game again (process {}); closing this one", pi.dwProcessId);
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    SDL_Event quit;
    SDL_zero(quit);
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
    return true;
#else
    log::warn("restart: close the game and start it again");
    return false;
#endif
}

}  // namespace deadrac::program
