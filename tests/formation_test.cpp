// Checks following in formation against the numbers in research/console-controls.md.
#include "formation.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using formation::Offset;

int g_failed = 0, g_checked = 0;

void check(bool ok, const char* what, int line) {
    ++g_checked;
    if (ok) return;
    ++g_failed;
    std::printf("FAILED line %d: %s\n", line, what);
}
#define CHECK(x) check((x), #x, __LINE__)

bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

void directions() {
    CHECK(formation::direction({0, -1}, 1) == 0);    // up the map
    CHECK(formation::direction({1, 0}, 1) == 90);    // right
    CHECK(formation::direction({0, 1}, 1) == 180);   // down
    CHECK(formation::direction({-1, 0}, 1) == -90);  // left
    CHECK(formation::direction({0.3f, 0}, 1) == 90);  // a gentle push points the same way
    CHECK(formation::direction({1, 0}, 5) == 135);
}

Offset originFor(int number, stick::Vec2 push) {
    Offset p{1000, 1000};
    formation::origin(p, push, number);
    return p;
}

void origins() {
    Offset p{1000, 1000};
    CHECK(!formation::origin(p, {1, 0}, 0));
    for (int same : {1, 2, 4, 5, 9, 11}) {
        const Offset o = originFor(same, {1, 0});
        CHECK(o.x == 1000 && o.y == 1000);
    }
    CHECK(originFor(6, {1, 0}).x == 1000 && originFor(6, {1, 0}).y == 1032);
    CHECK(originFor(7, {0, 1}).x == 968 && originFor(7, {0, 1}).y == 1000);
    CHECK(originFor(8, {0.5f, 0}).x == 1090 && originFor(8, {0.5f, 0}).y == 1000);
    CHECK(originFor(3, {1, 0}).x == 1086 && originFor(3, {1, 0}).y == 1010);
    CHECK(originFor(10, {1, 0}).x == 1000 && originFor(10, {1, 0}).y == 994);
}

void speeds() {
    CHECK(formation::followSpeed(9, 0) == 5);     // 0.6 times, whole pixels
    CHECK(formation::followSpeed(9, 50) == 9);
    CHECK(formation::followSpeed(9, 500) == 13);  // 1.5 times at most
    // Legs: every third step when slow, every second at the normal pace, else every one.
    for (const auto [distance, every] : {std::pair{0.0f, 3}, {50.0f, 2}, {500.0f, 2}}) {
        float covered = 0;
        int pictures = 0;
        for (int i = 0; i < 60; ++i) pictures += formation::followerLegsMove(covered, 9, formation::Pace{}.speed(9, distance));
        CHECK(pictures == 60 / every);
    }
}

// A map drawn with letters: # is a wall.
struct Map {
    std::vector<std::string> rows;
    int width() const { return static_cast<int>(rows[0].size()); }
    int height() const { return static_cast<int>(rows.size()); }
    bool open(int x, int y) const {
        return x >= 0 && y >= 0 && x < width() && y < height() && rows[y][x] != '#';
    }
};
const auto kCost = [](const Map& m) {
    return [&m](int x, int y) { return m.open(x, y) ? 1 : 0; };
};

bool isWalkable(const Map& m, Offset from, const std::vector<Offset>& way) {
    for (const Offset c : way) {
        if (!m.open(c.x, c.y) || std::abs(c.x - from.x) > 1 || std::abs(c.y - from.y) > 1) return false;
        if (!m.open(c.x, from.y) || !m.open(from.x, c.y)) return false;  // cut a corner
        from = c;
    }
    return true;
}

