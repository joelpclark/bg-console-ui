// Only for the self-testing build: a made-up controller that goes through the
// wheel and some menus by itself, again and again. The log says what it does, to
// go with pictures of the screen.
#pragma once

#include <cstdint>

#include "engine.h"
#include "gamepad.h"
#include "log.h"
#include "ui.h"

namespace pretend {

inline void menus(Gamepad& pad) {
    using G = Gamepad;
    struct Part {
        int updates;
        const char* what;
        uint32_t buttons = 0;
        int x = 0, y = 0;
        bool trigger = false;
    };
    constexpr auto b = [](G::Button button) { return 1u << button; };
    static const Part kParts[] = {
        {30, "nothing"},
        {3, "tap the right trigger", 0, 0, 0, true},
        {60, "the wheel stays open"},
        {45, "stick to the right", 0, 1, 0},
        {20, "hold A on inventory", b(G::A), 1, 0},
        {3, "let go of A first", 0, 1, 0},
        {60, "inventory"},
        {4, "D-pad down", b(G::Down)},
        {30, "after one step down"},
        {60, "D-pad down held", b(G::Down)},
        {30, "after going down"},
        {4, "D-pad right", b(G::Right)},
        {30, "after one step right"},
        {20, "stick left", 0, -1, 0},
        {30, "after going left"},
        {4, "up", b(G::Up)}, {10, "one up"}, {4, "up", b(G::Up)}, {10, "two up"},
        {4, "up", b(G::Up)}, {10, "three up"},
        {4, "left", b(G::Left)}, {8, "one left"}, {4, "left", b(G::Left)}, {8, "two left"},
        {4, "left", b(G::Left)}, {8, "three left"}, {4, "up", b(G::Up)}, {10, "on the staff"},
        {12, "long press", b(G::A)},
        {45, "after the long press"},
        {3, "B", b(G::B)},
        {20, "description closed"},
        {3, "A", b(G::A)},
        {15, "staff in hand"},
        {4, "down", b(G::Down)}, {10, "one down"}, {4, "down", b(G::Down)}, {15, "over the backpack"},
        {3, "A", b(G::A)},
        {15, "staff put down"},
        {3, "B", b(G::B)},
        {45, "after B"},
        {3, "B", b(G::B)},
        {60, "after B again"},
        {10, "hold the right trigger", 0, 0, 0, true},
        {30, "and push up", 0, 0, -1, true},
        {3, "let go of the trigger first", 0, 0, -1},
        {60, "world map"},
        {3, "B", b(G::B)},
        {45, "back from the world map"},
        {10, "hold the right trigger", 0, 0, 0, true},
        {20, "and push down left", 0, -1, 1, true},
        {3, "let go of the trigger first", 0, -1, 1},
        {45, "journal"},
        {4, "down in the journal", b(G::Down)},
        {20, "after down in the journal"},
        {3, "B", b(G::B)},
        {45, "back from the journal"},
        {3, "tap the right trigger", 0, 0, 0, true},
        {20, "wheel"},
        {3, "right bumper", b(G::RightBumper)},
        {30, "next character"},
        {3, "Back", b(G::Back)},
        {60, "options"},
        {3, "A", b(G::A)},
        {60, "after A"},
        {3, "B", b(G::B)},
        {45, "after B"},
        {4, "up", b(G::Up)}, {10, "one up"}, {4, "up", b(G::Up)}, {10, "two up"},
        {10, "after going up in options"},
        {4, "D-pad left", b(G::Left)},
        {20, "after going left in options"},
        {3, "A", b(G::A)},
        {45, "load question"},
        {4, "down to Load", b(G::Down)},
        {10, "on Load"},
        {3, "A", b(G::A)},
        {75, "load screen"},
        {4, "up into the saves", b(G::Up)}, {15, "on the last save"},
        {4, "up again", b(G::Up)}, {15, "on the first save"},
        {3, "B", b(G::B)},
        {45, "after B in the load screen"},
        {3, "B", b(G::B)},
        {60, "after B again"},
        {3, "tap the right trigger", 0, 0, 0, true},
        {45, "wheel"},
        {3, "B", b(G::B)},
        {45, "wheel closed"},
    };
    static int part = -1, left = 0, together = 0;
    const engine::Game game = engine::game();
    const bool ready = game && game.visibleArea() && game.selectedIds().size() == 6;
    if (part < 0 && (together = ready ? together + 1 : 0) < 90) return;
    if (left-- <= 0) {
        part = (part + 1) % static_cast<int>(std::size(kParts));
        left = kParts[part].updates - 1;
        void* screen = ui::activeScreen();
        logfile::write("TEST %s (screen table %llX, clock %s, top menu %s)", kParts[part].what,
                       static_cast<unsigned long long>(engine::at<uint8_t*>(screen, 0) - engine::g_base),
                       game.clockRunning() ? "running" : "stopped",
                       ui::menuCount() ? ui::menuAt(ui::menuCount() - 1).name() : "none");
        for (int i = 0; i < ui::menuCount(); ++i) logfile::write("    menu %s", ui::menuAt(i).name());
    }
    const Part& now = kParts[part];
    pad.pretend = {true, now.buttons,
                   {static_cast<int16_t>(now.x * 32000), static_cast<int16_t>(now.y * 32000), 0, 0, 0,
                    static_cast<int16_t>(now.trigger ? 32767 : 0)}};
}

}  // namespace pretend
