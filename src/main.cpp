// Entry points. EEex loads this DLL when the game starts and calls the two
// exported functions at the bottom.
#include <windows.h>

#include <algorithm>
#include <string>

#include "engine.h"
#include "gamepad.h"
#include "log.h"
#include "walk.h"
#ifdef BGCUI_SELF_TEST
#include "../tests/measure.h"
#endif

namespace {

HMODULE g_module = nullptr;
bool g_running = false;
int g_deadZone = stick::kDefaultDeadZonePercent;
Gamepad g_gamepad;
StickWalk g_walk;

using GameFunction = void(__fastcall*)(void*);
GameFunction g_gameActivated = nullptr;
GameFunction g_gameUpdate = nullptr;
GameFunction g_gameThink = nullptr;
GameFunction g_gameTurn = nullptr;

std::wstring besideDll(const wchar_t* name) {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    const std::wstring full = path;
    return full.substr(0, full.find_last_of(L"\\/") + 1) + name;
}

void update() {
#ifdef BGCUI_SELF_TEST
    // Walks by itself with a rest after each part. Then a script click-walks.
    static int tick = 0;
    struct Part {
        int x, y, updates, percent = 97;
    };
    static const Part kParts[] = {{0, 0, 60}, {1, -1, 45}, {0, 0, 15}, {1, 0, 90}, {0, 0, 15},
                                  {1, 1, 45}, {0, 0, 15}, {-1, 0, 90}, {0, 0, 15}, {0, 1, 30},
                                  {0, 0, 15}, {0, -1, 30}, {0, 0, 15}, {-1, 0, 60, 30},
                                  {0, 0, 15}, {1, 0, 60, 45}, {0, 0, 15}, {1, 0, 60, 60}};
    Part now{};
    if (engine::game() && engine::game().visibleArea()) {
        int left = tick++;
        for (const Part& part : kParts) {
            if (left < part.updates) {
                now = part;
                break;
            }
            left -= part.updates;
        }
    }
    g_walk.update(static_cast<int16_t>(now.x * now.percent * 327),
                  static_cast<int16_t>(now.y * now.percent * 327),
                  g_deadZone);
    measure::leader();
#else
    g_gamepad.update();
    g_walk.update(g_gamepad.leftX(), g_gamepad.leftY(), g_deadZone);
#endif
}

int reportFault(EXCEPTION_POINTERS* info) {
    auto address = static_cast<uint8_t*>(info->ExceptionRecord->ExceptionAddress);
    logfile::write("Error %08lX at game offset %llX. Stick walking is off until the next start.",
                   info->ExceptionRecord->ExceptionCode,
                   static_cast<unsigned long long>(address - engine::g_base));
    return EXCEPTION_EXECUTE_HANDLER;
}

void __fastcall onWorldActivated(void* screen) {
    g_gameActivated(screen);
    g_walk.worldActivated();
}

void __fastcall onWorldUpdate(void* screen) {
    g_gameUpdate(screen);
    if (!g_running) return;
    __try {
        update();
    } __except (reportFault(GetExceptionInformation())) {
        g_running = false;
    }
}

void __fastcall onCharacterThink(void* character) {
    if (g_running) g_walk.think({character}, g_gameThink);
    else g_gameThink(character);
}

void __fastcall onCharacterTurn(void* character) {
    if (g_running) g_walk.turn({character}, g_gameTurn);
    else g_gameTurn(character);
}

// Puts our function in the game's table, in place of the one that is there.
bool replaceEntry(size_t slot, GameFunction ours) {
    auto entry = engine::ptrAt<GameFunction>(engine::g_base, slot);
    DWORD old = 0;
    if (!VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &old)) return false;
    *entry = ours;
    VirtualProtect(entry, sizeof(*entry), old, &old);
    return true;
}

void start() {
    logfile::open(besideDll(L"bg-console-ui.log"));
    logfile::write("bg-console-ui, built " __DATE__ " " __TIME__);

    const std::wstring settings = besideDll(L"bg-console-ui.ini");
    const auto setting = [&](const wchar_t* name, int fallback) {
        return static_cast<int>(
            GetPrivateProfileIntW(L"Controls", name, fallback, settings.c_str()));
    };
    const bool enabled = setting(L"StickWalking", 1) != 0;
    g_deadZone = std::clamp(setting(L"DeadZonePercent", stick::kDefaultDeadZonePercent), 0, 90);
    g_walk.smoothWalls = setting(L"SmoothWalls", 1) != 0;
    g_walk.consoleFootsteps = setting(L"ConsoleFootsteps", 0) != 0;
    logfile::write("Stick walking %s, dead zone %d%%, smooth walls %s, console footsteps %s",
                   enabled ? "on" : "off", g_deadZone, g_walk.smoothWalls ? "on" : "off",
                   g_walk.consoleFootsteps ? "on" : "off");
    if (!enabled) return;

    if (!engine::attach()) {
        logfile::write("This is not the game version this mod was made for (2.7.3.0), "
                       "so nothing was changed");
        return;
    }
    if (!g_gamepad.init()) return;

    g_gameActivated = engine::at<GameFunction>(engine::g_base, engine::kWorldActivatedSlot);
    g_gameUpdate = engine::at<GameFunction>(engine::g_base, engine::kWorldUpdateSlot);
    g_gameThink = engine::at<GameFunction>(engine::g_base, engine::kCharacterThinkSlot);
    g_gameTurn = engine::at<GameFunction>(engine::g_base, engine::kCharacterTurnSlot);
    if (!replaceEntry(engine::kCharacterThinkSlot, onCharacterThink) ||
        !replaceEntry(engine::kCharacterTurnSlot, onCharacterTurn) ||
        !replaceEntry(engine::kWorldActivatedSlot, onWorldActivated) ||
        !replaceEntry(engine::kWorldUpdateSlot, onWorldUpdate)) {
        logfile::write("Could not connect to the game");
        return;
    }
#ifdef BGCUI_SELF_TEST
    measure::start();
#endif
    g_running = true;
    logfile::write("Ready");
}

}  // namespace

extern "C" __declspec(dllexport) void InitBindings(void*) { start(); }
extern "C" __declspec(dllexport) void OpenBindings() {}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
    }
    return TRUE;
}
