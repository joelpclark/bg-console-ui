#include "menus.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "log.h"

namespace {

constexpr const char* kWheelMenu = "BGC_WHEEL";
constexpr uint64_t kTapTime = 150;   // a shorter pull of the trigger leaves the wheel open
constexpr uint64_t kLongPress = 300;
constexpr int kWorldMap = 4;
constexpr int kOptions = 9;          // after the eight slices
constexpr uint32_t kGold = 0x21DAFF;
constexpr float kDirections[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};

// These stay on the screen next to the menu that is in use.
bool besideMenu(const char* name) {
    return std::strncmp(name, "LEFT_SIDEBAR", 12) == 0 || std::strncmp(name, "RIGHT_SIDEBAR", 13) == 0;
}

// The topmost menu, apart from the ones at the sides.
ui::Menu mainMenu() {
    for (int i = ui::menuCount() - 1; i >= 0; --i) {
        const ui::Menu menu = ui::menuAt(i);
        if (menu && !besideMenu(menu.name()) && menu.enabled()) return menu;
    }
    return {nullptr};
}

void runScript(const char* call) {
    if (!ui::run(call)) logfile::write("A script failed: %s", call);
}

}  // namespace

void MenuControl::update(const Gamepad& pad, int deadZonePercent) {
    readInput(pad, deadZonePercent);
    const engine::Game game = engine::game();
    const bool world = engine::worldScreenActive();
    leaveWorldMap();
    // In the world, the controller walks and fights, unless a menu is in the way.
    journalInUse_ = world && !ui::modalMenuOpen() && ui::menuOpen("JOURNAL");
    menuInUse_ = !world || ui::modalMenuOpen() || journalInUse_;
    if (wheelOn) updateWheel(world && game && game.visibleArea());
    if (focusOn && !wheelOpen_ && menuInUse_) {
        updateFocus();
    } else {
        focused_ = {};
        topMenu_ = nullptr;
        pressing_ = false;
        goingBack_ = false;
    }
}

void MenuControl::readInput(const Gamepad& pad, int deadZonePercent) {
    left_ = stick::read(pad.leftX(), pad.leftY(), deadZonePercent);
    right_ = stick::read(pad.rightX(), pad.rightY(), deadZonePercent);
    leftTrigger_.update(pad.leftTrigger());
    rightTrigger_.update(pad.rightTrigger());
    a_.update(pad.held(Gamepad::A));
    b_.update(pad.held(Gamepad::B));
    back_.update(pad.held(Gamepad::Back));
    leftBumper_.update(pad.held(Gamepad::LeftBumper));
    rightBumper_.update(pad.held(Gamepad::RightBumper));
    constexpr Gamepad::Button kDpad[4] = {Gamepad::Left, Gamepad::Right, Gamepad::Up, Gamepad::Down};
    for (int i = 0; i < 4; ++i) {
        const float push = left_.x * kDirections[i][0] + left_.y * kDirections[i][1];
        const bool stick = stickSteps_[i].update(std::max(push, 0.0f));
        const bool dpad = dpadSteps_[i].update(pad.held(kDpad[i]) ? 1.0f : 0.0f);
        step_[i] = (stick && !waitForStick_) || dpad;
    }
    if (std::abs(left_.x) <= 0.1f && std::abs(left_.y) <= 0.1f) waitForStick_ = false;
}

// --- The wheel

void MenuControl::updateWheel(bool world) {
    const bool open = ui::menuOpen(kWheelMenu);
    if (wheelOpen_ && !open) {  // closed with the mouse or by the game
        wheelOpen_ = false;
        startClock();
    }
    wheelOpen_ = open;
    if (!open) {
        if (world && rightTrigger_.pressed() && engine::game().normalInput() && !menuInUse_)
            openWheel();
        return;
    }
    if (!world || !engine::game().normalInput()) return closeWheel(0);
    stopClock();

    const int slice = menu_rules::slice(left_.x, left_.y);
    ui::setNumber("bgcWheelStick", slice);
    ui::setNumber("bgcWheelPressed", a_.down() ? 1 : 0);
    if (rightTrigger_.released() && std::exchange(openedByHolding_, false)) {
        if (slice != 0 && GetTickCount64() - openedAt_ >= kTapTime) closeWheel(slice);
    } else if (a_.released() && slice != 0) {
        closeWheel(slice);
    } else if (back_.pressed()) {
        closeWheel(kOptions);
    } else if (b_.pressed() || rightTrigger_.pressed()) {
        closeWheel(0);
    } else if (leftBumper_.pressed()) {
        nextPortrait(-1);
    } else if (rightBumper_.pressed()) {
        nextPortrait(1);
    }
}

