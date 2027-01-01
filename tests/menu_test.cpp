// Checks the menu rules against the numbers in research/console-controls.md.
#include "menu_rules.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_failed = 0, g_checked = 0;

void check(bool ok, const char* what, int line) {
    ++g_checked;
    if (ok) return;
    ++g_failed;
    std::printf("FAILED line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

using namespace menu_rules;

// At which updates a step happens while the direction is held this far.
std::vector<int> steps(Repeat::Kind kind, float push, int updates) {
    Repeat repeat(kind);
    for (int i = 0; i < 20; ++i) repeat.update(0.0f);
    std::vector<int> out;
    for (int i = 0; i < updates; ++i)
        if (repeat.update(push)) out.push_back(i);
    return out;
}

void repeating() {
    // The D-pad starts one update later, and waits longer before it repeats.
    CHECK((steps(Repeat::Dpad, 1.0f, 30) == std::vector<int>{1, 18, 22, 26}));
    CHECK((steps(Repeat::Stick, 0.7f, 60) == std::vector<int>{0}));  // not all the way
    CHECK(steps(Repeat::Stick, 0.3f, 60).empty());

    // A stick is on its way for an update before it is pushed all the way.
    Repeat stick(Repeat::Stick);
    for (int i = 0; i < 20; ++i) stick.update(0.0f);
    std::vector<int> pushed;
    for (int i = 0; i < 22; ++i)
        if (stick.update(i == 0 ? 0.6f : 1.0f)) pushed.push_back(i);
    CHECK((pushed == std::vector<int>{0, 9, 13, 17, 21}));

    // Letting go in between gives a new step each time.
    Repeat taps(Repeat::Dpad);
    for (int i = 0; i < 20; ++i) taps.update(0.0f);
    int count = 0;
    for (int i = 0; i < 60; ++i) count += taps.update(i % 12 < 4 ? 1.0f : 0.0f);
    CHECK(count == 5);
}

void triggers() {
    Trigger t;
    t.update(0.3f);
    CHECK(!t.pressed());
    t.update(0.31f);
    CHECK(t.pressed() && !t.released());
    t.update(0.15f);
    CHECK(!t.pressed() && !t.released());
    t.update(0.09f);
    CHECK(t.released());
    t.update(0.2f);
    CHECK(!t.pressed() && !t.released());

    Button b;
    b.update(true);
    CHECK(b.pressed() && b.down());
    b.update(true);
    CHECK(!b.pressed());
    b.update(false);
    CHECK(b.released() && !b.down());
}

void directions() {
    CHECK(attraction(10, 0, 1, 0) > attraction(20, 0, 1, 0));
    CHECK(attraction(-10, 0, 1, 0) < 0);
    CHECK(attraction(0, 10, 1, 0) == 0);
    CHECK(attraction(0, 0, 1, 0) == 0);
    CHECK(attraction(30, 0, 1, 0) > attraction(20, 40, 1, 0));  // straight ahead is better
    CHECK(attraction(10, 5, 1, 0) > attraction(30, 0, 1, 0));   // unless it is far away
}

void slices() {
    CHECK(slice(0, 0) == 0);
    CHECK(slice(1, 1) == 1);
    CHECK(slice(1, 0) == 2);
    CHECK(slice(1, -1) == 3);
    CHECK(slice(0, -1) == 4);
    CHECK(slice(-1, -1) == 5);
    CHECK(slice(-1, 0) == 6);
    CHECK(slice(-1, 1) == 7);
    CHECK(slice(0, 1) == 8);
    int count[9] = {};
    for (int i = 0; i < 3600; ++i) {
        const float a = (i + 0.5f) * 3.14159265f / 1800.0f;
        ++count[slice(std::cos(a), std::sin(a))];
    }
    CHECK(count[0] == 0);
    for (int i = 1; i <= 8; ++i) CHECK(std::abs(count[i] - 450) <= 1);
}

}  // namespace

int main() {
    repeating();
    triggers();
    directions();
    slices();
    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed != 0;
}
