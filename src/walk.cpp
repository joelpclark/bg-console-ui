#include "walk.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "log.h"
#include "movement.h"

using engine::Point;
using engine::Sprite;
using movement::cellAt;

namespace {

int costAt(engine::Area area, Point cell) {
    const uint8_t occupancy = area.occupancy()[area.cellsWide() * cell.y + cell.x];
    return stick::cellCost(area.terrainAt(cell.x, cell.y), occupancy);
}

bool onMap(engine::Area area, Point p) {
    const Point cell = cellAt(p);
    return cell.x > 0 && cell.y > 0 && cell.x < area.cellsWide() && cell.y < area.cellsHigh();
}

// A cell may be entered when it is no harder to cross than the current one.
bool canStand(engine::Area area, Point from, Point to) {
    return onMap(area, to) && costAt(area, cellAt(to)) <= costAt(area, cellAt(from));
}

// Moves to (x, y) and returns 0. If that is not allowed, stays and returns how
// far to slide along the wall. The edge of the map stops without sliding.
int step(Sprite who, int x, int y) {
    const engine::Area area = who.area();
    Point& position = who.position();
    if (!onMap(area, {x, y})) return 0;
    if (!canStand(area, position, {x, y})) {
        return stick::slideDistance(x - position.x, y - position.y);
    }
    position = {x, y};
    return 0;
}

void move(Sprite who, stick::Vec2 speed, int dx, int dy, stick::WallWalk* smoothWalls) {
    Point& position = who.position();
    const Point before = position;
    const Point target{before.x + dx, before.y + dy};
    const Point fromCell = cellAt(before), toCell = cellAt(target);

    who.leaveSearchMap(fromCell);
    who.rememberPosition();
    if (fromCell.x != toCell.x || fromCell.y != toCell.y) who.nudgeOthersAside(fromCell, toCell);
    const bool blocked = stick::moveWithSliding(
        speed.x, speed.y, target.x, target.y, [&](int x, int y) { return step(who, x, y); },
        [&] { return position.x; }, [&] { return position.y; });
    if (smoothWalls) {
        const auto [x, y] = smoothWalls->step(
            {before.x, before.y}, {position.x - before.x, position.y - before.y}, blocked,
            std::hypot(static_cast<float>(dx), static_cast<float>(dy)), speed.x, speed.y,
            engine::kCellWidth, engine::kCellHeight, [&](stick::Offset spot) {
                return canStand(who.area(), before, {spot.x, spot.y});
            });
        position = {before.x + x, before.y + y};
    }
    if (!speed.atRest()) who.setFacing(stick::facing(speed.x, speed.y));
    who.rejoinSearchMap(cellAt(position));
    who.addExactMovement(position.x - before.x, position.y - before.y);
    who.updateFog();
    who.dropPath();
}

void followWithCamera(Sprite who) {
    const engine::Area area = who.area();
    if (area.self != engine::game().visibleArea().self) return;
    const Point view = area.viewPosition(), half = area.viewHalfSize(), leader = who.position();
    if (std::abs(leader.x - half.x - view.x) <= stick::kFollowArrived &&
        std::abs(leader.y - half.y - view.y) <= stick::kFollowArrived) {
        return;
    }
    area.setViewPosition({stick::followAxis(view.x + half.x, leader.x) - half.x,
                          stick::followAxis(view.y + half.y, leader.y) - half.y});
}

}  // namespace

void StickWalk::update(int16_t rawX, int16_t rawY, int deadZonePercent) {
    const engine::Game game = engine::game();
    if (!game || !game.visibleArea()) {
        walkerId_ = -1;  // no game loaded, so there is nobody left to stop
        follow_.forgetAll();
        return;
    }
    const bool held = hold_ > 0;
    if (held && !engine::worldScreenPaused()) --hold_;

    if (!engine::worldScreenActive() || !game.normalInput()) {
        standStill();
        follow_.stopAll();
        return;
    }
    const stick::Vec2 push = stick::read(rawX, rawY, deadZonePercent);
    const Sprite leader = engine::findSprite(game.leaderId());

    const bool canWalk = !push.atRest() && !held && !engine::worldScreenPaused() &&
                         game.clockRunning() && !game.loadingArea() &&
                         !game.visibleArea().inCombat() && leader && leader.area() &&
                         leader.area().occupancy() && leader.canBeOrdered();

    if (walkerId_ != -1 && (!canWalk || leader.id() != walkerId_)) release();
    if (canWalk) {
        smoothed_ = stick::smooth(push, smoothed_);
        const Point before = leader.position();
        if (partyFollows && game.formation() != 0) {
            const PartyFollow::LeftAlone others(leader);
            walk(leader);
        } else {
            walk(leader);
        }
        const Point after = leader.position();
        if (partyFollows && (before.x != after.x || before.y != after.y))
            follow_.lead(leader, smoothed_, {after.x - before.x, after.y - before.y});
    }
    // They walk on to their places after the stick is let go.
    if (game.visibleArea().inCombat()) {
        follow_.stopAll();
    } else if (!engine::worldScreenPaused() && game.clockRunning() && !game.loadingArea()) {
        follow_.update(walkerId_, consoleFootsteps);
    }
}

