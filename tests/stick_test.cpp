// Checks the movement rules against the numbers in research/console-controls.md.
#include "stick.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

bool near(float a, float b) { return std::fabs(a - b) < 0.0005f; }

void deadZone() {
    CHECK(stick::read(0, 0, 20).atRest());
    CHECK(stick::read(6553, 0, 20).atRest());        // just inside 20%
    CHECK(!stick::read(6554, 0, 20).atRest());       // just outside
    CHECK(stick::read(4600, 4600, 20).atRest());     // round, not per axis
    CHECK(!stick::read(4700, 4700, 20).atRest());
    CHECK(near(stick::read(32767, 0, 20).x, 1.0f));
    CHECK(near(stick::read(0, -32767, 20).y, -1.0f));
    CHECK(near(stick::read(19660, 0, 20).x, 0.5f));  // halfway from edge to full
    CHECK(stick::read(32767, 32767, 20).length() > 1.4f);  // not capped
    CHECK(!stick::read(-32768, -32768, 20).atRest());
    CHECK(near(stick::read(32767, 0, 0).x, 1.0f));
    const auto diagonal = stick::read(12000, -24000, 20);
    CHECK(near(diagonal.y / diagonal.x, -2.0f));     // direction is kept
}

void smoothing() {
    stick::Vec2 s;
    s = stick::smooth({1, 0}, s);
    CHECK(near(s.x, 0.2f));
    s = stick::smooth({1, 0}, s);
    CHECK(near(s.x, 0.36f));
    for (int i = 0; i < 60; ++i) s = stick::smooth({1, 0}, s);
    CHECK(near(s.x, 1.0f));
}

void speed() {
    using stick::Pace;
    CHECK(near(stick::paceFactor(9, Pace::Normal), 5.5f));
    CHECK(near(stick::paceFactor(9, Pace::Hasted), 10.0f));
    CHECK(near(stick::paceFactor(9, Pace::Slowed), 3.25f));
    for (auto pace : {Pace::Normal, Pace::Hasted, Pace::Slowed})
        CHECK(near(stick::paceFactor(1, pace), 0.5f));

    CHECK(near(stick::axisSpeed(-0.01f, 4), -1.0f));  // tiny left is a quarter push
    CHECK(near(stick::axisSpeed(0.01f, 4), 0.01f));   // tiny right barely moves
    CHECK(near(stick::axisSpeed(0.25f, 4), 1.0f));
    CHECK(near(stick::axisSpeed(-1.3f, 4), -4.0f));
    CHECK(near(stick::axisSpeed(1.3f, 4), 4.0f));
    CHECK(stick::axisSpeed(0, 4) == 0);

    float carried = 0;
    int moved = 0;
    for (int i = 0; i < 100; ++i) moved += stick::takeWholePixels(carried, 5.5f);
    CHECK(moved == 550);
    carried = 0, moved = 0;
    for (int i = 0; i < 100; ++i) moved += stick::takeWholePixels(carried, -0.25f);
    CHECK(moved == -25);
}

void facing() {
    CHECK(stick::facing(0, 1) == 0);
    CHECK(stick::facing(-1, 0) == 4);
    CHECK(stick::facing(0, -1) == 8);
    CHECK(stick::facing(1, 0) == 12);
    CHECK(stick::facing(-1, 1) == 2);
    CHECK(stick::facing(1, 1) == 14);
    for (int d = 0; d < 3600; ++d) {
        const float a = d * 3.1415926535f / 1800.0f;
        const int f = stick::facing(std::cos(a), std::sin(a));
        if (f < 0 || f > 15) return CHECK(!"facing out of range");
    }
}

void cells() {
    CHECK(stick::cellCost(1, 0) == 0);
    CHECK(stick::cellCost(0, 0) == 204);
    CHECK(stick::cellCost(8, 0) == 200);
    CHECK(stick::cellCost(10, 0) == 201);
    CHECK(stick::cellCost(12, 0) == 202);
    CHECK(stick::cellCost(13, 0) == 203);
    CHECK(stick::cellCost(1, 0x01) == 200);
    CHECK(stick::cellCost(1, 0x80) == 201);
    CHECK(stick::cellCost(1, 0x81) == 201);
    CHECK(stick::cellCost(1, 0x10) == 1);
    CHECK(stick::cellCost(1, 0x02) == 0);
    CHECK(stick::cellCost(0, 0x01) == 204);
}

struct Walker {
    int x = 100, y = 100;
    bool wallX = false, wallY = false;
    int step(int nx, int ny) {
        if ((wallX && nx != x) || (wallY && ny != y)) return stick::slideDistance(nx - x, ny - y);
        x = nx, y = ny;
        return 0;
    }
    void go(int dx, int dy) {
        stick::moveWithSliding(
            float(dx), float(dy), x + dx, y + dy,
            [&](int a, int b) { return step(a, b); },
            [&] { return x; }, [&] { return y; });
    }
};

