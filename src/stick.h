// Stick and movement maths. No game access here, so it can be tested on its own.
// The rules and numbers are described in research/console-controls.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace stick {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
    bool atRest() const { return x == 0.0f && y == 0.0f; }
    float length() const { return std::sqrt(x * x + y * y); }
};

constexpr int kAxisMax = 32767;
constexpr int kDefaultDeadZonePercent = 20;
constexpr float kSmoothingNew = 0.2f;
constexpr float kSmoothingOld = 0.8f;

// Round dead zone. Movement starts from zero at its edge. Not capped at 1.
inline Vec2 read(int16_t rawX, int16_t rawY, int deadZonePercent) {
    const float x = rawX, y = rawY;
    const int length = static_cast<int>(std::sqrt(x * x + y * y));
    const float dead = kAxisMax * (deadZonePercent / 100.0f);
    if (length == 0 || length <= dead) return {};
    const float scale = (length - dead) / (kAxisMax - dead) / length;
    return {x * scale, y * scale};
}

inline Vec2 smooth(Vec2 now, Vec2 previous) {
    return {kSmoothingNew * now.x + kSmoothingOld * previous.x,
            kSmoothingNew * now.y + kSmoothingOld * previous.y};
}

enum class Pace { Normal, Hasted, Slowed };

// Pixels per update at full push. moveScale is the animation's own walking speed.
inline float paceFactor(int moveScale, Pace pace) {
    const float v = static_cast<float>(moveScale);
    if (moveScale < 2) return v * 0.5f;
    switch (pace) {
        case Pace::Hasted: return v + 1.0f;
        case Pace::Slowed: return v * 0.25f + 1.0f;
        default: return v * 0.5f + 1.0f;
    }
}

// Left and up count as at least a quarter push. A small push right or down is
// used as it is, without the pace. That difference is in the console version too.
inline float axisSpeed(float push, float factor) {
    if (push < 0.0f) return std::clamp(push, -1.0f, -0.25f) * factor;
    if (push < 0.25f) return push;
    return std::min(push, 1.0f) * factor;
}

// Moves whole pixels and keeps the rest for the next update.
inline int takeWholePixels(float& carried, float speed) {
    carried += speed;
    const int whole = static_cast<int>(carried);
    carried -= whole;
    return whole;
}

// Called once per turn of the character. The walking animation moves on to its
// next picture only when enough ground was covered, so the legs slow down with
// a gentle push. `covered` keeps the count between turns.
inline bool legsMove(float& covered, float speed) {
    covered += speed;
    if (covered <= 2.0f) return false;
    covered = 0.0f;
    return true;
}

// A footstep whose sound is still playing from last time is left out, except on
// every third update, when the old sound is cut off to make room.
inline bool footstepCutsIn(int updateCount) { return updateCount % 3 == 0; }

// One of 16 directions: 0 is down the map, 4 left, 8 up, 12 right.
inline int facing(float x, float y) {
    const int degrees = static_cast<int>(std::atan2(y, x) * 180.0 / 3.1415926535);
    int turned = degrees + (degrees < 90 ? 270 : -90);
    if (turned >= 360) turned -= 360;
    return static_cast<int>(turned / 22.5f);
}

// How far a refused step slides along the other axis.
inline int slideDistance(int dx, int dy) {
    return std::clamp(std::abs(dx + dy) >> 1, 0, 2);
}

// How hard a map cell is to cross. Terrain is the search map colour (0-15),
// occupancy is the game's byte for doors and creatures standing there.
inline int cellCost(int terrain, uint8_t occupancy) {
    static constexpr uint8_t kTerrain[16] = {204, 0, 0, 0, 0,   0,   0, 0,
                                             200, 0, 201, 0, 202, 203, 0, 0};
    int cost = 0;
    if (occupancy & 0x80) cost = 201;
    else if (occupancy & 0x01) cost = 200;
    else if (occupancy & 0x70) cost = 1;
    return std::max<int>(cost, kTerrain[terrain & 15]);
}

// Tries x first, then y. `step(x, y)` moves there and returns 0, or refuses and
// returns a slide distance. `x()` and `y()` give the current position. Returns
// true when a wall was in the way.
template <class Step, class GetX, class GetY>
bool moveWithSliding(float speedX, float speedY, int targetX, int targetY,
                     Step step, GetX x, GetY y) {
    int slide = step(targetX, y());
    bool blocked = slide != 0;
    if (slide != 0 && speedY != 0.0f) {
        // Always slides down the map, whichever way the stick points: the
        // console checks the target's position here, not the stick. The y step
        // below mostly undoes it.
        step(x(), y() + (targetX < 1 ? -slide : slide));
    }
    slide = step(x(), targetY);
    blocked |= slide != 0;
    if (slide != 0 && speedX != 0.0f) {
        step(x() + (speedX < 0.0f ? -slide : slide), y());
    }
    return blocked;
}

