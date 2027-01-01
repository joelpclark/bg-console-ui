// The game's menus: what is on the screen, its Lua, and drawing on top of it.
// Like engine.h, this file depends on the game's version.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>

#include "engine.h"

namespace ui {

using engine::at;
using engine::call;
using engine::g_base;
using engine::Point;

// Every screen has a table of functions. These are the places of the tables in
// the program, and two entries: one runs at every game update while the screen
// is in front, the other draws its menus and is the same function for all.
constexpr size_t kScreenTables[] = {
    0x58DA58, 0x58ED38, 0x59F0C0, 0x5A2560, 0x5A27E8, 0x5A2B80, 0x5A3268, 0x5A3A10,
    0x5A46B8, 0x5A4960, 0x5A4E30, 0x5A5198, 0x5A5400, 0x5A56E8, 0x5A5A10, 0x5A5C98,
    0x5A6420, 0x5A6740, 0x5A6A60, 0x5A6D18, 0x5A70C8, 0x5A76B8, 0x5A7B78, 0x5A8400};
constexpr size_t kAreaMapTable = 0x5A56E8, kWorldMapTable = 0x5A8400;
constexpr size_t kUpdateEntry = 52 * 8, kDrawEntry = 55 * 8;
constexpr size_t kDrawMenus = 0x134E10;

inline bool attach() {
    for (size_t table : kScreenTables)
        if (at<uint8_t*>(g_base, table + kDrawEntry) != g_base + kDrawMenus) return false;
    return true;
}

inline void* activeScreen() {
    void* c = engine::chitin();
    return c ? at<void*>(c, 0x208) : nullptr;
}

struct Rect {
    int x, y, w, h;
    Point middle() const { return {x + w / 2, y + h / 2}; }
};

inline bool isInFront(size_t table) {
    void* screen = activeScreen();
    return screen && at<uint8_t*>(screen, 0) == g_base + table;
}

// The size menus are laid out for. The game scales it to the window.
inline Point screenSize() {
    return {at<uint16_t>(g_base, 0x65CC6C), at<uint16_t>(g_base, 0x65CC70)};
}

// --- Lua

inline void* lua() { return at<void*>(g_base, 0x667910); }
inline void setNumber(const char* name, double value) {
    call<void>(0xD5A70, lua(), value);
    call<void>(0xD6100, lua(), name);
}
// Returns false when the script has an error.
inline bool run(const char* script) {
    const int top = call<int>(0xD5310, lua());
    const bool ok = call<int>(0xD8B60, lua(), script) == 0 &&
                    call<int>(0xD66D0, lua(), 0, 0, 0, 0, static_cast<void*>(nullptr)) == 0;
    call<void>(0xD5330, lua(), top);
    return ok;
}

// --- Menus and their items

enum ItemType { Text = 1, Button = 2, List = 3, Slot = 9 };

struct Item {
    void* self;
    explicit operator bool() const { return self != nullptr; }
    bool operator==(const Item&) const = default;
    int type() const { return at<int>(self, 0); }
    Item next() const { return {at<void*>(self, 0x350)}; }
    const Rect& area() const { return at<Rect>(self, 0x40); }
    bool hasAction() const { return at<int>(self, 0x2F0) != 0 || at<void*>(self, 0x268); }
    bool hasOtherAction() const { return at<int>(self, 0x2F8) != 0 || type() == Slot; }

    // Runs the menu's own conditions.
    bool enabled() const {
        const int condition = at<int>(self, 0x60);
        if (condition == 0) return true;
        beAsked();
        return call<int>(0x3C3560, condition) != 0;
    }
    bool clickable() const {
        void* condition = at<void*>(self, 0x280);
        if (!condition) return true;
        beAsked();
        return call<int>(0x3C3F20, condition) != 0;
    }

