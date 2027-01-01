// Walks the leader of the selected group with the left stick.
// The behaviour is described in research/console-controls.md.
#pragma once

#include <cstdint>

#include "engine.h"
#include "follow.h"
#include "stick.h"

class StickWalk {
public:
    // The world screen came to the front.
    void worldActivated() { hold_ = kHoldUpdates; }
    // Once per game update, after the game's own.
    void update(int16_t rawX, int16_t rawY, int deadZonePercent);
    // Runs the game's own thinking for a character.
    void think(engine::Sprite who, void(__fastcall* gameThink)(void*));

    // Runs a character's turn, with the legs at the pace of the stick.
    void turn(engine::Sprite who, void(__fastcall* gameTurn)(void*));

    // Finds a way along walls where the console would stop.
    bool smoothWalls = true;

    // The rest of the selected group walks along in formation.
    bool partyFollows = true;

    void setStayTogether(bool on) { follow_.stayTogether = on; }
    void setKeepPace(bool on) { follow_.keepPace = on; }

    // The console counts footsteps twice as fast and leaves some out, which
    // sounds like a gallop. Off: one for every few pictures of the walking legs.
    bool consoleFootsteps = false;

private:
    void walk(engine::Sprite leader);
    void release();
    void standStill();
    // True for the leader and for everyone who follows.
    bool isWalking(engine::Sprite who) const {
        return who.id() == walkerId_ || follow_.isWalking(who.id());
    }

    static constexpr int kHoldUpdates = 15;
    int hold_ = 0;
    int walkerId_ = -1;         // who the stick is walking, or -1
    int lastWalkerId_ = -1;
    bool interrupted_ = false;  // a spell took over since the last step
    stick::Vec2 smoothed_;      // kept while the stick is at rest, as on the console
    stick::WallWalk wallWalk_;
    PartyFollow follow_;
    stick::Vec2 carried_;       // parts of a pixel not moved yet
    engine::Point start_{};
    float speed_ = 0.0f;        // pixels per update, from the last step
    float covered_ = 0.0f;      // ground covered since the legs last moved
    int turns_ = 0;             // for the log
    int legMoves_ = 0;
    int restarts_ = 0;          // times the walking animation had to be set, for the log
    int* placeholder_ = nullptr;
};
