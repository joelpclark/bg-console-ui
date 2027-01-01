// Reads the controller through the SDL library that is built into the game.
#pragma once

#include <windows.h>

#include <cstdint>
#include <type_traits>

#include "log.h"

class Gamepad {
public:
    enum Button { A, B, X, Y, Back, Guide, Start, LeftStick, RightStick, LeftBumper, RightBumper,
                  Up, Down, Left, Right };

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
        load(button_, "SDL_GameControllerGetButton");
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

    int16_t leftX() const { return axis(0); }
    int16_t leftY() const { return axis(1); }
    int16_t rightX() const { return axis(2); }
    int16_t rightY() const { return axis(3); }
    // From 0 to 1.
    float leftTrigger() const { return axis(4) / 32767.0f; }
    float rightTrigger() const { return axis(5) / 32767.0f; }
#ifdef BGCUI_SELF_TEST
    struct {
        bool on = false;
        uint32_t buttons = 0;  // a bit for each
        int16_t axes[6] = {};
    } pretend;
    bool held(Button b) const { return (pretend.buttons >> b & 1) != 0; }
#else
    bool held(Button b) const { return pad_ && button_(pad_, b) != 0; }
#endif

private:
#ifdef BGCUI_SELF_TEST
    int16_t axis(int number) const { return pretend.axes[number]; }
#else
    int16_t axis(int number) const { return pad_ ? axis_(pad_, number) : int16_t{0}; }
#endif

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
    uint8_t(__cdecl* button_)(void*, int) = nullptr;
};