void sliding() {
    CHECK(stick::slideDistance(5, 0) == 2);
    CHECK(stick::slideDistance(3, 0) == 1);
    CHECK(stick::slideDistance(-1, 0) == 0);

    Walker open;
    open.go(5, -3);
    CHECK(open.x == 105 && open.y == 97);

    Walker straight;  // pushing straight into a wall does not slide
    straight.wallX = true;
    straight.go(5, 0);
    CHECK(straight.x == 100 && straight.y == 100);

    Walker left;  // blocked in y, slides the way the stick leans
    left.wallY = true;
    left.go(-4, 5);
    CHECK(left.x == 94 && left.y == 100);

    // Blocked in x, the slide goes down the map. The y step after it still
    // goes to the place the stick asked for.
    std::vector<int> visited;
    int y = 100;
    stick::moveWithSliding(
        5.0f, -3.0f, 105, 97,
        [&](int nx, int ny) {
            if (nx != 100) return 2;
            visited.push_back(y = ny);
            return 0;
        },
        [] { return 100; }, [&] { return y; });
    CHECK(visited.size() == 2 && visited[0] == 102 && visited[1] == 97);
}

// How far a push gets along a slanted wall made of 16x12 map cells, compared
// with the part of the push that points along it.
struct Along {
    float progress = 0;
    float speed = 0;  // compared with the same push on open ground
    bool wentThrough = false;
};

Along alongWall(int wallDegrees, int pushDegrees, bool smoothWalls) {
    constexpr float kRadians = 3.1415926535f / 180.0f;
    const float wallX = std::cos(wallDegrees * kRadians), wallY = std::sin(wallDegrees * kRadians);
    const auto behindWall = [&](int px, int py) {
        const int cx = (px / 16) * 16 + 8 - 8008, cy = (py / 12) * 12 + 6 - 6006;
        return cy * wallX - cx * wallY > 0;
    };
    int x = 8008 + int(wallY * 40), y = 6006 - int(wallX * 40);
    const float speedX = stick::axisSpeed(std::cos(pushDegrees * kRadians), 5.5f);
    const float speedY = stick::axisSpeed(std::sin(pushDegrees * kRadians), 5.5f);
    float carriedX = 0, carriedY = 0;
    int fromX = 0, fromY = 0;
    stick::WallWalk wallWalk;
    for (int i = 0; i < 300; ++i) {
        if (i == 100) fromX = x, fromY = y;
        const int dx = stick::takeWholePixels(carriedX, speedX);
        const int dy = stick::takeWholePixels(carriedY, speedY);
        const int oldX = x, oldY = y;
        const bool blocked = stick::moveWithSliding(
            speedX, speedY, x + dx, y + dy,
            [&](int nx, int ny) {
                if (behindWall(nx, ny)) return stick::slideDistance(nx - x, ny - y);
                x = nx, y = ny;
                return 0;
            },
            [&] { return x; }, [&] { return y; });
        if (smoothWalls) {
            const auto offset = wallWalk.step(
                {oldX, oldY}, {x - oldX, y - oldY}, blocked, std::hypot(float(dx), float(dy)), speedX,
                speedY, 16, 12, [&](stick::Offset spot) { return !behindWall(spot.x, spot.y); });
            x = oldX + offset.x, y = oldY + offset.y;
        }
    }
    const float wanted = 200 * (speedX * wallX + speedY * wallY);
    return {((x - fromX) * wallX + (y - fromY) * wallY) / wanted,
            std::hypot(float(x - fromX), float(y - fromY)) / (200 * std::hypot(speedX, speedY)),
            behindWall(x, y)};
}

void slantedWalls() {
    int cases = 0, stuck[2] = {}, through = 0, headOn = 0;
    float fastest = 0;
    for (int wall = 0; wall < 360; wall += 5)
        for (int push = 0; push < 360; push += 5) {
            // The console's rules bend the push a little, so go by the real direction.
            const float speedX = stick::axisSpeed(std::cos(push * 0.0174533f), 5.5f);
            const float speedY = stick::axisSpeed(std::sin(push * 0.0174533f), 5.5f);
            const int real = int(std::lround(std::atan2(speedY, speedX) * 57.29578f));
            const int angle = ((real - wall) % 360 + 360) % 360;  // 90 is head on
            if (angle < 5 || angle > 175) continue;
            const Along console = alongWall(wall, push, false), smooth = alongWall(wall, push, true);
            through += smooth.wentThrough;
            if (angle > 60 && angle < 120) {
                headOn += angle == 90 && wall % 90 == 0 && std::fabs(smooth.progress) > 0.05f &&
                          std::fabs(console.progress) < 0.05f;
                continue;
            }
            ++cases;
            stuck[0] += console.progress < 0.1f;
            stuck[1] += smooth.progress < 0.1f;
            fastest = std::max(fastest, smooth.speed);
        }
    std::printf("  %d wall and stick angles: console stuck in %d, smooth walls in %d; top speed %.2f\n",
                cases, stuck[0], stuck[1], fastest);
    CHECK(through == 0);
    CHECK(headOn == 0);
    CHECK(stuck[1] * 50 < cases);
    CHECK(fastest <= 1.0f);
}