void MenuControl::openWheel() {
    ui::setNumber("bgcWheelStick", 0);
    ui::setNumber("bgcWheelPressed", 0);
    runScript("BGCWheel.open()");
    wheelOpen_ = ui::menuOpen(kWheelMenu);
    if (!wheelOpen_) return;
    openedAt_ = GetTickCount64();
    openedByHolding_ = true;
    stopClock();
}

// `chosen` is a slice, kOptions, or 0 for none.
void MenuControl::closeWheel(int chosen) {
    wheelOpen_ = false;
    char script[64];
    std::snprintf(script, sizeof(script), "BGCWheel.close(%d)", chosen);
    runScript(script);
    // A slice that is not available leaves the wheel open.
    wheelOpen_ = ui::menuOpen(kWheelMenu);
    if (wheelOpen_) return;
    startClock();
    if (chosen == 0) return;
    worldMapOpen_ = chosen == kWorldMap;
    showMarker_ = true;
    std::snprintf(script, sizeof(script), "BGCWheel.use(%d)", chosen);
    runScript(script);
}

// The PC game goes from the world map to the area map. After the wheel, the way
// back is the way it came: to the game.
void MenuControl::leaveWorldMap() {
    if (!worldMapOpen_ || ui::isInFront(ui::kWorldMapTable)) return;
    worldMapOpen_ = false;
    if (ui::isInFront(ui::kAreaMapTable)) runScript("e:SelectEngine(worldScreen)");
}

void MenuControl::nextPortrait(int step) {
    const engine::Game game = engine::game();
    char script[64];
    std::snprintf(script, sizeof(script), "BGCWheel.nextPortrait(%d, %d)",
                  game.portraitOf(game.leaderId()), step);
    runScript(script);
}

// The console pauses the world behind the wheel, except with other players.
void MenuControl::stopClock() {
    const engine::Game game = engine::game();
    if (engine::multiplayer() || !game.clockRunning()) return;
    game.stopClock();
    clockStopped_ = true;
}

// Another screen starts the clock itself when it goes back to the world.
void MenuControl::startClock() {
    const bool ours = std::exchange(clockStopped_, false);
    if (!engine::worldScreenActive()) return;
    wheelClosed_ = true;
    const engine::Game game = engine::game();
    if (ours && !engine::worldScreenPaused() && !game.clockRunning()) game.startClock();
}

// --- Moving between the items of a menu

bool MenuControl::usable(ui::Menu menu, ui::Item item) {
    const int type = item.type();
    const bool right = type == ui::Slot || (type == ui::List && !item.sideways()) ||
                       ((type == ui::Text || type == ui::Button) && item.hasAction());
    if (!right) return false;
    const ui::Rect& area = item.area();
    if (area.w <= 0 || area.h <= 0) return false;
    // Something as large as the whole menu or screen is its background.
    const auto covers = [&](ui::Point all) {
        return area.w * 10 >= all.x * 9 && area.h * 10 >= all.y * 9;
    };
    if (covers(ui::screenSize()) || (covers(menu.size()) && menu.first().next())) return false;
    return item.enabled() && item.clickable();
}

// Calls `visit(menu, item, corner of the menu)` from the top menu down to the
// first one that blocks the rest, until it returns true.
template <class Visit>
void MenuControl::visitUsable(Visit visit) {
    for (int i = ui::menuCount() - 1; i >= 0; --i) {
        const ui::Menu menu = ui::menuAt(i);
        if (!menu || !menu.enabled()) continue;
        const ui::Point corner = menu.corner();
        for (ui::Item item = menu.first(); item; item = item.next())
            if (usable(menu, item) && visit(menu, item, corner)) return;
        if (menu.modal()) return;
    }
}

// The row of a list at height `y` on the screen, as far as it can be seen.
ui::Rect MenuControl::rowPlace(ui::Item list, ui::Point corner, int y) {
    const ui::Rect& area = list.area();
    const int x = corner.x + area.x + area.w / 2;
    const int top = corner.y + area.y, bottom = top + area.h;
    if (y < top || y >= bottom) return {};
    const int row = list.rowAt({x, y}, corner);
    if (row < 1) return {};
    const auto inRow = [&](int place) { return list.rowAt({x, place}, corner) == row; };
    // Halves the distance to each end of the row until it is found.
    int above = top - 1, first = y;
    while (first - above > 1) {
        const int middle = (above + first) / 2;
        (inRow(middle) ? first : above) = middle;
    }
    int last = y, below = bottom;
    while (below - last > 1) {
        const int middle = (last + below) / 2;
        (inRow(middle) ? last : below) = middle;
    }
    return {corner.x + area.x, first, area.w, last - first + 1};
}

