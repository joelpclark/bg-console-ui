#include "follow.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "log.h"
#include "movement.h"

using engine::Point;
using engine::Sprite;
using movement::cellAt;

namespace {

constexpr int kNoAction = 0;
constexpr int kUpdatesPerSearch = 15;
constexpr int kUpdatesPerFacing = 5;

// While doing one of these, a character does not follow.
bool isBusy(int16_t action) {
    static constexpr int16_t kBusy[] = {1,   60,  86,  93,  96,  99,  111, 120,
                                        121, 137, 138, 150, 167, 168, 334};
    return std::find(std::begin(kBusy), std::end(kBusy), action) != std::end(kBusy);
}

stick::Offset offset(Point p) { return {p.x, p.y}; }
bool same(Point a, Point b) { return a.x == b.x && a.y == b.y; }

// Followers walk through creatures. Only walls and closed doors stop them.
bool isOpen(engine::Area area, int space, int cellX, int cellY) {
    constexpr uint8_t kDoors = 0x81;
    constexpr int kWall = 200;
    const int reach = std::max(0, (space - 2) / 2);
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            if (std::abs(dx) + std::abs(dy) > reach + 1) continue;
            const int x = cellX + dx, y = cellY + dy;
            if (x < 0 || y < 0 || x >= area.cellsWide() || y >= area.cellsHigh()) return false;
            const uint8_t occupancy = area.occupancy()[area.cellsWide() * y + x];
            if (stick::cellCost(area.terrainAt(x, y), occupancy & kDoors) >= kWall) return false;
        }
    }
    return true;
}

// Places near the edge of the map are moved inside.
Point insideMap(engine::Area area, int space, Point p) {
    const Point cell = cellAt(p);
    const int right = area.cellsWide() - space, bottom = area.cellsHigh() - space;
    if (cell.x >= space && cell.y >= space && cell.x < right && cell.y < bottom) return p;
    return {std::clamp(cell.x, space, std::max(space, right)) * engine::kCellWidth,
            std::clamp(cell.y, space, std::max(space, bottom)) * engine::kCellHeight};
}

}  // namespace

PartyFollow::Follower& PartyFollow::entry(int id) {
    for (Follower& f : followers_)
        if (f.id == id) return f;
    followers_.push_back({});
    followers_.back().id = id;
    return followers_.back();
}

bool PartyFollow::isWalking(int id) const {
    for (const Follower& f : followers_)
        if (f.id == id) return f.going;
    return false;
}

PartyFollow::LeftAlone::LeftAlone(Sprite leader) {
    for (int id : engine::game().selectedIds()) {
        const Sprite who = engine::findSprite(id);
        if (!who || id == leader.id() || who.steppingAside() != 0) continue;
        who.steppingAside() = 1;
        marked_.push_back(who);
    }
}

PartyFollow::LeftAlone::~LeftAlone() {
    for (Sprite who : marked_) who.steppingAside() = 0;
}

void PartyFollow::lead(Sprite leader, stick::Vec2 push, stick::Offset moved) {
    const float speed = std::hypot(static_cast<float>(moved.x), static_cast<float>(moved.y));
    leaderSpeed_ += (speed - leaderSpeed_) * 0.2f;
    const engine::Game game = engine::game();
    const std::vector<int> ids = game.selectedIds();
    const int number = game.formation();
    stick::Offset origin = offset(leader.position());
    if (ids.size() < 2 || !formation::origin(origin, push, number)) return;

    const std::vector<Point> places =
        game.formationPlaces(number, formation::direction(push, number));
    if (places.size() < ids.size()) return;

    const engine::Area area = leader.area();
    const auto here = [&](Sprite who) { return who.area().self == area.self; };
    std::vector<Sprite> group;
    for (int id : ids) {
        const Sprite who = engine::findSprite(id);
        if (who) group.push_back(who);
    }
    // The group must not be in its own way while places are checked.
    for (Sprite who : group)
        if (here(who)) who.leaveSearchMap(cellAt(who.position()));

    for (size_t i = 0; i < group.size(); ++i) {
        const Sprite who = group[i];
        if (who.id() == leader.id() || !here(who) || !who.canBeOrdered()) continue;
        Point target{origin.x + places[i].x * engine::kCellWidth / 1000,
                     origin.y + places[i].y * engine::kCellHeight / 1000};
        const Point from = cellAt(who.position());
        Point cell = cellAt(target);
        // No room there: to the leader instead. Next to a wall that can change at
        // every step, so with `stayTogether` it is kept up for a moment.
        constexpr int kKeepUp = 15;  // updates
        Follower& f = entry(who.id());
        const int now = engine::updateCount();
        const int left = f.toLeaderUntil - now;
        const bool keepUp = stayTogether && left > 0 && left <= kKeepUp;
        const bool room =
            same(from, cell) || area.findStandingPlace(from, cell, who.personalSpace(), 10);
        if (!room && !keepUp) f.toLeaderUntil = now + kKeepUp;
        const Point beside = insideMap(area, who.personalSpace(), {origin.x, origin.y});
        f.finally = room ? insideMap(area, who.personalSpace(), target) : beside;
        send(who, keepUp ? beside : f.finally, leader.position());
    }
    for (Sprite who : group)
        if (here(who)) who.rejoinSearchMap(cellAt(who.position()));
    leaderStill_ = 0;
}

