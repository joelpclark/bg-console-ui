// Rules for using menus with a controller. No game access here, so it can be
// tested on its own. The rules and numbers are described in
// research/console-controls.md.
#pragma once

#include <algorithm>
#include <cmath>

namespace menu_rules {

// Turns a pushed stick or a held D-pad direction into single steps: one at
// once, and more while it stays pushed all the way. Call once per update.
class Repeat {
public:
    enum Kind { Stick, Dpad };
    explicit Repeat(Kind kind) : dpad_(kind == Dpad) {}

    // `push` is how far this direction is pushed, from 0 to 1.
    bool update(float push) {
        const int waited = waited_++;
        const bool pushedFurther = push > level_ + 0.2f;
        bool again = false;
        if (push > 0.95f) {
            again = waited >= (repeating_ ? 3 : dpad_ ? 16 : 8);
            repeating_ |= again;
        } else {
            repeating_ = false;
        }
        if (waited >= 1 && (pushedFurther || again)) {
            level_ = push + 0.5f;
            waited_ = 0;
            return true;
        }
        if (dpad_ && push == 0.0f) waited_ = 0;
        level_ = push <= level_ ? std::max(level_ - 0.2f, kLowest) : std::min(level_ + 0.1f, push);
        return false;
    }

private:
    static constexpr float kLowest = 0.25f;
    bool dpad_;
    int waited_ = 0;
    bool repeating_ = false;
    float level_ = kLowest;
};

// A trigger counts as pressed from 0.3, and as released below 0.1.
class Trigger {
public:
    void update(float value) {
        const bool before = down_;
        down_ = down_ ? value >= 0.1f : value > 0.3f;
        pressed_ = down_ && !before;
        released_ = before && !down_;
    }
    bool pressed() const { return pressed_; }
    bool released() const { return released_; }

private:
    bool down_ = false, pressed_ = false, released_ = false;
};

// A button, with the moments it goes down and up.
class Button {
public:
    void update(bool down) {
        pressed_ = down && !down_;
        released_ = !down && down_;
        down_ = down;
    }
    bool down() const { return down_; }
    bool pressed() const { return pressed_; }
    bool released() const { return released_; }

private:
    bool down_ = false, pressed_ = false, released_ = false;
};

// How good an item at distance (x, y) is when moving in direction (dirX, dirY).
// The highest one wins. 0 or less: not in that direction.
inline float attraction(float x, float y, float dirX, float dirY) {
    const float squared = x * x + y * y;
    return squared > 0.0f ? (x * dirX + y * dirY) / squared : 0.0f;
}

// The wheel has 8 slices. 1 is at the lower right, 2 at the right, and so on
// against the clock. 0 when the stick is at rest. Down is positive y.
// All are equally wide. On the console, slice 8 takes half of slice 1.
inline int slice(float x, float y) {
    if (x == 0.0f && y == 0.0f) return 0;
    constexpr float kPi = 3.14159265f;
    const float around = 8.0f * (std::atan2(-x, -y) / kPi / 2.0f + 0.5f) - 0.5f;
    return around > 0.0f ? std::min(8, static_cast<int>(std::ceil(around))) : 8;
}

}  // namespace menu_rules