// Items can change or go away at any time, so this looks for the focused one
// again instead of trusting it.
MenuControl::Target MenuControl::findFocused() const {
    Target found;
    if (!focused_) return found;
    visitUsable([&](ui::Menu, ui::Item item, ui::Point corner) {
        if (item != focused_.item) return false;
        const ui::Rect& area = item.area();
        found.item = item;
        found.place = {corner.x + area.x, corner.y + area.y, area.w, area.h};
        if (item.type() == ui::List) {
            found.place = rowPlace(item, corner, focused_.place.middle().y);
            if (found.place.h == 0) found.place = rowPlace(item, corner, corner.y + area.y);
            if (found.place.h == 0) found = {};
        }
        return true;
    });
    return found;
}

// Where the focus was last time, or the first item of the menu.
MenuControl::Target MenuControl::firstTarget() const {
    const ui::Menu main = mainMenu();
    const auto known = main ? remembered_.find(main.name()) : remembered_.end();
    Target first, last, other;
    visitUsable([&](ui::Menu menu, ui::Item item, ui::Point corner) {
        const ui::Rect& area = item.area();
        Target target{item, {corner.x + area.x, corner.y + area.y, area.w, area.h}};
        if (item.type() == ui::List) {
            target.place = rowPlace(item, corner, corner.y + area.y);
            if (target.place.h == 0) return false;
        }
        if (menu.self != main.self) {
            if (!other) other = target;
            return false;
        }
        if (!first) first = target;
        if (known == remembered_.end()) return true;
        ui::Point middle{corner.x + area.x + area.w / 2, corner.y + area.y + area.h / 2};
        if (middle.x != known->second.x || middle.y != known->second.y) return false;
        last = target;
        return true;
    });
    return last ? last : first ? first : other;
}

void MenuControl::focus(Target target) {
    focused_ = target;
    brightness_ = 0;
    if (!target) return;
    const ui::Menu main = mainMenu();
    if (!main) return;
    for (int i = ui::menuCount() - 1; i >= 0; --i) {
        const ui::Menu menu = ui::menuAt(i);
        if (!menu || menu.self != main.self) continue;
        const ui::Point corner = menu.corner();
        for (ui::Item item = menu.first(); item; item = item.next()) {
            if (item != target.item) continue;
            const ui::Rect& area = item.area();
            remembered_[menu.name()] = {corner.x + area.x + area.w / 2,
                                        corner.y + area.y + area.h / 2};
        }
    }
}

// Goes one row up or down. Returns false at the end of the list.
bool MenuControl::moveInList(int direction) {
    bool moved = false;
    visitUsable([&](ui::Menu, ui::Item item, ui::Point corner) {
        if (item != focused_.item) return false;
        const int top = corner.y + item.area().y, bottom = top + item.area().h;
        const auto beside = [&] {
            const ui::Rect& now = focused_.place;
            return rowPlace(item, corner, direction < 0 ? now.y - 1 : now.y + now.h);
        };
        ui::Rect next = beside();
        // A row at the edge may only be partly visible, or not at all.
        const bool atEdge = next.h == 0 || next.y == top || next.y + next.h == bottom;
        const int height = item.rowHeight() > 0 ? item.rowHeight() : focused_.place.h;
        if (atEdge && item.scrolls()) {
            const int before = item.scrollOffset();
            if (item.scrollBy(-direction * height)) {
                focused_.place.y += item.scrollOffset() - before;
                next = beside();
            }
        }
        if (next.h > 0) {
            focused_.place = next;
            brightness_ = 0;
            moved = true;
        }
        return true;
    });
    return moved;
}

void MenuControl::move(float dirX, float dirY) {
    if (focused_.item.type() == ui::List && dirY != 0 && moveInList(dirY < 0 ? -1 : 1)) {
        ui::playMove();
        return;
    }
    const ui::Point from = focused_.place.middle();
    Target best;
    float bestScore = 0.0f;
    visitUsable([&](ui::Menu, ui::Item item, ui::Point corner) {
        if (item == focused_.item) return false;
        const ui::Rect& area = item.area();
        Target target{item, {corner.x + area.x, corner.y + area.y, area.w, area.h}};
        const ui::Point to = target.place.middle();
        const float score = menu_rules::attraction(static_cast<float>(to.x - from.x),
                                                   static_cast<float>(to.y - from.y), dirX, dirY);
        if (score <= bestScore) return false;
        if (item.type() == ui::List) {
            // From below, the last row comes first.
            const bool fromBelow = dirY < 0;
            if (item.scrolls()) item.scrollBy(fromBelow ? -item.contentHeight() : item.contentHeight());
            const ui::Rect list = target.place;
            target.place = rowPlace(item, corner, list.y);
            for (ui::Rect row = target.place; fromBelow && row.h > 0;
                 row = rowPlace(item, corner, row.y + row.h))
                target.place = row;
            if (target.place.h == 0) return false;
        }
        best = target;
        bestScore = score;
        return false;
    });
    if (!best) return;
    focus(best);
    ui::playMove();
}