void PartyFollow::send(Sprite who, Point target, Point nearLeader) {
    Follower& f = entry(who.id());
    f.target = target;
    f.nearLeader = nearLeader;
    f.area = who.area().self;
    if (isBusy(who.currentAction())) return;
    const int16_t load = who.load();
    if (load != Sprite::LoadFine && !f.saidLoad) {
        who.sayLoad(load);
        f.saidLoad = true;
    }
    if (load == Sprite::LoadTooHeavy) return;
    if (f.going && who.currentAction() == kNoAction) return;

    who.clearActions();
    if (!f.going) {
        f.going = true;
        f.route.begin();
        f.stuck = 0;
        f.heading = {};
        f.start = who.position();
        f.steps = 0;
    }
}

void PartyFollow::update(int leaderId, bool consoleFootsteps) {
    // Walking slowly, the leader does not reach the next pixel at every update.
    const int kStillWalking = keepPace ? 2 : 0;
    leaderStands_ = leaderStill_ > kStillWalking;
    if (leaderStands_) leaderSpeed_ = 0.0f;
    else ++leaderStill_;
    for (Follower& f : followers_) {
        if (!f.going) continue;
        if (leaderStands_) f.target = f.finally;
        const Sprite who = engine::findSprite(f.id);
        if (!who || !who.area() || !who.area().occupancy() || f.id == leaderId) {
            f.going = false;
        } else if (who.area().self != f.area) {
            stop(f, who, "went to another area");
        } else if (who.currentAction() != kNoAction || !who.canBeOrdered()) {
            stop(f, who, "has something else to do");
        } else {
            // At a normal or faster pace, a follower steps at every update.
            const int mask = who.turnMask();
            if (keepPace || mask <= 1 || ((engine::updateCount() ^ f.id) & mask) == 0)
                step(f, who, consoleFootsteps);
        }
    }
}

void PartyFollow::step(Follower& f, Sprite who, bool consoleFootsteps) {
    Point& position = who.position();
    if (same(position, f.target)) {
        if (keepPace && !leaderStands_) return;  // in place, and walking on in a moment
        if (same(f.target, f.finally)) stop(f, who, nullptr);
        else stand(who);  // goes there when the leader stands still
        return;
    }
    constexpr uint8_t kCreatures = 0x7E;
    const engine::Area area = who.area();
    const int space = who.personalSpace();
    const auto open = [&](int x, int y) { return isOpen(area, space, x, y); };
    const auto crowded = [&](int x, int y) {
        return (area.occupancy()[area.cellsWide() * y + x] & kCreatures) != 0;
    };
    const formation::Route::Map<decltype(open), decltype(crowded)> map{
        area.cellsWide(), area.cellsHigh(), engine::kCellWidth, engine::kCellHeight, open, crowded};

    const Point before = position;
    const stick::Offset nearLeader = offset(f.nearLeader);
    const bool searchTime = (engine::updateCount() + f.id) % kUpdatesPerSearch == 0;
    ++f.steps;
    const int moveScale = who.animation().moveScale();
    const formation::Pace pace =
        keepPace ? formation::Pace::keeping(who.turnMask(), leaderSpeed_) : formation::Pace{};
    stick::Offset to = offset(before);
    if (!f.route.walk(finder_, map, to, offset(f.target), stayTogether ? &nearLeader : nullptr,
                      searchTime, moveScale, pace)) {
        // Looks for a way again a little later. A short wait is not worth
        // standing still for.
        constexpr int kGiveUp = 30, kShort = 6;
        ++f.stuck;
        if (f.stuck > kGiveUp) stop(f, who, nullptr);
        else if (!keepPace || f.stuck > kShort) stand(who);
        return;
    }
    f.stuck = 0;
    const Point after{to.x, to.y}, fromCell = cellAt(before), toCell = cellAt(after);
    who.leaveSearchMap(fromCell);
    who.rememberPosition();
    position = after;
    who.rejoinSearchMap(toCell);
    who.addExactMovement(after.x - before.x, after.y - before.y);
    who.updateFog();
    who.dropPath();
    who.markChanged();

    // The map is seen at an angle, so up and down count for more.
    const float x = static_cast<float>(after.x - before.x);
    const float y = static_cast<float>(after.y - before.y) * 4.0f / 3.0f;
    // Small steps in whole pixels point all over the place, so they are evened out.
    const float fresh = keepPace && !f.heading.atRest() ? 0.2f : 1.0f;
    f.heading = {f.heading.x + (x - f.heading.x) * fresh, f.heading.y + (y - f.heading.y) * fresh};
    if (who.sequence() != engine::SeqWalk || engine::updateCount() % kUpdatesPerFacing == 1) {
        if (!f.heading.atRest()) who.setFacing(stick::facing(f.heading.x, f.heading.y));
    }
    if (who.sequence() != engine::SeqWalk) {
        who.setSequence(engine::SeqReady);
        who.setSequence(engine::SeqWalk);
    }
    if (f.route.legsMove(moveScale)) {
        who.animation().nextPicture();
        if (!consoleFootsteps) movement::footsteps(who, false);
    }
    if (consoleFootsteps) movement::footsteps(who, true);
    movement::carrySounds(who);
}

void PartyFollow::stand(Sprite who) {
    if (!who.hasPath() && who.sequence() == engine::SeqWalk) who.setSequence(engine::SeqIdle);
}

void PartyFollow::stop(Follower& f, Sprite who, const char* why) {
    if (why) {
        const Point p = who.position();
        logfile::write("Follow stop: character %d %s at %d,%d, moved %d,%d in %d steps", f.id, why,
                       p.x, p.y, p.x - f.start.x, p.y - f.start.y, f.steps);
    }
    stand(who);
    who.markChanged();
    f.going = false;
    f.saidLoad = false;
}

void PartyFollow::stopAll() {
    for (Follower& f : followers_) {
        if (!f.going) continue;
        const Sprite who = engine::findSprite(f.id);
        if (who) stop(f, who, "was stopped");
        f.going = false;
    }
}