    // Lists and long texts can be scrolled.
    bool sideways() const { return at<int>(self, 0x13C) != 0; }
    bool scrolls() const { return at<void*>(self, 0x180) && contentHeight() > area().h; }
    int contentHeight() const { return at<int>(self, 0x1A4); }
    int rowHeight() const { return at<int>(self, 0x1AC); }
    int scrollOffset() const { return at<int>(self, 0x198); }
    // Returns false at the end.
    bool scrollBy(int pixels) const {
        int& offset = at<int>(self, 0x198);
        const int before = offset;
        const int lowest = std::min(0, area().h - contentHeight());
        offset = std::clamp(offset + pixels, lowest, 0);
        return offset != before;
    }
    // The row at a place on the screen, from 1. 0 or less if there is none.
    int rowAt(Point place, Point menuCorner) const {
        return call<int>(0x3C6F00, place, self, &menuCorner);
    }

private:
    void beAsked() const { setNumber("instanceId", at<int>(self, 0x18)); }
};

struct Menu {
    void* self;
    explicit operator bool() const { return self != nullptr; }
    const char* name() const {
        auto text = at<const char*>(self, 0x18);
        return text ? text : "";
    }
    bool is(const char* other) const { return std::strcmp(name(), other) == 0; }
    Item first() const { return {at<void*>(self, 0x28)}; }
    Point size() const { return at<Point>(self, 0x60); }
    bool enabled() const {
        const int condition = at<int>(self, 0x68);
        return condition == 0 || call<int>(0x3C3560, condition) != 0;
    }
    // Keeps the menus below from being used.
    bool modal() const {
        void* condition = at<void*>(self, 0x30);
        return condition && call<int>(0x3C3F20, condition) != 0;
    }
    // Where the upper left corner of the menu is on the screen.
    Point corner() const {
        const Point size = screenSize();
        const Rect screen{0, 0, size.x, size.y};
        Rect place{};
        call<void>(0x3CEAB0, self, &place, &screen);
        return {place.x + at<int>(self, 0x50), place.y + at<int>(self, 0x54)};
    }
};

inline int menuCount() { return at<int>(g_base, 0x717630); }
// 0 is at the bottom.
inline Menu menuAt(int i) { return {at<void*>(g_base, 0x716E30 + i * sizeof(void*))}; }
inline bool menuOpen(const char* name) {
    for (int i = menuCount() - 1; i >= 0; --i)
        if (menuAt(i) && menuAt(i).is(name)) return true;
    return false;
}
// An item from a slot is on the mouse pointer.
inline bool carryingItem() { return at<void*>(g_base, 0x717A90) != nullptr; }
inline bool modalMenuOpen() {
    for (int i = menuCount() - 1; i >= 0; --i)
        if (menuAt(i) && menuAt(i).modal()) return true;
    return false;
}

// --- Input for the game, as if it came from the mouse or keyboard

class Input {
public:
    bool init() {
        HMODULE game = GetModuleHandleW(nullptr);
        push_ = reinterpret_cast<int(__cdecl*)(void*)>(GetProcAddress(game, "SDL_PushEvent"));
        mouse_ = reinterpret_cast<uint32_t(__cdecl*)(int*, int*)>(
            GetProcAddress(game, "SDL_GetMouseState"));
        return push_ && mouse_;
    }
    enum MouseButton : uint8_t { Left = 1, Right = 3 };
    // `place` is a place on the screen as the menus see it.
    void mouse(Point place, MouseButton button, bool down) const {
        const Point p = toWindow(place);
        constexpr uint32_t kOneClick = 1u << 16;
        Event e{down ? 0x401u : 0x402u};
        e.data[4] = button | (down ? 1u << 8 : 0u) | kOneClick;
        e.data[5] = static_cast<uint32_t>(p.x);
        e.data[6] = static_cast<uint32_t>(p.y);
        push_(&e);
    }
    void mouseMoved(Point place) const {
        const Point p = toWindow(place);
        Event e{0x400u};
        e.data[5] = static_cast<uint32_t>(p.x);
        e.data[6] = static_cast<uint32_t>(p.y);
        push_(&e);
    }
    void escape() const {
        for (bool down : {true, false}) {
            Event e{down ? 0x300u : 0x301u};
            e.data[3] = down ? 1 : 0;
            e.data[4] = 41;
            e.data[5] = 27;
            push_(&e);
        }
    }
    Point realMouse() const {
        Point p{};
        mouse_(&p.x, &p.y);
        return p;
    }

private:
    struct Event {
        explicit Event(uint32_t type) { data[0] = type; }
        uint32_t data[14] = {};
    };
    // The game only has a function for the other way around.
    static Point toWindow(Point place) {
        constexpr int kFar = 16384;
        Point zero{}, far_{};
        call<void>(0x3D0D70, &zero, 0, 0);
        call<void>(0x3D0D70, &far_, kFar, kFar);
        const auto back = [](int value, int from, int to) {
            if (to == from) return 0;
            return static_cast<int>(
                std::lround(static_cast<double>(value - from) * kFar / (to - from)));
        };
        return {back(place.x, zero.x, far_.x), back(place.y, zero.y, far_.y)};
    }

    int(__cdecl* push_)(void*) = nullptr;
    uint32_t(__cdecl* mouse_)(int*, int*) = nullptr;
};

// Lets go of an item that the mouse button is held on, without using it.
inline void forgetPress() { call<void>(0x3D9310); }

// The sound of going to another item.
inline void playMove() {
    uint64_t name = 0;
    call<void*>(0x3FF7C0, &name, "GAM_10");
    call<void>(0x134C70, activeScreen(), &name);
}

// --- Drawing on top of the menus

// A frame that is solid from `outside` to the edge of `r`, and fades away up to
// `inside`. Colours are alpha, blue, green, red.
inline void drawFrame(const Rect& r, int outside, int inside, uint32_t color) {
    const auto band = [&](int from, int to, uint32_t a, uint32_t b) {
        constexpr int kStrip = 3;
        call<void>(0x4130B0, kStrip);
        for (int i = 0; i <= 4; ++i) {
            const bool right = i == 1 || i == 2, low = i == 2 || i == 3;
            for (const auto& [distance, shade] : {std::pair{from, a}, std::pair{to, b}}) {
                call<void>(0x413200, shade);
                call<void>(0x4135A0, right ? r.x + r.w - distance : r.x + distance,
                           low ? r.y + r.h - distance : r.y + distance);
            }
        }
        call<void>(0x4132D0);
    };
    constexpr int kTexture = 0xDE1, kBlend = 0xBE2, kAlpha = 6, kOneMinusAlpha = 7;
    call<void>(0x413450);
    call<void>(0x413290, kTexture);
    call<void>(0x4132B0, kBlend);
    call<void>(0x413160, kAlpha, kOneMinusAlpha);
    band(-outside, 0, color, color);
    if (r.w > 2 * inside && r.h > 2 * inside) band(-outside, inside, color, color & 0xFFFFFF);
    call<void>(0x413430);
}

}  // namespace ui
