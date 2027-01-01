// Uses the game's menus with the controller, and opens the menus wheel.
// The behaviour is described in research/console-controls.md.
#pragma once

#include <map>
#include <string>
#include <utility>

#include "gamepad.h"
#include "menu_rules.h"
#include "stick.h"
#include "ui.h"

class MenuControl {
public:
    bool init() { return input_.init(); }
    // Once per game update, in every screen, after the game's own.
    void update(const Gamepad& pad, int deadZonePercent);
    // After the game has drawn its menus.
    void draw();

    // A menu uses the stick, so nobody should walk.
    bool inUse() const { return wheelOpen_ || menuInUse_; }
    // True once after the wheel was closed and the world is in front again.
    bool takeWheelClosed() { return std::exchange(wheelClosed_, false); }

    // The controller moves between the items of a menu.
    bool focusOn = true;
    // The right trigger opens the menus wheel.
    bool wheelOn = true;

private:
    void readInput(const Gamepad& pad, int deadZonePercent);

    void updateWheel(bool world);
    void openWheel();
    void leaveWorldMap();
    void closeWheel(int chosen);
    void nextPortrait(int step);
    void stopClock();
    void startClock();

    // What A would press: an item, and in a list one of its rows.
    struct Target {
        ui::Item item{};
        ui::Rect place{};  // on the screen
        explicit operator bool() const { return static_cast<bool>(item); }
    };
    void updateFocus();
    void press();
    void carry();
    void scroll();
    void move(float dirX, float dirY);
    bool moveInList(int direction);
    Target findFocused() const;
    Target firstTarget() const;
    void focus(Target target);
    static bool usable(ui::Menu menu, ui::Item item);
    template <class Visit>
    static void visitUsable(Visit visit);
    static ui::Rect rowPlace(ui::Item list, ui::Point corner, int y);

    ui::Input input_;
    stick::Vec2 left_, right_;
    menu_rules::Trigger leftTrigger_, rightTrigger_;
    menu_rules::Button a_, b_, back_, leftBumper_, rightBumper_;
    using Repeat = menu_rules::Repeat;
    Repeat stickSteps_[4]{Repeat{Repeat::Stick}, Repeat{Repeat::Stick}, Repeat{Repeat::Stick},
                          Repeat{Repeat::Stick}};
    Repeat dpadSteps_[4]{Repeat{Repeat::Dpad}, Repeat{Repeat::Dpad}, Repeat{Repeat::Dpad},
                         Repeat{Repeat::Dpad}};
    bool step_[4] = {};           // left, right, up, down, in this update

    bool wheelOpen_ = false;
    bool menuInUse_ = false;
    bool journalInUse_ = false;
    bool wheelClosed_ = false;
    bool clockStopped_ = false;   // by us
    bool worldMapOpen_ = false;   // from the wheel
    bool openedByHolding_ = false;  // the trigger has not been let go since
    uint64_t openedAt_ = 0;

    Target focused_;
    void* topMenu_ = nullptr;     // to notice that another menu came up
    std::map<std::string, ui::Point> remembered_;  // where the focus was in each menu
    bool waitForStick_ = false;   // it was already pushed when the menu opened
    bool showMarker_ = false;     // the controller was used last, not the mouse
    ui::Point mouse_{};
    int brightness_ = 0;          // of the marker, in percent
    bool pressing_ = false;
    bool goingBack_ = false;      // B went down in a menu
    bool pressedLong_ = false;
    bool pressAtRelease_ = false;
    uint64_t pressedAt_ = 0;
    ui::Point pressedPlace_{};
    ui::Point carriedTo_{-1, -1};
};
