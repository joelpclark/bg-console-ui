// Where party members walk behind the leader, and how they get there. No game
// access here, so it can be tested on its own.
// The rules and numbers are described in research/console-controls.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "stick.h"

namespace formation {

using stick::Offset;

// The way the group faces, in degrees: 0 is up the map, 90 right, 180 down.
inline int direction(stick::Vec2 push, int number) {
    const double degrees = std::atan2(push.x, -push.y) * 57.2958;
    return static_cast<int>(number == 5 ? degrees + 45.0 : degrees);
}

// The point the formation is laid out around. In some shapes the leader's own
// place is not the middle, so the others are moved to fit the leader.
// Returns false for the shape in which nobody follows.
inline bool origin(Offset& point, stick::Vec2 push, int number) {
    if (number == 0) return false;
    const float length = push.length();
    if (length == 0.0f) return true;
    const float x = push.x / length, y = push.y / length;
    const auto shift = [&](float ahead, float right) {
        point.x = static_cast<int>(static_cast<int>(point.x - y * right) + x * ahead);
        point.y = static_cast<int>(static_cast<int>(point.y + x * right) + y * ahead);
    };
    switch (number) {
        case 3: shift(86.0f, 10.0f); break;
        case 6:
        case 7: shift(0.0f, 32.0f); break;
        case 8: shift(90.0f, 0.0f); break;
        case 10: shift(0.0f, -6.0f); break;
        default: break;
    }
    return true;
}

// Whole pixels per update. Members far from their place hurry, near it they slow down.
inline float hurry(float distance) { return std::clamp(distance / 50.0f, 0.6f, 1.5f); }
inline int followSpeed(int moveScale, float distance) {
    return static_cast<int>(moveScale * hurry(distance));
}

// How a follower walks in one update. The defaults are the console's rules.
// There, followers only reach the leader's speed once they are some way behind,
// and slowed ones wait for their turn and then take one big step.
struct Pace {
    bool keep = false;    // our own addition: as fast as the leader, and smoothly
    float share = 1.0f;   // part of a whole step
    float leader = 0.0f;  // the leader's recent speed

    static Pace keeping(int turnMask, float leader) {
        // Slowed is half speed, in small steps at every update.
        return {true, turnMask <= 1 ? 1.0f : 2.0f / (turnMask + 1), leader};
    }
    float speed(int moveScale, float distance) const {
        const float own = static_cast<float>(followSpeed(moveScale, distance)) * share;
        if (!keep) return own;
        constexpr float kCatchUp = 1.0f;
        return std::max(own, std::min(leader + kCatchUp, 1.5f * moveScale * share));
    }
};

// Called at every step with the length of it. True when the legs move on to
// their next picture.
inline bool followerLegsMove(float& covered, int moveScale, float step) {
    covered += step;
    if (covered < 1.5f * moveScale) return false;
    covered = 0.0f;
    return true;
}

// Can one walk from one position to another in a straight line? `isOpen(x, y)`
// tells it for a map cell. Walking rounds to whole pixels and can clip a corner
// that the exact line just misses. With a margin of 1 it cannot.
template <class IsOpen>
bool lineIsClear(Offset from, Offset to, int cellWidth, int cellHeight, IsOpen isOpen,
                 int margin = 0) {
    const int dx = to.x - from.x, dy = to.y - from.y;
    const int steps = std::max({std::abs(dx), std::abs(dy), 1});
    int last[4] = {-1, -1, -1, -1};
    for (int i = 0; i <= steps; ++i) {
        const int x = from.x + dx * i / steps, y = from.y + dy * i / steps;
        const int cells[4] = {std::max(0, x - margin) / cellWidth,
                              std::max(0, y - margin) / cellHeight, (x + margin) / cellWidth,
                              (y + margin) / cellHeight};
        if (std::equal(cells, cells + 4, last)) continue;
        std::copy(cells, cells + 4, last);
        for (int cy = cells[1]; cy <= cells[3]; ++cy)
            for (int cx = cells[0]; cx <= cells[2]; ++cx)
                if (!isOpen(cx, cy)) return false;
    }
    return true;
}

// The length of a way in pixels, starting at `from`.
inline float lengthOf(Offset from, const std::vector<Offset>& way) {
    float length = 0.0f;
    for (const Offset p : way) {
        length += std::hypot(static_cast<float>(p.x - from.x), static_cast<float>(p.y - from.y));
        from = p;
    }
    return length;
}

// Is it a long way around, compared to the straight line?
inline bool isDetour(float length, float straight) { return length > 2.0f * straight + 200.0f; }

// Finds a way over the map cells around walls. If the goal cannot be reached,
// the way leads to the nearest place that can.
class PathFinder {
public:
    static constexpr int kBlocked = 0;

