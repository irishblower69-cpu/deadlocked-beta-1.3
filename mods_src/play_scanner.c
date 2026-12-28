/* The play scanner: while its switch is on it writes down which of the game's functions run, with what Ratchet
 * does at the time, in scans\scan-DATE.txt beside the mods folder. "Scan report.cmd" makes the report. It only
 * reads: the game's thread is stopped for a few hundredths of a millisecond, its stack is copied, it goes on, and
 * the copy is read here. So a function is seen when the game is in it at one of those moments (about 400 a
 * second): short, rare ones can be missed. F9 marks a moment. While the picture stands still (no frame for 120 ms)
 * the thread that draws is read as well, and a P line says how long it was and what both threads were in. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>

#include "rac4/mod_api.h"
#include "weapons.h"
#pragma comment(lib, "user32")

#define STACK_MAX 0x20000u
#define SLACK 0x10000u
#define SLOTS 65536u       /* a power of two */
#define FRAMES 96
#define WINDOW_MS 500
#define PAUSE_MS 120      /* no frame for this long is a pause */
#define PAUSE_FUNCS 512
#define FILE_MAX (100ll << 20) /* about five hours */

static const char* const NAME = "Play scanner";
static const Rac4HostApi* api;

/* What the game's side last saw; plain numbers, each written by the game's thread only. */
static struct Now {
    volatile LONG level, state, held, buttons, animation, mark, ticks, slowest_us;
    volatile float health, ammo;
} now;

typedef struct Count { unsigned rva, self, total, seen; } Count;
/* A function seen during a pause: in how many of its samples, and how deep in the calls (added up). */
typedef struct Paused { unsigned rva, times, depth; } Paused;
typedef struct Edge { unsigned child, parent, count; } Edge;

static HANDLE game_thread, scan_thread, render_thread;
static volatile LONGLONG last_frame; /* GetTickCount64 at the last frame */
static Paused paused[2][PAUSE_FUNCS]; /* the game's thread, the one that draws */
static unsigned paused_samples[2];
static volatile LONG running;
static FILE* out;
static Count counts[SLOTS];
static Edge edges[SLOTS];
static unsigned char* copy_of_stack;
static DWORD64 image, image_end;
static unsigned sample_no, failed;

static Count* count_of(unsigned rva) {
    unsigned i = (rva * 2654435761u) & (SLOTS - 1), n;

    for (n = 0; n < 64; ++n, i = (i + 1) & (SLOTS - 1)) {
        if (counts[i].rva == rva) return &counts[i];
        if (counts[i].rva == 0) { counts[i].rva = rva; return &counts[i]; }
    }
    return NULL;
}

static void add_edge(unsigned child, unsigned parent) {
    unsigned i = ((child * 2654435761u) ^ (parent * 40503u)) & (SLOTS - 1), n;

    for (n = 0; n < 64; ++n, i = (i + 1) & (SLOTS - 1)) {
        if (edges[i].child == 0) { edges[i].child = child; edges[i].parent = parent; }
        if (edges[i].child == child && edges[i].parent == parent) { ++edges[i].count; return; }
    }
}

/* The start of the whole function: a function may be cut in parts, each with a row that names the first. */
static unsigned start_of(DWORD64 base, PRUNTIME_FUNCTION row) {
    int n;

    for (n = 0; n < 32; ++n) {
        const unsigned char* info = (const unsigned char*)(base + row->UnwindData);

        if (!((info[0] >> 3) & UNW_FLAG_CHAININFO)) break;
        row = (PRUNTIME_FUNCTION)(info + 4 + ((info[2] + 1) & ~1) * 2);
    }
    return row->BeginAddress;
}

static void add_paused(int which, const unsigned* chain, int length) {
    int n, i;

    ++paused_samples[which];
    for (n = 0; n < length; ++n) {
        for (i = 0; i < n && chain[i] != chain[n]; ++i) {}
        if (i < n) continue; /* once a sample */
        for (i = 0; i < PAUSE_FUNCS && paused[which][i].rva != 0 && paused[which][i].rva != chain[n]; ++i) {}
        if (i == PAUSE_FUNCS) continue;
        paused[which][i].rva = chain[n];
        ++paused[which][i].times;
        paused[which][i].depth += (unsigned)(length - n);
    }
}