void MenuControl::updateFocus() {
    const ui::Menu main = mainMenu();
    if (main.self != topMenu_) {
        topMenu_ = main.self;
        pressing_ = false;
        waitForStick_ = std::abs(left_.x) > 0.1f || std::abs(left_.y) > 0.1f;
        std::fill(std::begin(step_), std::end(step_), false);
        focus(firstTarget());
    }

    const ui::Point mouse = input_.realMouse();
    if (mouse.x != mouse_.x || mouse.y != mouse_.y) showMarker_ = false;
    mouse_ = mouse;

    if (focused_) {
        const Target found = findFocused();
        if (found) focused_ = found;
        else focus(firstTarget());
    } else if (std::find(std::begin(step_), std::end(step_), true) != std::end(step_) ||
               a_.pressed()) {
        focus(firstTarget());
    }

    for (int i = 0; i < 4 && focused_ && !pressing_; ++i) {
        if (!step_[i]) continue;
        showMarker_ = true;
        move(kDirections[i][0], kDirections[i][1]);
    }
    press();
    carry();
    scroll();
    if (b_.pressed()) goingBack_ = true;
    if (b_.released() && std::exchange(goingBack_, false)) {
        showMarker_ = true;
        // The journal lies over the world, where Escape would open the options.
        if (journalInUse_) runScript("e:GetActiveEngine():OnLeftPanelButtonClick(2)");
        else input_.escape();
    }
}

// A is the left mouse button, held for longer it is the right one. Clicking in
// the middle of the item makes every kind of item do what it always does.
void MenuControl::press() {
    if (a_.pressed() && focused_) {
        if (!showMarker_) {  // the mouse was used last, so show what would be pressed
            showMarker_ = true;
            brightness_ = 0;
            return;
        }
        pressing_ = true;
        pressedLong_ = false;
        pressedAt_ = GetTickCount64();
        pressedPlace_ = focused_.place.middle();
        // A slot gives its item away as soon as the mouse button goes down,
        // which is too early to know if this is a long press.
        pressAtRelease_ = focused_.item.type() == ui::Slot;
        if (!pressAtRelease_) input_.mouse(pressedPlace_, ui::Input::Left, true);
    }
    if (!pressing_) return;
    if (a_.released()) {
        pressing_ = false;
        if (pressedLong_) return;
        if (pressAtRelease_) input_.mouse(pressedPlace_, ui::Input::Left, true);
        input_.mouse(pressedPlace_, ui::Input::Left, false);
    } else if (!pressedLong_ && focused_ && focused_.item.hasOtherAction() && !ui::carryingItem() &&
               GetTickCount64() - pressedAt_ > kLongPress) {
        pressedLong_ = true;
        if (!pressAtRelease_) ui::forgetPress();
        input_.mouse(pressedPlace_, ui::Input::Right, true);
        input_.mouse(pressedPlace_, ui::Input::Right, false);
    }
}

// An item that was picked up goes along with the focus.
void MenuControl::carry() {
    if (!focused_ || !showMarker_ || !ui::carryingItem()) {
        carriedTo_ = {-1, -1};
        return;
    }
    const ui::Point place = focused_.place.middle();
    if (place.x == carriedTo_.x && place.y == carriedTo_.y) return;
    carriedTo_ = place;
    input_.mouseMoved(place);
}

// The right stick scrolls the focused list, or else the largest text.
void MenuControl::scroll() {
    if (right_.y == 0.0f) return;
    constexpr float kPixelsPerUpdate = 0.15f * 1000.0f / 30.0f;
    const int pixels = static_cast<int>(std::lround(-right_.y * kPixelsPerUpdate));
    if (focused_ && focused_.item.scrolls()) {
        focused_.item.scrollBy(pixels);
        return;
    }
    ui::Item best{};
    int size = 0;
    for (int i = ui::menuCount() - 1; i >= 0; --i) {
        const ui::Menu menu = ui::menuAt(i);
        if (!menu || !menu.enabled()) continue;
        for (ui::Item item = menu.first(); item; item = item.next()) {
            if (item.type() != ui::Text && item.type() != ui::List) continue;
            const int here = item.area().w * item.area().h;
            if (here > size && item.scrolls() && item.enabled()) best = item, size = here;
        }
        if (menu.modal()) break;
    }
    if (best) best.scrollBy(pixels);
}

void MenuControl::draw() {
    if (!focused_ || !showMarker_ || wheelOpen_) return;
    const Target now = findFocused();
    if (!now) return;
    brightness_ = std::min(100, brightness_ + 15);
    const float scale = ui::screenSize().y / 1080.0f;
    const uint32_t alpha = 204 * brightness_ / 100;
    ui::drawFrame(now.place, std::max(1, static_cast<int>(std::lround(2 * scale))),
                  static_cast<int>(std::lround(7 * scale)), alpha << 24 | kGold);
}