// How often someone came to a spot in the last two seconds, this time included.
int visits(const std::vector<std::pair<int, int>>& trail, int x, int y) {
    int count = 1;
    bool away = false;
    for (size_t i = trail.size(), n = 0; i > 0 && n < 60; ++n) {
        --i;
        const int far = std::max(std::abs(trail[i].first - x), std::abs(trail[i].second - y));
        if (far > 2) away = true;
        else if (away && far == 0) ++count, away = false;
    }
    return count;
}

// Pushes in 16 directions on maps of random obstacles. Someone who gets nowhere
// must stand still, not shake.
void noShaking() {
    constexpr int kSide = 24;
    unsigned seed = 1;
    const auto random = [&] { return (seed = seed * 1103515245u + 12345u) >> 16 & 0x7FFF; };
    int shaking = 0, through = 0, cases = 0;
    for (int map = 0; map < 200; ++map) {
        bool wall[kSide][kSide];
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x)
                wall[y][x] = x < 1 || y < 1 || x > kSide - 2 || y > kSide - 2 || random() % 100 < 25;
        wall[12][12] = false;
        const auto blockedAt = [&](int px, int py) {
            const int cx = px / 16, cy = py / 12;
            return px < 0 || py < 0 || cx >= kSide || cy >= kSide || wall[cy][cx];
        };
        for (int direction = 0; direction < 16; ++direction) {
            const float angle = direction * 0.3926991f;
            const float speedX = stick::axisSpeed(std::cos(angle), 5.5f);
            const float speedY = stick::axisSpeed(std::sin(angle), 5.5f);
            int x = 12 * 16 + 8, y = 12 * 12 + 6;
            float carriedX = 0, carriedY = 0;
            stick::WallWalk wallWalk;
            std::vector<std::pair<int, int>> trail;
            int mostVisits = 0;
            for (int i = 0; i < 400; ++i) {
                const int dx = stick::takeWholePixels(carriedX, speedX);
                const int dy = stick::takeWholePixels(carriedY, speedY);
                const int oldX = x, oldY = y;
                const bool blocked = stick::moveWithSliding(
                    speedX, speedY, x + dx, y + dy,
                    [&](int nx, int ny) {
                        if (blockedAt(nx, ny)) return stick::slideDistance(nx - x, ny - y);
                        x = nx, y = ny;
                        return 0;
                    },
                    [&] { return x; }, [&] { return y; });
                const auto offset = wallWalk.step(
                    {oldX, oldY}, {x - oldX, y - oldY}, blocked, std::hypot(float(dx), float(dy)),
                    speedX, speedY, 16, 12,
                    [&](stick::Offset spot) { return !blockedAt(spot.x, spot.y); });
                x = oldX + offset.x, y = oldY + offset.y;
                if (x != oldX || y != oldY) mostVisits = std::max(mostVisits, visits(trail, x, y));
                trail.push_back({x, y});
                through += blockedAt(x, y);
            }
            ++cases;
            shaking += mostVisits > 2;
        }
    }
    std::printf("  %d pushes among obstacles: shaking in %d\n", cases, shaking);
    CHECK(shaking == 0);
    CHECK(through == 0);
}

void legs() {
    const auto movesIn30Turns = [](float speed) {
        float covered = 0.0f;
        int moves = 0;
        for (int i = 0; i < 30; ++i) moves += stick::legsMove(covered, speed);
        return moves;
    };
    CHECK(movesIn30Turns(5.5f) == 30);
    CHECK(movesIn30Turns(2.1f) == 30);
    CHECK(movesIn30Turns(2.0f) == 15);  // exactly 2 is not enough
    CHECK(movesIn30Turns(1.375f) == 15);
    CHECK(movesIn30Turns(0.7f) == 10);
    CHECK(movesIn30Turns(0.0f) == 0);
}

// Half-second sounds, two in turn, a step every 5 updates: the console plays two
// steps out of three.
void footstepSounds() {
    int endsAt[2] = {}, played = 0;
    for (int step = 0; step < 60; ++step) {
        const int now = 30 + step * 5;
        int& end = endsAt[step % 2];
        if (now < end && !stick::footstepCutsIn(now)) continue;
        end = now + 16;
        ++played;
    }
    CHECK(played == 40);
}

void camera() {
    CHECK(stick::followAxis(500, 500) == 500);
    CHECK(stick::followAxis(1000, 0) == 777);
    int c = 0, updates = 0;
    while (std::abs(1000 - c) > stick::kFollowArrived && updates < 1000)
        c = stick::followAxis(c, 1000), ++updates;
    CHECK(updates > 10 && updates < 30);
}

}  // namespace

int main() {
    deadZone();
    smoothing();
    speed();
    facing();
    cells();
    sliding();
    slantedWalls();
    noShaking();
    legs();
    footstepSounds();
    camera();
    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed != 0;
}
