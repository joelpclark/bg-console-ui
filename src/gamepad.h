// Reads the controller through the SDL library that is built into the game.
#pragma once

#include <windows.h>

#include <cstdint>
#include <type_traits>

#include "log.h"

class Gamepad {
public:
    bool init() {
        HMODULE game = GetModuleHandleW(nullptr);
        bool found = true;
        auto load = [&](auto& function, const char* name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(
                GetProcAddress(game, name));
            if (function) return;
            logfile::write("The game has no %s", name);
            found = false;
        };
        load(initSubSystem_, "SDL_InitSubSystem");
        load(joystickEvents_, "SDL_JoystickEventState");
        load(controllerEvents_, "SDL_GameControllerEventState");
        load(update_, "SDL_GameControllerUpdate");
        load(count_, "SDL_NumJoysticks");
        load(isController_, "SDL_IsGameController");
        load(open_, "SDL_GameControllerOpen");
        load(close_, "SDL_GameControllerClose");
        load(attached_, "SDL_GameControllerGetAttached");
        load(name_, "SDL_GameControllerName");
        load(axis_, "SDL_GameControllerGetAxis");
        return found;
    }

    // Call once per game update, on the game's own thread.
    void update() {
        if (!started_) start();
        if (!working_) return;
        update_();
        if (pad_ && !attached_(pad_)) {
            logfile::write("Controller disconnected");
            close_(pad_);
            pad_ = nullptr;
        }
        for (int i = 0; !pad_ && i < count_(); ++i) {
            if (!isController_(i)) continue;
            pad_ = open_(i);
            const char* name = pad_ ? name_(pad_) : nullptr;
            if (pad_) logfile::write("Controller connected: %s", name ? name : "unnamed");
        }
    }

    int16_t leftX() const { return pad_ ? axis_(pad_, 0) : int16_t{0}; }
    int16_t leftY() const { return pad_ ? axis_(pad_, 1) : int16_t{0}; }

private:
    // Waits for the first update, because EEex loads us before the game has
    // started SDL itself.
    void start() {
        started_ = true;
        constexpr uint32_t kGameController = 0x2000;
        if (initSubSystem_(kGameController) != 0) {
            logfile::write("SDL could not start controller support");
            return;
        }
        // The game does not expect controller events, so read the state instead.
        constexpr int kIgnore = 0;
        joystickEvents_(kIgnore);
        controllerEvents_(kIgnore);
        working_ = true;
        logfile::write("Controller support started, %d device(s) found", count_());
    }

    bool started_ = false;
    bool working_ = false;
    void* pad_ = nullptr;
    int(__cdecl* initSubSystem_)(uint32_t) = nullptr;
    int(__cdecl* joystickEvents_)(int) = nullptr;
    int(__cdecl* controllerEvents_)(int) = nullptr;
    void(__cdecl* update_)() = nullptr;
    int(__cdecl* count_)() = nullptr;
    int(__cdecl* isController_)(int) = nullptr;
    void*(__cdecl* open_)(int) = nullptr;
    void(__cdecl* close_)(void*) = nullptr;
    int(__cdecl* attached_)(void*) = nullptr;
    const char*(__cdecl* name_)(void*) = nullptr;
    int16_t(__cdecl* axis_)(void*, int) = nullptr;
};