/* The thread that draws, by the name the game gives it; NULL when it has none. */
static HANDLE find_render_thread(void) {
    typedef HRESULT(WINAPI * GetName)(HANDLE, PWSTR*);
    const GetName get_name = (GetName)(void*)GetProcAddress(GetModuleHandleA("kernel32"), "GetThreadDescription");
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 t = {sizeof t};
    HANDLE found = NULL;
    BOOL more;

    if (all == INVALID_HANDLE_VALUE) return NULL;
    for (more = get_name != NULL && Thread32First(all, &t); more && found == NULL; more = Thread32Next(all, &t)) {
        HANDLE h;
        PWSTR name = NULL;

        if (t.th32OwnerProcessID != GetCurrentProcessId()) continue;
        h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, t.th32ThreadID);
        if (h == NULL) continue;
        if (get_name(h, &name) >= 0 && name != NULL) {
            if (wcscmp(name, L"Render") == 0) found = h;
            LocalFree(name);
        }
        if (found == NULL) CloseHandle(h);
    }
    CloseHandle(all);
    return found;
}

/* `counted`: for the functions of the half second; `pause`: for the pause going on. */
static void take_sample(HANDLE thread, int counted, int pause) {
    static CONTEXT c;
    unsigned chain[FRAMES];
    int length = 0;
    MEMORY_BASIC_INFORMATION m;
    DWORD64 low, high, delta;
    unsigned char* copy = copy_of_stack + 64;
    SIZE_T size = 0;
    unsigned child = 0;
    int depth;

    c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    /* Nothing between these two may wait for a lock: the game's thread may hold it. */
    if (SuspendThread(thread) == (DWORD)-1) { ++failed; return; }
    if (GetThreadContext(thread, &c) && VirtualQuery((void*)c.Rsp, &m, sizeof m) && m.State == MEM_COMMIT) {
        size = (SIZE_T)((DWORD64)m.BaseAddress + m.RegionSize - c.Rsp);
        if (size > STACK_MAX) size = STACK_MAX;
        CopyMemory(copy, (void*)c.Rsp, size);
    }
    ResumeThread(thread);
    if (size == 0) { ++failed; return; }

    if (counted) ++sample_no;
    low = c.Rsp;
    high = low + size;
    delta = (DWORD64)copy - low;
    c.Rsp += delta;
#define MOVE(r) if (c.r >= low && c.r < high) c.r += delta
    __try {
        for (depth = 0; depth < FRAMES; ++depth) {
            DWORD64 base, frame;
            void* data;
            PRUNTIME_FUNCTION row;

            MOVE(Rbp); MOVE(Rbx); MOVE(Rsi); MOVE(Rdi); MOVE(R12); MOVE(R13); MOVE(R14); MOVE(R15);
            /* A return address may be the first byte of what follows the call. */
            row = c.Rip ? RtlLookupFunctionEntry(c.Rip - (depth != 0), &base, NULL) : NULL;
            if (c.Rip >= image && c.Rip < image_end) {
                const unsigned rva = row ? start_of(base, row) : (unsigned)(c.Rip - image);
                Count* n = counted ? count_of(rva) : NULL;

                chain[length++] = rva;
                if (n != NULL) {
                    if (child == 0) ++n->self;
                    if (n->seen != sample_no) { n->seen = sample_no; ++n->total; }
                }
                if (counted && child != 0 && child != rva) add_edge(child, rva);
                child = rva;
            }
            if (row == NULL) {
                if (depth != 0) break; /* only the function in hand may be one without a row */
                c.Rip = *(DWORD64*)c.Rsp;
                c.Rsp += 8;
            } else {
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, row, &c, &data, &frame, NULL);
            }
            if (c.Rip == 0 || c.Rsp < (DWORD64)copy || c.Rsp >= (DWORD64)copy + size) break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ++failed;
    }
    if (pause) add_paused(!counted, chain, length);
}

/* One line for a pause that has ended, then what each thread was in: its functions, the times and the depth. */
static void write_pause(double at, unsigned ms) {
    int which, i;

    fprintf(out, "P %.2f ms=%u level=%ld", at, ms, now.level);
    for (which = 0; which < 2; ++which) {
        fprintf(out, " %s=%u", which ? "draw" : "game", paused_samples[which]);
        for (i = 0; i < PAUSE_FUNCS && paused[which][i].rva != 0; ++i) {
            const Paused* p = &paused[which][i];

            if (p->times * 5 >= paused_samples[which]) fprintf(out, ",%x:%u:%u", p->rva, p->times, p->depth / p->times);
        }
    }
    fputc('\n', out);
    fflush(out);
    ZeroMemory(paused, sizeof paused);
    ZeroMemory(paused_samples, sizeof paused_samples);
}