    // `cost(x, y)` is kBlocked, or 1 and up for how unwelcome a cell is. The
    // result starts with the first cell after `from`.
    template <class Cost>
    std::vector<Offset> find(int width, int height, Offset from, Offset to, Cost cost) {
        if (from.x < 0 || from.y < 0 || from.x >= width || from.y >= height) return {};
        if (width != width_ || height != height_) {
            width_ = width, height_ = height;
            nodes_.assign(static_cast<size_t>(width) * height, {});
            search_ = 0;
        }
        ++search_;
        open_.clear();
        const auto toGo = [&](int x, int y) {
            const int dx = std::abs(x - to.x), dy = std::abs(y - to.y);
            return kStraight * std::max(dx, dy) + (kDiagonal - kStraight) * std::min(dx, dy);
        };
        const int start = from.y * width + from.x;
        nodes_[start] = {search_, 0, -1, false};
        push({toGo(from.x, from.y), start});
        int nearest = start, nearestToGo = toGo(from.x, from.y);

        for (int visited = 0; !open_.empty() && visited < kMostCells;) {
            const int at = pop();
            if (nodes_[at].done) continue;
            nodes_[at].done = true;
            ++visited;
            const int x = at % width, y = at / width;
            const int left = toGo(x, y);
            if (left < nearestToGo) nearest = at, nearestToGo = left;
            if (left == 0) break;

            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= width || ny >= height)
                        continue;
                    Node& next = nodes_[ny * width + nx];
                    if (next.search == search_ && next.done) continue;
                    const int weight = cost(nx, ny);
                    if (weight == kBlocked) continue;
                    const bool diagonal = dx != 0 && dy != 0;
                    // Not through the gap between two corners that touch.
                    if (diagonal && (cost(nx, y) == kBlocked || cost(x, ny) == kBlocked)) continue;
                    const int spent = nodes_[at].spent + weight * (diagonal ? kDiagonal : kStraight);
                    if (next.search == search_ && next.spent <= spent) continue;
                    next = {search_, spent, at, false};
                    push({spent + toGo(nx, ny), ny * width + nx});
                }
            }
        }
        std::vector<Offset> way;
        for (int i = nearest; i != start; i = nodes_[i].from) way.push_back({i % width, i / width});
        std::reverse(way.begin(), way.end());
        return way;
    }

private:
    static constexpr int kStraight = 5, kDiagonal = 7;
    static constexpr int kMostCells = 12000;
    struct Node {
        unsigned search = 0;  // which search wrote this
        int spent = 0, from = -1;
        bool done = false;
    };
    struct Open {
        int total, node;
        bool operator<(const Open& other) const { return total > other.total; }
    };
    void push(Open entry) {
        open_.push_back(entry);
        std::push_heap(open_.begin(), open_.end());
    }
    int pop() {
        std::pop_heap(open_.begin(), open_.end());
        const int node = open_.back().node;
        open_.pop_back();
        return node;
    }
    int width_ = 0, height_ = 0;
    unsigned search_ = 0;
    std::vector<Node> nodes_;
    std::vector<Open> open_;
};

// The way one follower is walking. The place in the formation moves with the
// leader, so the way is checked at every step.
class Route {
public:
    // The map as this follower sees it. `isOpen(x, y)` tells if they fit in a
    // cell, `isCrowded(x, y)` if someone stands there.
    template <class IsOpen, class IsCrowded>
    struct Map {
        int width, height, cellWidth, cellHeight;
        IsOpen isOpen;
        IsCrowded isCrowded;
    };

    void begin() {
        way_.clear();
        next_ = 0;
        searchNow_ = true;
        covered_ = 0.0f;
    }