void paths() {
    formation::PathFinder finder;
    const Map wall{{"..........", "....#.....", "....#.....", "....#.....", "....#....."}};
    auto way = finder.find(10, 5, {2, 3}, {7, 3}, kCost(wall));
    CHECK(!way.empty() && way.back().x == 7 && way.back().y == 3);
    CHECK(isWalkable(wall, {2, 3}, way));
    CHECK(way.size() == 8);  // up, over the wall and down again, with three slanted cells

    const Map closed{{"....#.....", "....#.....", "....#.....", "....#.....", "....#....."}};
    way = finder.find(10, 5, {0, 3}, {7, 3}, kCost(closed));
    CHECK(!way.empty() && way.back().x == 3 && way.back().y == 3);  // as near as possible
    way = finder.find(10, 5, {3, 3}, {7, 3}, kCost(closed));
    CHECK(way.empty());  // already as near as possible
    CHECK(finder.find(10, 5, {2, 2}, {2, 2}, kCost(closed)).empty());
    CHECK(finder.find(10, 5, {-1, 2}, {2, 2}, kCost(closed)).empty());

    // Someone in the way: around them, but through them in a narrow place.
    const Map hall{{"##########", "..........", "##########"}};
    const auto crowded = [&](int x, int y) { return hall.open(x, y) ? (x == 5 ? 4 : 1) : 0; };
    CHECK(finder.find(10, 3, {0, 1}, {9, 1}, crowded).size() == 9);

    // Many random maps, each answer checked against a plain flood fill.
    unsigned seed = 7;
    const auto random = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return static_cast<int>((seed >> 16) % n);
    };
    int wrong = 0;
    for (int round = 0; round < 500; ++round) {
        Map m{std::vector<std::string>(30, std::string(40, '.'))};
        for (int i = 0; i < 350; ++i) m.rows[random(30)][random(40)] = '#';
        const Offset from{random(40), random(30)}, to{random(40), random(30)};
        m.rows[from.y][from.x] = '.';
        std::vector<int> seen(1200, 0);
        std::vector<Offset> queue{from};
        seen[from.y * 40 + from.x] = 1;
        for (size_t i = 0; i < queue.size(); ++i) {
            const Offset q = queue[i];
            for (const Offset d : {Offset{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const int x = q.x + d.x, y = q.y + d.y;
                if (m.open(x, y) && !seen[y * 40 + x]) seen[y * 40 + x] = 1, queue.push_back({x, y});
            }
        }
        way = finder.find(40, 30, from, to, kCost(m));
        const Offset end = way.empty() ? from : way.back();
        const bool arrived = end.x == to.x && end.y == to.y;
        wrong += !isWalkable(m, from, way) || arrived != (seen[to.y * 40 + to.x] != 0);
    }
    CHECK(wrong == 0);

    // The worst case, a far goal behind a wall, must not hold up the game.
    Map big{std::vector<std::string>(320, std::string(320, '.'))};
    for (auto& row : big.rows) row[200] = '#';
    const auto start = std::chrono::steady_clock::now();
    finder.find(320, 320, {10, 10}, {310, 310}, kCost(big));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("longest search: %.2f ms\n", ms);
    CHECK(ms < 15);
}

void detours() {
    CHECK(near(formation::lengthOf({0, 0}, {{30, 40}, {30, 140}}), 150));
    CHECK(formation::lengthOf({5, 5}, {}) == 0);
    CHECK(!formation::isDetour(60, 60));   // straight there
    CHECK(!formation::isDetour(200, 20));  // around a corner close by
    CHECK(formation::isDetour(460, 90));   // around the building
}

void lines() {
    const Map wall{{"..........", "....#.....", ".........."}};
    const auto open = [&](int x, int y) { return wall.open(x, y); };
    CHECK(formation::lineIsClear({8, 6}, {150, 6}, 16, 12, open));
    CHECK(!formation::lineIsClear({8, 18}, {150, 18}, 16, 12, open));
    CHECK(!formation::lineIsClear({150, 18}, {8, 18}, 16, 12, open));
    CHECK(formation::lineIsClear({8, 6}, {8, 6}, 16, 12, open));
    CHECK(!formation::lineIsClear({62, 13}, {66, 9}, 16, 12, open, 1));  // clips its corner
    CHECK(!formation::lineIsClear({8, 30}, {130, 6}, 16, 12, open));  // slanted, through it
}

struct World {
    Map cells;
    auto view() const {
        const auto open = [this](int x, int y) { return cells.open(x, y); };
        const auto crowded = [](int, int) { return false; };
        return formation::Route::Map<decltype(open), decltype(crowded)>{
            cells.width(), cells.height(), 16, 12, open, crowded};
    }
};

void walking() {
    formation::PathFinder finder;
    const World field{{std::vector<std::string>(40, std::string(40, '.'))}};
    formation::Route route;
    route.begin();
    Offset at{0, 0};
    int steps = 0;
    // Fractions are kept, so a slanted walk is as fast as a straight one.
    while ((at.x != 300 || at.y != 170) && steps < 500) {
        CHECK(route.plan(finder, field.view(), at, {300, 170}, nullptr, false));
        at = route.advance(at, 5);
        ++steps;
    }
    CHECK(steps == 59);  // 344.8 pixels: 7 at each step, slower over the last 70
}

// A leader walks steadily and then stops. The follower keeps up smoothly, and
// does not overshoot. `most` is the largest gap to the place in the formation.
void keepingUp(float x, float y, int mask, bool keepPace, float most) {
    formation::PathFinder finder;
    const World field{{std::vector<std::string>(500, std::string(400, '.'))}};
    formation::Route route;
    float leaderSpeed = 0;
    route.begin();
    Offset at{100, 100}, place{160, 100};
    float largest = 0, biggestStep = 0, smallestStep = 99;
    int backwards = 0;
    for (int i = 0; i < 500; ++i) {
        const Offset before = place;
        if (i < 400) {
            place = {160 + static_cast<int>(i * x), 100 + static_cast<int>(i * y)};
            const float speed = static_cast<float>(std::hypot(place.x - before.x, place.y - before.y));
            leaderSpeed += (speed - leaderSpeed) * 0.2f;
        } else {
            leaderSpeed = 0;
        }
        if (place.x == at.x && place.y == at.y) continue;
        CHECK(route.plan(finder, field.view(), at, place, nullptr, i % 15 == 0));
        const Offset to = route.advance(
            at, 9, keepPace ? formation::Pace::keeping(mask, leaderSpeed) : formation::Pace{});
        backwards += (to.x - at.x) * x + (to.y - at.y) * y < -0.5f;
        const float step = static_cast<float>(std::hypot(to.x - at.x, to.y - at.y));
        at = to;
        if (i > 200 && i < 400) {
            largest = std::max(largest, static_cast<float>(std::hypot(place.x - at.x, place.y - at.y)));
            biggestStep = std::max(biggestStep, step), smallestStep = std::min(smallestStep, step);
        }
    }
    std::printf("leader %.1f,%.1f mask %d keep pace %d: gap up to %.0f, steps %.1f to %.1f, %d back\n",
                x, y, mask, keepPace, largest, smallestStep, biggestStep, backwards);
    CHECK(largest <= most);
    CHECK(backwards == 0);
    CHECK(biggestStep - smallestStep < 3.0f);
    CHECK(at.x == place.x && at.y == place.y);
}

void keepingUp() {
    keepingUp(5.5f, 0, 1, false, 40);  // the console's rules
    keepingUp(5.5f, 0, 1, true, 3);
    keepingUp(5.5f, 5.5f, 1, true, 3);
    keepingUp(5.6f, 0.3f, 1, true, 3);
    keepingUp(2.0f, 1.0f, 1, true, 3);  // gentle push
    keepingUp(4.9f, 0.9f, 1, true, 3);
    keepingUp(10, 0, 0, true, 3);  // hasted
    keepingUp(3.25f, 0, 3, true, 3);  // slowed
    keepingUp(3.25f, 3.25f, 3, true, 3);
}

// A leader wanders through random ruins with five followers. Nobody may shake,
// enter a wall or be left behind. As in the game, a push lasts for a while, the
// places only change when the leader moves, and a place inside a wall is kept
// when there is room near it.
void noShaking(bool keepPace, int mask, float leaderSpeed) {
    unsigned seed = 11;
    const auto random = [&](int n) {
        seed = seed * 1103515245u + 12345u;
        return static_cast<int>((seed >> 16) % n);
    };
    constexpr int kSide = 60, kRounds = 300, kSteps = 600;
    // The two by two formation, in cells: behind and beside the leader.
    static constexpr float kPlaces[5][2] = {{0, 4}, {4, 0}, {4, 4}, {7, 0}, {7, 4}};
    formation::PathFinder finder;
    int shaking = 0, inWalls = 0, leftBehind = 0, teleports = 0;
    for (int round = 0; round < kRounds; ++round) {
        World world{{std::vector<std::string>(kSide, std::string(kSide, '.'))}};
        for (int i = 0; i < 14; ++i) {  // walls, straight and slanted, two cells thick
            int x = random(kSide), y = random(kSide);
            const int dx = random(3) - 1, dy = random(3) - 1;
            for (int n = 5 + random(14); n > 0; --n, x += dx, y += dy)
                for (int t = 0; t < 2; ++t)
                    if (y >= 0 && y < kSide && x + t >= 0 && x + t < kSide) world.cells.rows[y][x + t] = '#';
        }
        for (int y = 27; y < 33; ++y)
            for (int x = 27; x < 33; ++x) world.cells.rows[y][x] = '.';
        const auto map = world.view();
        const auto openAt = [&](Offset p) {
            return p.x >= 0 && p.y >= 0 && world.cells.open(p.x / 16, p.y / 12);
        };
        const auto roomNear = [&](Offset p) {
            for (int y = -10; y <= 10; ++y)
                for (int x = -10; x <= 10; ++x)
                    if (openAt({p.x + x * 16, p.y + y * 12})) return true;
            return false;
        };
        Offset leader{30 * 16 + 8, 30 * 12 + 6};
        float leaderX = static_cast<float>(leader.x), leaderY = static_cast<float>(leader.y);
        Offset at[5], places[5], moved[5] = {};
        formation::Route routes[5];
        float recent = 0;  // the leader's speed
        int turns[5][kSteps] = {};
        for (int i = 0; i < 5; ++i) at[i] = places[i] = leader, routes[i].begin();
        float heading = random(628) / 100.0f;
        int held = 0;  // steps since the last turn
        for (int step = 0; step < kSteps; ++step) {
            ++held;
            if (held >= 15 && random(35) == 0) heading = random(628) / 100.0f, held = 0;
            const float ux = std::cos(heading), uy = std::sin(heading);
            const Offset ahead{static_cast<int>(leaderX + ux * leaderSpeed),
                               static_cast<int>(leaderY + uy * leaderSpeed)};
            if (!openAt(ahead)) {
                recent = 0;
            } else {
                leaderX += ux * leaderSpeed, leaderY += uy * leaderSpeed;
                recent += (leaderSpeed - recent) * 0.2f;
                leader = ahead;
                for (int i = 0; i < 5; ++i) {
                    const float back = kPlaces[i][0], side = kPlaces[i][1];
                    const Offset place{leader.x + static_cast<int>((-ux * back - uy * side) * 16),
                                       leader.y + static_cast<int>((-uy * back + ux * side) * 12)};
                    places[i] = roomNear(place) ? place : leader;
                    places[i] = {std::clamp(places[i].x, 0, kSide * 16 - 1),
                                 std::clamp(places[i].y, 0, kSide * 12 - 1)};
                }
            }
            for (int i = 0; i < 5; ++i) {
                const Offset place = places[i];
                if (place.x == at[i].x && place.y == at[i].y) continue;
                Offset to = at[i];
                if (!routes[i].walk(finder, map, to, place, &leader, (step + i) % 15 == 0, 9,
                                    keepPace ? formation::Pace::keeping(mask, recent)
                                             : formation::Pace{})) {
                    continue;
                }
                const Offset d{to.x - at[i].x, to.y - at[i].y};
                inWalls += !openAt(to);
                teleports += std::hypot(d.x, d.y) > 14.5;
                turns[i][step] = d.x * moved[i].x + d.y * moved[i].y < 0;
                if (d.x != 0 || d.y != 0) moved[i] = d;
                at[i] = to;
            }
        }
        for (int i = 0; i < 5; ++i) {
            for (int step = 10; step < kSteps; ++step) {
                int count = 0;
                for (int n = 0; n < 10; ++n) count += turns[i][step - n];
                if (count >= 4) {
                    ++shaking;
                    break;
                }
            }
            leftBehind += std::hypot(at[i].x - leader.x, at[i].y - leader.y) > 400;
        }
    }
    std::printf("keep pace %d, mask %d: %d followers through ruins: %d shook, %d steps in walls, %d left behind\n",
                keepPace, mask, kRounds * 5, shaking, inWalls, leftBehind);
    // A small loop at a corner now and then. A real fault gives 20 and up.
    CHECK(shaking <= 8);
    CHECK(inWalls == 0);
    CHECK(teleports == 0);
    CHECK(leftBehind == 0);
}

}  // namespace

int main() {
    directions();
    origins();
    speeds();
    paths();
    detours();
    lines();
    walking();
    keepingUp();
    noShaking(false, 1, 5.5f);
    noShaking(true, 1, 5.5f);
    noShaking(true, 0, 10.0f);
    noShaking(true, 3, 3.25f);
    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed != 0;
}
