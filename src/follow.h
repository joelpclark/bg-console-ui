// The other selected party members walk behind the leader in formation.
// The behaviour is described in research/console-controls.md.
#pragma once

#include <vector>

#include "engine.h"
#include "formation.h"
#include "stick.h"

class PartyFollow {
public:
    // Members whose place is behind a wall come to the leader, when the way there
    // is long. On the console they walk all the way around. Our own addition.
    bool stayTogether = true;
    // Stay close behind the leader, and walk smoothly when slowed. On the console
    // they trail behind, and slowed they jerk. Our own addition.
    bool keepPace = true;

    // The leader moved by `moved`. Gives everyone else in the group a place to
    // walk to.
    void lead(engine::Sprite leader, stick::Vec2 push, stick::Offset moved);
    // While this exists, the leader does not push the others in the group aside.
    // They get out of the way by following.
    class LeftAlone {
    public:
        explicit LeftAlone(engine::Sprite leader);
        ~LeftAlone();
        LeftAlone(const LeftAlone&) = delete;
        LeftAlone& operator=(const LeftAlone&) = delete;

    private:
        std::vector<engine::Sprite> marked_;
    };
    // Once per game update: everyone walks on.
    void update(int leaderId, bool consoleFootsteps);
    void forgetAll() { followers_.clear(); }
    // Everyone stops where they are.
    void stopAll();
    // True while this character is being walked by us.
    bool isWalking(int id) const;

private:
    struct Follower {
        int id = -1;
        void* area = nullptr;       // where the target is
        engine::Point target{};
        engine::Point nearLeader{};  // where to go instead, see stayTogether
        int stuck = 0;              // updates without a way
        int toLeaderUntil = 0;      // update count, see lead()
        engine::Point finally{};    // where to go once the leader stands still
        bool going = false;
        bool saidLoad = false;      // complained about the load on this walk
        formation::Route route;
        stick::Vec2 heading{};      // recent direction, for facing
        engine::Point start{};      // for the log
        int steps = 0;
    };
    Follower& entry(int id);
    void send(engine::Sprite who, engine::Point target, engine::Point nearLeader);
    void step(Follower& f, engine::Sprite who, bool consoleFootsteps);
    static void stand(engine::Sprite who);
    // `why` goes in the log, unless they simply arrived.
    static void stop(Follower& f, engine::Sprite who, const char* why);

    int leaderStill_ = 0;       // updates since the leader moved
    bool leaderStands_ = true;
    float leaderSpeed_ = 0.0f;  // pixels per update, evened out
    std::vector<Follower> followers_;
    formation::PathFinder finder_;
};