/* One line of what went on in the last half second and one of the functions seen in it. */
static void write_window(double at, unsigned samples) {
    unsigned i;
    const LONG buttons = InterlockedExchange(&now.buttons, 0), ticks = InterlockedExchange(&now.ticks, 0);
    const LONG slowest = InterlockedExchange(&now.slowest_us, 0);

    fprintf(out, "W %.2f level=%ld state=%ld anim=%ld held=%ld buttons=%lx health=%.1f ammo=%.0f ticks=%ld slowest=%.1f mark=%ld samples=%u\nF",
            at, now.level, now.state, now.animation, now.held, buttons, now.health, now.ammo, ticks, slowest / 1000.0,
            now.mark, samples);
    for (i = 0; i < SLOTS; ++i) {
        if (counts[i].total != 0) fprintf(out, " %x:%u:%u", counts[i].rva, counts[i].self, counts[i].total);
    }
    fputc('\n', out);
    ZeroMemory(counts, sizeof counts);
    fflush(out);
}

static void write_edges(void) {
    unsigned i;

    fputs("C", out);
    for (i = 0; i < SLOTS; ++i) {
        if (edges[i].count != 0) fprintf(out, " %x<%x:%u", edges[i].child, edges[i].parent, edges[i].count);
    }
    fputc('\n', out);
    ZeroMemory(edges, sizeof edges);
    fflush(out);
}

static DWORD WINAPI scan(void* unused) {
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 2 /* high resolution */, TIMER_ALL_ACCESS);
    const ULONGLONG begun = GetTickCount64();
    ULONGLONG window = begun, wrote_edges = begun;
    unsigned first = 0;
    LONGLONG pause_from = 0;

    (void)unused;
    render_thread = find_render_thread();
    while (running) {
        LARGE_INTEGER wait;
        ULONGLONG t;

        wait.QuadPart = -20000; /* 2 ms */
        if (timer != NULL && SetWaitableTimer(timer, &wait, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, 100);
        else Sleep(2);
        t = GetTickCount64();
        {
            const LONGLONG shown = last_frame;
            const int pause = shown != 0 && (LONGLONG)t - shown >= PAUSE_MS;

            if (pause_from != 0 && shown != pause_from) {
                write_pause((pause_from - (LONGLONG)begun) / 1000.0, (unsigned)(shown - pause_from));
                pause_from = 0;
            }
            if (pause) pause_from = shown;
            take_sample(game_thread, 1, pause);
            if (pause && render_thread != NULL) take_sample(render_thread, 0, 1);
        }
        if (t - window >= WINDOW_MS) {
            write_window((t - begun) / 1000.0, sample_no - first);
            first = sample_no;
            window = t;
            if (t - wrote_edges >= 30000) { write_edges(); wrote_edges = t; }
            if (_ftelli64(out) > FILE_MAX) { fputs("X the file is full\n", out); break; }
        }
    }
    write_window((GetTickCount64() - begun) / 1000.0, sample_no - first);
    write_edges();
    fprintf(out, "E samples=%u failed=%u\n", sample_no, failed);
    fclose(out);
    if (timer != NULL) CloseHandle(timer);
    if (render_thread != NULL) CloseHandle(render_thread);
    render_thread = NULL;
    return 0;
}

