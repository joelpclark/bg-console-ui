// Entry points. EEex loads this DLL when the game starts and calls the two
// exported functions at the bottom.
#include <windows.h>

#include <algorithm>
#include <string>

#include "engine.h"
#include "gamepad.h"
#include "log.h"
#include "menus.h"
#include "walk.h"
#ifdef BGCUI_SELF_TEST
#include "../tests/measure.h"
#include "../tests/pretend.h"
#endif

namespace {

using engine::at;

HMODULE g_module = nullptr;
bool g_running = false;
int g_deadZone = stick::kDefaultDeadZonePercent;
Gamepad g_gamepad;
StickWalk g_walk;
MenuControl g_menus;
bool g_walkOn = false;
bool g_menusOn = false;
#ifdef BGCUI_SELF_TEST
bool g_testMenus = false;
#endif

using GameFunction = void(__fastcall*)(void*);
GameFunction g_gameActivated = nullptr;
GameFunction g_gameDrawMenus = nullptr;
// What the game's tables held before, for each screen in ui::kScreenTables.
GameFunction g_gameUpdate[std::size(ui::kScreenTables)] = {};
GameFunction g_gameThink = nullptr;
GameFunction g_gameTurn = nullptr;

std::wstring besideDll(const wchar_t* name) {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    const std::wstring full = path;
    return full.substr(0, full.find_last_of(L"\\/") + 1) + name;
}

void walk() {
#ifdef BGCUI_SELF_TEST
    if (g_testMenus) return g_walk.update(0, 0, g_deadZone);
    // Walks by itself, again and again, once the whole party is there (see
    // tests/playground). Each part is followed by a rest.
    static int tick = 0, together = 0;
    struct Part {
        int x, y, updates, percent = 97;
    };
    static const Part kParts[] = {{1, 0, 120}, {0, -1, 60}, {-1, 0, 120},     {0, 1, 60},
                                  {1, 1, 60},  {-1, -1, 60}, {1, 0, 90, 35},  {-1, 0, 90, 35},
                                  {1, 0, 90, 60}, {-1, 0, 90, 60}};
    constexpr int kRest = 60;
    Part now{};
    const engine::Game game = engine::game();
    const bool ready = game && game.visibleArea() && game.selectedIds().size() == 6;
    together = ready ? together + 1 : 0;
    if (together > 90) {
        int left = tick++;
        for (size_t i = 0;; i = (i + 1) % std::size(kParts)) {
            if (left < kParts[i].updates) now = kParts[i];
            left -= kParts[i].updates + kRest;
            if (left < 0) break;
        }
    }
    g_walk.update(static_cast<int16_t>(now.x * now.percent * 327),
                  static_cast<int16_t>(now.y * now.percent * 327),
                  g_deadZone);
    measure::party(now.x, now.y, now.percent);
#else
    const bool still = g_menus.inUse();
    g_walk.update(still ? int16_t{0} : g_gamepad.leftX(), still ? int16_t{0} : g_gamepad.leftY(),
                  g_deadZone);
#endif
}

int reportFault(EXCEPTION_POINTERS* info) {
    auto address = static_cast<uint8_t*>(info->ExceptionRecord->ExceptionAddress);
    logfile::write("Error %08lX at game offset %llX. The controller is off until the next start.",
                   info->ExceptionRecord->ExceptionCode,
                   static_cast<unsigned long long>(address - engine::g_base));
    return EXCEPTION_EXECUTE_HANDLER;
}

void __fastcall onWorldActivated(void* screen) {
    g_gameActivated(screen);
    g_walk.worldActivated();
}

void afterUpdate(void* screen) {
    if (screen != ui::activeScreen()) return;
    g_gamepad.update();
#ifdef BGCUI_SELF_TEST
    if (g_testMenus) pretend::menus(g_gamepad);
#endif
    if (g_menusOn) g_menus.update(g_gamepad, g_deadZone);
    if (!g_walkOn || at<uint8_t*>(screen, 0) != engine::g_base + engine::kWorldTable) return;
    if (g_menus.takeWheelClosed()) g_walk.worldActivated();
    walk();
}

void __fastcall onScreenUpdate(void* screen) {
    for (size_t i = 0; i < std::size(ui::kScreenTables); ++i)
        if (at<uint8_t*>(screen, 0) == engine::g_base + ui::kScreenTables[i]) g_gameUpdate[i](screen);
    if (!g_running) return;
    __try {
        afterUpdate(screen);
    } __except (reportFault(GetExceptionInformation())) {
        g_running = false;
    }
}

void __fastcall onDrawMenus(void* screen) {
    g_gameDrawMenus(screen);
    if (!g_running || !g_menusOn) return;
    __try {
        g_menus.draw();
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
    g_walkOn = setting(L"StickWalking", 1) != 0;
    g_menus.focusOn = setting(L"MenuControl", 1) != 0;
    g_menus.wheelOn = setting(L"MenusWheel", 1) != 0;
    g_menusOn = g_menus.focusOn || g_menus.wheelOn;
    g_deadZone = std::clamp(setting(L"DeadZonePercent", stick::kDefaultDeadZonePercent), 0, 90);
    g_walk.smoothWalls = setting(L"SmoothWalls", 1) != 0;
    g_walk.partyFollows = setting(L"PartyFollows", 1) != 0;
    const bool stayTogether = setting(L"StayTogether", 1) != 0;
    g_walk.setStayTogether(stayTogether);
    const bool keepPace = setting(L"KeepPace", 1) != 0;
    g_walk.setKeepPace(keepPace);
    g_walk.consoleFootsteps = setting(L"ConsoleFootsteps", 0) != 0;
    logfile::write("Stick walking %s, dead zone %d%%, smooth walls %s, party follows %s, "
                   "stay together %s, keep pace %s, console footsteps %s",
                   g_walkOn ? "on" : "off", g_deadZone, g_walk.smoothWalls ? "on" : "off",
                   g_walk.partyFollows ? "on" : "off", stayTogether ? "on" : "off",
                   keepPace ? "on" : "off",
                   g_walk.consoleFootsteps ? "on" : "off");
    logfile::write("Menus with the controller %s, menus wheel %s",
                   g_menus.focusOn ? "on" : "off", g_menus.wheelOn ? "on" : "off");
    if (!g_walkOn && !g_menusOn) return;

    if (!engine::attach() || !ui::attach()) {
        logfile::write("This is not the game version this mod was made for (2.7.3.0), "
                       "so nothing was changed");
        return;
    }
    if (!g_gamepad.init() || !g_menus.init()) return;

    g_gameActivated = engine::at<GameFunction>(engine::g_base, engine::kWorldActivatedSlot);
    g_gameDrawMenus = reinterpret_cast<GameFunction>(engine::g_base + ui::kDrawMenus);
    for (size_t i = 0; i < std::size(ui::kScreenTables); ++i)
        g_gameUpdate[i] = at<GameFunction>(engine::g_base, ui::kScreenTables[i] + ui::kUpdateEntry);
    g_gameThink = engine::at<GameFunction>(engine::g_base, engine::kCharacterThinkSlot);
    g_gameTurn = engine::at<GameFunction>(engine::g_base, engine::kCharacterTurnSlot);
    if (!replaceEntry(engine::kCharacterThinkSlot, onCharacterThink) ||
        !replaceEntry(engine::kCharacterTurnSlot, onCharacterTurn) ||
        !replaceEntry(engine::kWorldActivatedSlot, onWorldActivated)) {
        logfile::write("Could not connect to the game");
        return;
    }
    for (size_t table : ui::kScreenTables) {
        if (!replaceEntry(table + ui::kUpdateEntry, onScreenUpdate) ||
            !replaceEntry(table + ui::kDrawEntry, onDrawMenus)) {
            logfile::write("Could not connect to the game's screens");
            return;
        }
    }
#ifdef BGCUI_SELF_TEST
    measure::start();
    g_testMenus = setting(L"TestMenus", 0) != 0;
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