// The PC game puts a character back into the standing pose when they are walking
// without a path, and stick walking has none. So the walker gets a real path of
// one cell, the one they stand on, for just as long as the game checks.
void StickWalk::think(Sprite who, void(__fastcall* gameThink)(void*)) {
    if (!isWalking(who) || who.sequence() != engine::SeqWalk || who.hasPath() || !who.area()) {
        gameThink(who.self);
        return;
    }
    if (!placeholder_) placeholder_ = engine::newPath(1);
    if (!placeholder_) return gameThink(who.self);

    const int16_t length = who.pathLength(), next = who.pathNext();
    *placeholder_ = engine::pathCell(cellAt(who.position()));
    who.path() = placeholder_;
    who.pathLength() = 1;
    who.pathNext() = 0;  // a path the game makes itself starts at 1
    gameThink(who.self);

    if (who.path() == placeholder_ && who.pathNext() == 0) {
        who.path() = nullptr;
        who.pathLength() = length;
        who.pathNext() = next;
    } else {
        placeholder_ = nullptr;  // the game replaced it, and freed ours
    }
}

void StickWalk::turn(Sprite who, void(__fastcall* gameTurn)(void*)) {
    if (!isWalking(who) || who.sequence() != engine::SeqWalk || who.hasPath()) {
        gameTurn(who.self);
        return;
    }
    if (who.id() != walkerId_) {  // a follower's legs move with their steps
        engine::HeldAnimation held(who.animation());
        gameTurn(who.self);
        held.release(who.animation());
        return;
    }
    ++turns_;
    if (who.walksBackwards() || stick::legsMove(covered_, speed_)) {
        ++legMoves_;
        gameTurn(who.self);
        // In step with the legs, like walking to a clicked spot.
        if (!consoleFootsteps) movement::footsteps(who, false);
        return;
    }
    engine::HeldAnimation held(who.animation());
    gameTurn(who.self);
    held.release(who.animation());
}

// A dialogue, cutscene or targeting took over while walking. Only the walking
// animation stops. The character's actions now belong to the script.
void StickWalk::standStill() {
    const Sprite walker = engine::findSprite(walkerId_);
    if (walker && !walker.hasPath() && walker.sequence() == engine::SeqWalk) {
        walker.setSequence(engine::SeqReady);
    }
    walkerId_ = -1;
    interrupted_ = false;
}

void StickWalk::walk(Sprite leader) {
    if (leader.currentAction() == engine::kActionSpell) {
        interrupted_ = true;  // let the spell finish
        return;
    }
    if (walkerId_ == -1 || interrupted_) {
        leader.clearActions();
        walkerId_ = leader.id();
        interrupted_ = false;
        if (walkerId_ != lastWalkerId_) carried_ = {};
        lastWalkerId_ = walkerId_;
        start_ = leader.position();
        restarts_ = turns_ = legMoves_ = 0;
        wallWalk_.reset();
        logfile::write("Walk start: character %d at %d,%d, move scale %d", walkerId_, start_.x,
                       start_.y, leader.animation().moveScale());
    }
    leader.markChanged();

    constexpr uint32_t kHasted = 0x8000, kSlowed = 0x10000;
    const uint32_t state = leader.state();
    const stick::Pace pace = (state & kSlowed)   ? stick::Pace::Slowed
                             : (state & kHasted) ? stick::Pace::Hasted
                                                 : stick::Pace::Normal;
    const float factor = stick::paceFactor(leader.animation().moveScale(), pace);
    const stick::Vec2 speed{stick::axisSpeed(smoothed_.x, factor),
                            stick::axisSpeed(smoothed_.y, factor)};
    const int dx = stick::takeWholePixels(carried_.x, speed.x);
    const int dy = stick::takeWholePixels(carried_.y, speed.y);
    speed_ = speed.length();
    move(leader, speed, dx, dy, smoothWalls ? &wallWalk_ : nullptr);
    if (consoleFootsteps) movement::footsteps(leader, true);
    movement::carrySounds(leader);

    if (leader.sequence() != engine::SeqWalk) {
        leader.setSequence(engine::SeqReady);
        leader.setSequence(engine::SeqWalk);
        ++restarts_;
    }
    followWithCamera(leader);
}

void StickWalk::release() {
    const Sprite walker = engine::findSprite(walkerId_);
    if (walker && walker.area() && walker.currentAction() != engine::kActionSpell) {
        const Point p = walker.position();
        logfile::write("Walk stop: character %d at %d,%d, moved %d,%d, animation set %d time(s), "
                       "legs moved in %d of %d turns",
                       walkerId_, p.x, p.y, p.x - start_.x, p.y - start_.y, restarts_, legMoves_,
                       turns_);
        walker.clearActions();
        walker.markChanged();
    }
    walkerId_ = -1;
    interrupted_ = false;
}