    // One update: decides the way and walks on. `at` never enters a wall. Returns
    // false when there is nowhere to go for now.
    template <class M>
    bool walk(PathFinder& finder, const M& map, Offset& at, Offset target, const Offset* nearLeader,
              bool searchTime, int moveScale, const Pace& pace) {
        const auto openAt = [&](Offset p) {
            return map.isOpen(p.x / map.cellWidth, p.y / map.cellHeight);
        };
        if (searchTime) margin_ = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!plan(finder, map, at, target, nearLeader, searchTime)) return false;
            const Offset to = advance(at, moveScale, pace);
            if (openAt(to) || !openAt(at)) {
                at = to;
                return true;
            }
            // About to clip a corner, or a door closed. Find a more careful way.
            margin_ = 1;
            way_.clear();
            next_ = 0;
            searchNow_ = true;
        }
        return false;
    }

    // Straight to `target` if nothing is in between. If not, they first finish the
    // piece they are on. A new way is looked for at its end and when `searchTime`
    // is true. With `nearLeader` they go there when the way is a long detour.
    // Returns false when there is nowhere to go for now.
    template <class M>
    bool plan(PathFinder& finder, const M& map, Offset at, Offset target, const Offset* nearLeader,
              bool searchTime) {
        const float straight = std::hypot(static_cast<float>(target.x - at.x),
                                          static_cast<float>(target.y - at.y));
        const bool sameCell = at.x / map.cellWidth == target.x / map.cellWidth &&
                              at.y / map.cellHeight == target.y / map.cellHeight;
        if (sameCell || lineIsClear(at, target, map.cellWidth, map.cellHeight, map.isOpen, margin_)) {
            way_.assign(1, target);
            next_ = 0;
            distance_ = straight;
            searchNow_ = true;  // for when the line is lost at the end of this piece
            return true;
        }
        const bool atEnd = next_ >= way_.size();
        if (searchTime || (atEnd && (searchNow_ || --wait_ <= 0))) {
            way_ = search(finder, map, at, target);
            if (nearLeader && isDetour(lengthOf(at, way_), straight))
                way_ = search(finder, map, at, *nearLeader);
            next_ = 0;
            distance_ = straight;
            searchNow_ = !way_.empty();
            wait_ = 4;  // nothing found: try again after a few updates
        }
        return next_ < way_.size();
    }

    // Walks on and returns the new position.
    Offset advance(Offset at, int moveScale, const Pace& pace = {}) {
        // Keep the fraction of a pixel, unless something else moved the character.
        if (static_cast<int>(std::lround(x_)) != at.x || static_cast<int>(std::lround(y_)) != at.y)
            x_ = static_cast<float>(at.x), y_ = static_cast<float>(at.y);
        const float speed = pace.speed(moveScale, distance_);
        float left = speed;
        while (next_ < way_.size() && left > 0.0f) {
            const Offset goal = way_[next_];
            const float dx = goal.x - x_, dy = goal.y - y_;
            const float length = std::sqrt(dx * dx + dy * dy);
            if (length <= left) {
                x_ = static_cast<float>(goal.x), y_ = static_cast<float>(goal.y);
                left -= length;
                ++next_;
            } else {
                x_ += dx / length * left, y_ += dy / length * left;
                left = 0.0f;
            }
        }
        step_ = pace.keep ? speed - left : speed;  // the console counts the whole step
        return {static_cast<int>(std::lround(x_)), static_cast<int>(std::lround(y_))};
    }

    bool legsMove(int moveScale) { return followerLegsMove(covered_, moveScale, step_); }

private:
    // A way around walls, in as few straight lines as possible.
    template <class M>
    std::vector<Offset> search(PathFinder& finder, const M& map, Offset at, Offset goal) {
        constexpr int kAroundOthers = 4;  // through them only if the way around is long
        const Offset from{at.x / map.cellWidth, at.y / map.cellHeight};
        const Offset to{goal.x / map.cellWidth, goal.y / map.cellHeight};
        const auto cells = finder.find(map.width, map.height, from, to, [&](int x, int y) {
            return !map.isOpen(x, y) ? PathFinder::kBlocked : map.isCrowded(x, y) ? kAroundOthers : 1;
        });
        std::vector<Offset> all, way;
        for (const Offset c : cells) {
            all.push_back({c.x * map.cellWidth + map.cellWidth / 2,
                           c.y * map.cellHeight + map.cellHeight / 2});
        }
        if (!cells.empty() && cells.back().x == to.x && cells.back().y == to.y) all.back() = goal;
        Offset last = at;
        for (size_t i = 0; i < all.size(); ++i) {
            // Corners that can be cut off are left out.
            if (i + 1 < all.size() &&
                lineIsClear(last, all[i + 1], map.cellWidth, map.cellHeight, map.isOpen, margin_)) {
                continue;
            }
            way.push_back(all[i]);
            last = all[i];
        }
        return way;
    }

    std::vector<Offset> way_;
    size_t next_ = 0;
    bool searchNow_ = true;
    int wait_ = 0;
    int margin_ = 0;  // distance to keep from walls, in pixels
    float distance_ = 0.0f;  // to the target, sets the speed
    float step_ = 0.0f;      // length of the last step
    float covered_ = 0.0f;   // since the legs last moved
    float x_ = 0.0f, y_ = 0.0f;
};

}  // namespace formation