// A move in whole pixels, or a position.
struct Offset {
    int x = 0, y = 0;
};

// Finds a way past a wall that stops the character. Our own addition: the console
// lets them stand still at many slanted walls.
//
// When blocked, it looks for the nearest map cell that is further the way the
// stick points, and walks there. Each detour ends further ahead than any place
// before it, so the character cannot shake or circle. Without such a cell nearby,
// for example straight against a wall, they stand still.
class WallWalk {
public:
    void reset() { *this = {}; }

    // Call at every step. `at` is the position before it, `moved` what the
    // console's rules did and `distance` how far this step goes. `isFree` tells
    // if the character can stand at a position. Returns the move to make.
    template <class IsFree>
    Offset step(Offset at, Offset moved, bool blocked, float distance, float speedX, float speedY,
                int cellWidth, int cellHeight, IsFree isFree) {
        constexpr float kSameWay = 0.97f;
        const float length = std::sqrt(speedX * speedX + speedY * speedY);
        if (length == 0.0f) return moved;
        const float aheadX = speedX / length, aheadY = speedY / length;
        if (aheadX * aheadX_ + aheadY * aheadY_ < kSameWay) {
            aheadX_ = aheadX, aheadY_ = aheadY;
            furthest_ = ahead(at);
            count_ = 0;
        }
        furthest_ = std::max(furthest_, ahead(at));

        const bool further = ahead({at.x + moved.x, at.y + moved.y}) > furthest_ + 0.01f;
        if (!blocked && (further || count_ == 0)) {
            count_ = 0;
            return moved;
        }
        if (count_ == 0) findWay(at, cellWidth, cellHeight, isFree);
        if (count_ == 0) return further ? moved : Offset{};
        return follow(at, static_cast<int>(distance), isFree);
    }

private:
    static constexpr int kReach = 3;  // cells to each side
    static constexpr int kSide = 2 * kReach + 1;

    float ahead(Offset spot) const { return spot.x * aheadX_ + spot.y * aheadY_; }

    template <class IsFree>
    void findWay(Offset at, int cellWidth, int cellHeight, IsFree isFree) {
        constexpr float kFurther = 3.0f;  // pixels
        static constexpr int kStepX[4] = {1, -1, 0, 0}, kStepY[4] = {0, 0, 1, -1};
        struct Cell {
            int x, y, from, moves;
        };
        Cell cells[kSide * kSide] = {{0, 0, -1, 0}};
        bool seen[kSide][kSide] = {};
        seen[kReach][kReach] = true;
        int count = 1, best = -1;
        float bestAhead = furthest_ + kFurther;
        for (int i = 0; i < count; ++i) {
            // The nearest ones win. Among those, the one furthest ahead.
            if (best >= 0 && cells[i].moves >= cells[best].moves) break;
            for (int d = 0; d < 4; ++d) {
                const int x = cells[i].x + kStepX[d], y = cells[i].y + kStepY[d];
                if (std::max(std::abs(x), std::abs(y)) > kReach) continue;
                bool& done = seen[y + kReach][x + kReach];
                if (done) continue;
                done = true;
                const Offset spot{at.x + x * cellWidth, at.y + y * cellHeight};
                if (!isFree(spot)) continue;
                cells[count] = {x, y, i, cells[i].moves + 1};
                if (ahead(spot) > bestAhead) bestAhead = ahead(spot), best = count;
                ++count;
            }
        }
        if (best < 0) return;
        count_ = cells[best].moves;
        next_ = 0;
        for (int i = best, n = count_; n > 0; i = cells[i].from)
            way_[--n] = {at.x + cells[i].x * cellWidth, at.y + cells[i].y * cellHeight};
    }

    template <class IsFree>
    Offset follow(Offset at, int distance, IsFree isFree) {
        Offset now = at;
        while (distance > 0 && next_ < count_) {
            const Offset goal = way_[next_];
            if (!isFree(goal)) {  // someone stepped in the way
                count_ = 0;
                break;
            }
            const int x = std::clamp(goal.x - now.x, -distance, distance);
            const int y = std::clamp(goal.y - now.y, -distance, distance);
            now = {now.x + x, now.y + y};
            distance -= std::abs(x) + std::abs(y);
            if (now.x == goal.x && now.y == goal.y) ++next_;
        }
        if (next_ >= count_) count_ = 0;
        return {now.x - at.x, now.y - at.y};
    }

    float aheadX_ = 0.0f, aheadY_ = 0.0f;  // the way pushed when this began
    float furthest_ = 0.0f;
    Offset way_[kSide * kSide] = {};  // positions to walk through
    int count_ = 0, next_ = 0;
};

// The camera covers part of the remaining distance each update.
constexpr float kFollowKeep = 1.0f - 3.3333332538604736f / 15.0f;
constexpr int kFollowArrived = 5;

inline int followAxis(int cameraCentre, int leader) {
    return static_cast<int>((cameraCentre - leader) * kFollowKeep + leader);
}

}  // namespace stick
