// Only in the SELF_TEST build. Writes down every sound the game starts and
// where the leader is at every update, to compare stick walking with clicking.
#pragma once

#include <windows.h>

#include <cstring>

#include "engine.h"
#include "log.h"

namespace measure {

using SourcePlay = void(__cdecl*)(unsigned);
using GetSourceFloat = void(__cdecl*)(unsigned, int, float*);

inline SourcePlay g_play = nullptr;
inline GetSourceFloat g_getFloat = nullptr;
inline int g_tick = 0;

inline void __cdecl onSourcePlay(unsigned source) {
    float gain = -1.0f;
    if (g_getFloat) g_getFloat(source, 0x100A, &gain);
    logfile::write("SOUND tick %d source %u gain %.3f", g_tick, source, gain);
    g_play(source);
}

// Swaps the game's import of alSourcePlay for ours. No code is changed.
inline void start() {
    auto base = engine::g_base;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(
        base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; import->Name; ++import) {
        if (_stricmp(reinterpret_cast<char*>(base + import->Name), "OpenAL32.dll") != 0) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + import->OriginalFirstThunk);
        auto entries = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + import->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++entries) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            auto byName =
                reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(byName->Name, "alSourcePlay") != 0) continue;
            DWORD old = 0;
            VirtualProtect(&entries->u1.Function, 8, PAGE_READWRITE, &old);
            g_play = reinterpret_cast<SourcePlay>(entries->u1.Function);
            entries->u1.Function = reinterpret_cast<ULONGLONG>(&onSourcePlay);
            VirtualProtect(&entries->u1.Function, 8, old, &old);
        }
    }
    g_getFloat = reinterpret_cast<GetSourceFloat>(
        GetProcAddress(GetModuleHandleW(L"OpenAL32.dll"), "alGetSourcef"));
    logfile::write("Measuring sounds: %s", g_play ? "yes" : "no");
}

inline void leader() {
    ++g_tick;
    const engine::Game game = engine::game();
    if (!game || !game.visibleArea()) return;
    const engine::Sprite who = engine::findSprite(game.leaderId());
    if (!who || !who.area()) return;
    const engine::Point p = who.position();
    char names[2][9] = {};
    for (int i = 0; i < 2; ++i) {
        if (auto name = engine::call<const char*>(0x40E030, who.footstepSound(i))) {
            std::memcpy(names[i], name, 8);
        }
    }
    logfile::write("TICK %d pos %d %d seq %d path %d counter %u slot %d names %s %s every %u",
                   g_tick, p.x, p.y, who.sequence(), who.hasPath(), who.footstepCounter(),
                   who.footstepSlot(), names[0], names[1], who.animation().footstepInterval());
}

// Where every selected character is: position, animation and direction.
inline void party(int pushX, int pushY, int percent) {
    leader();
    const engine::Game game = engine::game();
    if (!game || !game.visibleArea()) return;
    logfile::write("PUSH %d %d %d %d combat %d formation %d", g_tick, pushX, pushY, percent,
                   game.visibleArea().inCombat(), game.formation());
    for (int id : game.selectedIds()) {
        const engine::Sprite who = engine::findSprite(id);
        if (!who || !who.area()) continue;
        logfile::write("PARTY %d %d %d %d seq %d facing %d action %d scale %d mask %d", g_tick, id,
                       who.position().x, who.position().y, who.sequence(),
                       engine::at<int16_t>(who.self, 0x4756), who.currentAction(),
                       who.animation().moveScale(), who.turnMask());
    }
}

}  // namespace measure