static void start(void) {
    char path[MAX_PATH], exe[MAX_PATH], line[MAX_PATH + 64], *cut;
    HMODULE self = NULL;
    SYSTEMTIME s;
    IMAGE_NT_HEADERS* pe;
    int n;

    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (const char*)start, &self);
    GetModuleFileNameA(self, path, sizeof path);
    for (n = 0; n < 2; ++n) if ((cut = strrchr(path, '\\')) != NULL) *cut = 0; /* the folder above mods */
    if (strlen(path) > MAX_PATH - 48) return;
    strcat(path, "\\scans");
    CreateDirectoryA(path, NULL);
    GetLocalTime(&s);
    snprintf(path + strlen(path), 40, "\\scan-%04d-%02d-%02d_%02d-%02d-%02d.txt", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute, s.wSecond);

    image = (DWORD64)GetModuleHandleA(NULL);
    pe = (IMAGE_NT_HEADERS*)(image + ((IMAGE_DOS_HEADER*)image)->e_lfanew);
    image_end = image + pe->OptionalHeader.SizeOfImage;
    GetModuleFileNameA(NULL, exe, sizeof exe);
    if (copy_of_stack == NULL) copy_of_stack = VirtualAlloc(NULL, STACK_MAX + SLACK, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (copy_of_stack == NULL || (out = fopen(path, "w")) == NULL) {
        api->log_info(NAME, "the scan's file cannot be written");
        return;
    }
    fprintf(out, "H play scanner 2\nH exe=%s\nH stamp=%lx\nH cross=4000 window=%d\n", exe, pe->FileHeader.TimeDateStamp, WINDOW_MS);
    ZeroMemory(counts, sizeof counts);
    ZeroMemory(edges, sizeof edges);
    now.buttons = now.ticks = now.slowest_us = now.mark = 0;
    ZeroMemory(paused, sizeof paused);
    ZeroMemory(paused_samples, sizeof paused_samples);
    sample_no = failed = 0;
    last_frame = 0;
    if (game_thread == NULL) {
        game_thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId());
    }
    running = 1;
    scan_thread = game_thread != NULL ? CreateThread(NULL, 0, scan, NULL, 0, NULL) : NULL;
    if (scan_thread == NULL) { running = 0; fclose(out); api->log_info(NAME, "the scan cannot start"); return; }
    SetThreadPriority(scan_thread, THREAD_PRIORITY_ABOVE_NORMAL);
    snprintf(line, sizeof line, "scan started: %s", strrchr(path, '\\') + 1);
    api->log_info(NAME, line);
}

static void stop(void) {
    if (scan_thread == NULL) return;
    running = 0;
    WaitForSingleObject(scan_thread, 3000);
    CloseHandle(scan_thread);
    scan_thread = NULL;
    api->log_info(NAME, "scan stopped");
}

static void on_frame(void* event_data, void* user_data) {
    static LARGE_INTEGER last, rate;
    static int was_down, tried;
    LARGE_INTEGER t;
    DWORD owner = 0;
    int down;

    (void)event_data;
    (void)user_data;
    if (scan_thread == NULL && !tried) { tried = 1; start(); }
    if (scan_thread == NULL) return;
    tried = 0;
    QueryPerformanceCounter(&t);
    if (rate.QuadPart == 0) QueryPerformanceFrequency(&rate);
    if (last.QuadPart != 0) {
        const LONG us = (LONG)min((t.QuadPart - last.QuadPart) * 1000000 / rate.QuadPart, 100000000);

        if (us > now.slowest_us) now.slowest_us = us;
    }
    last = t;
    last_frame = (LONGLONG)GetTickCount64();
    InterlockedIncrement(&now.ticks);
    now.level = api->loaded_level();
    down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (down && !was_down) {
        GetWindowThreadProcessId(GetForegroundWindow(), &owner);
        if (owner == GetCurrentProcessId()) {
            char line[32];

            snprintf(line, sizeof line, "mark %ld", InterlockedIncrement(&now.mark));
            api->log_info(NAME, line);
        }
    }
    was_down = down;
}

static void on_player_tick(void* event_data, void* user_data) {
    const Rac4PlayerEvent* e = event_data;
    uint32_t pad = 0, buttons = 0;
    int32_t v = 0;
    float ammo = 0;
    int i;

    (void)user_data;
    now.health = e->health;
    if (api->read_guest(e->player + 0x2F00, &pad, sizeof pad) && api->read_guest(pad + 0x1A0, &buttons, sizeof buttons)) {
        InterlockedOr(&now.buttons, (LONG)(buttons & 0xFFFF));
    }
    if (api->read_guest(e->player + 0x25CC, &v, sizeof v)) now.state = v;
    if (api->read_guest(e->player + 0x25D8, &v, sizeof v)) now.animation = v;
    if (api->read_guest(e->player + 0x2674, &v, sizeof v)) now.held = v;
    for (i = 0; i < WEAPONS; ++i) {
        Weapon w;

        if (read_weapon(api, i, &w)) ammo += w.ammo;
    }
    now.ammo = ammo;
}

static void on_toggle(int on) {
    if (!on) stop();
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Play scanner (records functions and errors)", "1.0", stop, "For mod makers", 0, on_toggle};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_FRAME_START, on_frame, NULL);
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
