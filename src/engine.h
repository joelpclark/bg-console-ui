// Access to the running game: Baldur's Gate EE and Baldur's Gate II EE 2.7.3.0, 64-bit.
// Everything that depends on the game's version is in this file and in ui.h.
#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace engine {

constexpr DWORD kBuildTimestamp = 0x6A18D6DC;
constexpr DWORD kImageSize = 0x3524000;

inline uint8_t* g_base = nullptr;

template <class T>
T& at(void* object, size_t offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset);
}
template <class T>
T* ptrAt(void* object, size_t offset) {
    return reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset);
}
template <class R, class... A>
R call(size_t rva, A... args) {
    return reinterpret_cast<R(__fastcall*)(A...)>(g_base + rva)(args...);
}
template <class R, class... A>
R callVirtual(void* object, size_t slotOffset, A... args) {
    auto table = *static_cast<uint8_t**>(object);
    return at<R(__fastcall*)(void*, A...)>(table, slotOffset)(object, args...);
}

struct Point {
    int32_t x, y;
};

// Map cell sizes in pixels.
constexpr int kCellWidth = 16, kCellHeight = 12, kFogTile = 32;

// Two entries in the world screen's table of functions: one runs when the
// screen comes to the front, the other once per game update while it is there
// (see ui.h for the other screens).
constexpr size_t kWorldTable = 0x5A7B78;
constexpr size_t kWorldActivatedSlot = kWorldTable + 4 * 8;
constexpr size_t kWorldActivated = 0x2F01C0;
constexpr size_t kWorldUpdateSlot = kWorldTable + 52 * 8;
constexpr size_t kWorldUpdate = 0x2FCBB0;

// A character's own once-per-update thinking, in the table of character functions.
constexpr size_t kCharacterThinkSlot = 0x598B68 + 0x110;
constexpr size_t kCharacterThink = 0x3A9EC0;

// A character's turn, in the same table. Normally every second update.
constexpr size_t kCharacterTurnSlot = 0x598B68 + 0x18;
constexpr size_t kCharacterTurn = 0x3447F0;

enum Sequence : int16_t { SeqIdle = 6, SeqReady = 7, SeqWalk = 10 };
constexpr int16_t kActionSpell = 31;

inline void* chitin() { return at<void*>(g_base, 0x667548); }
// Goes up by one at every update of the game, 30 times a second.
inline int updateCount() { return at<int>(chitin(), 0xFA0); }

struct Animation {
    void* self;
    int moveScale() const { return callVirtual<uint8_t>(self, 0x88); }
    uint8_t personalSpace() const { return callVirtual<uint8_t>(self, 0xC0); }
    const char* footstep(char* buffer, int16_t terrain) const {
        return callVirtual<const char*>(self, 0xE0, buffer, terrain);
    }
    unsigned footstepInterval() const { return callVirtual<unsigned>(self, 0xE8); }
    void nextPicture() const { callVirtual<void>(self, 0x120); }
};

// While this exists, the animation stays on its current picture. The object gets
// a copy of its own function table in which "next picture" does nothing.
class HeldAnimation {
public:
    explicit HeldAnimation(Animation animation)
        : object_(static_cast<void***>(animation.self)), table_(*object_) {
        std::memcpy(copy_, table_ - 1, sizeof(copy_));  // the entry before it holds type details
        copy_[1 + kNextPicture] = reinterpret_cast<void*>(&nothing);
        *object_ = copy_ + 1;
    }
    // `now` is the character's animation at the end. If the game swapped it for
    // another one, the old object is gone and must not be touched.
    void release(Animation now) {
        if (now.self == object_ && *object_ == copy_ + 1) *object_ = table_;
    }
    HeldAnimation(const HeldAnimation&) = delete;
    HeldAnimation& operator=(const HeldAnimation&) = delete;

private:
    static void __fastcall nothing(void*) {}
    static constexpr int kNextPicture = 0x120 / 8;
    void*** object_;
    void** table_;
    void* copy_[1 + 64];
};

struct Area {
    void* self;
    explicit operator bool() const { return self != nullptr; }
    void* searchMap() const { return ptrAt<void>(self, 0xA60); }
    void* fogMap() const { return ptrAt<void>(self, 0xBB0); }
    void* view() const { return ptrAt<void>(self, 0x5C8); }
    bool inCombat() const { return at<int>(self, 0xFA4) > 0; }

    int terrainAt(int cellX, int cellY) const {
        const int bits = call<int16_t>(0x411620, searchMap());
        const int value = call<uint8_t>(0x411BC0, searchMap(), cellX, cellY);
        return bits == 8 ? value >> 4 : value;
    }
    int cellsWide() const { return at<int>(searchMap(), 0x138); }
    int cellsHigh() const { return at<int>(searchMap(), 0x13C); }
    const uint8_t* occupancy() const { return at<const uint8_t*>(searchMap(), 0x120); }

    Point viewPosition() const { return at<Point>(view(), 0x60); }
    Point viewHalfSize() const {
        const RECT& r = at<RECT>(view(), 0x78);
        return {(r.right - r.left) / 2, (r.bottom - r.top) / 2};
    }
    // Is there a place to stand at `cell`, or on the way from it to `from`? Changes
    // `cell` to the first one found. Looks at `reach` cells at most.
    bool findStandingPlace(Point from, Point& cell, uint8_t personalSpace, int16_t reach) const {
        return call<int64_t>(0x179DF0, self, from, &cell, personalSpace, reach) != 0;
    }
    void setViewPosition(Point p) const {
        call<int64_t>(0x2A3D00, view(), p.x, p.y, uint8_t{1});
    }
};

struct Game {
    void* self;
    explicit operator bool() const { return self != nullptr; }
    bool clockRunning() const { return at<uint8_t>(self, 0x3FA4) != 0; }
    bool loadingArea() const { return at<uint8_t>(self, 0x3FAD) != 0; }
    void stopClock() const { call<void>(0x251D40, ptrAt<void>(self, 0x3FA0)); }
    void startClock() const { call<void>(0x251CE0, ptrAt<void>(self, 0x3FA0)); }
    // -1 is normal play. Dialogue, cutscenes and targeting use other values.
    bool normalInput() const { return at<int>(self, 0x7978) == -1; }
    Area visibleArea() const {
        return {at<void*>(self, 0x6598 + at<uint8_t>(self, 0x6590) * 8)};
    }
    // First character of the selected group, or -1.
    int leaderId() const {
        void* first = at<void*>(group(), 0x10);
        if (at<int>(group(), 0x20) <= 0 || first == nullptr) return -1;
        return at<int>(first, 0x10);
    }
    // The selected characters, the leader first.
    std::vector<int> selectedIds() const {
        std::vector<int> ids;
        for (void* node = at<void*>(group(), 0x10); node; node = at<void*>(node, 0))
            ids.push_back(at<int>(node, 0x10));
        return ids;
    }
    // The formation chosen with the buttons at the bottom of the screen.
    int formation() const { return at<int16_t>(self, 0x798C); }
    // One place for each selected character, in thousandths of a map cell.
    std::vector<Point> formationPlaces(int formation, int degrees) const {
        const int count = at<int>(group(), 0x20);
        if (count <= 0) return {};
        Point* places = call<Point*>(0x117BB0, group(), static_cast<int16_t>(formation), degrees,
                                     uint8_t{0});
        if (!places) return {};
        const std::vector<Point> result(places, places + count);
        call<void>(0x45E690, places);
        return result;
    }
    // The game's own rule for when party members make footstep sounds.
    bool partyFootsteps() const { return at<int>(self, 0x7E4C) != 0 && at<int>(self, 0x7CFC) != 0; }
    void* group() const { return ptrAt<void>(self, 0x66B0); }
    int portraitOf(int id) const { return call<int16_t>(0x276570, self, id); }
};

inline Game game() {
    void* c = chitin();
    return {c ? at<void*>(c, 0x1090) : nullptr};
}
inline bool worldScreenActive() {
    void* c = chitin();
    return c && at<void*>(c, 0x208) != nullptr && at<void*>(c, 0x208) == at<void*>(c, 0x1110);
}
inline bool multiplayer() { return at<uint8_t>(at<void*>(g_base, 0x667560), 0x2C9) != 0; }
inline bool worldScreenPaused() {
    void* world = at<void*>(chitin(), 0x1110);
    return at<uint8_t>(world, 0xBC) != 0;
}

struct Sprite {
    void* self;
    explicit operator bool() const { return self != nullptr; }

    Point& position() const { return at<Point>(self, 0x0C); }
    int height() const { return at<int>(self, 0x14); }
    Area area() const { return {at<void*>(self, 0x18)}; }
    int id() const { return at<int>(self, 0x48); }
    // A turn comes at every update where the id and the count agree in these bits.
    uint8_t turnMask() const { return at<uint8_t>(self, 0x58); }
    enum Load : int16_t { LoadFine = 0, LoadHeavy = 1, LoadTooHeavy = 2 };
    int16_t load() const {
        return at<int16_t>(self, at<int>(self, 0x4EA4) != 0 ? 0x11DA : 0x1E82);
    }
    // The game's own message about a heavy load.
    void sayLoad(int16_t load) const {
        void* text[2] = {};
        call<void*>(0x3FD6B0, text, "");
        call<void>(0x398B70, self, load == LoadTooHeavy ? 0xF : 0xE, 0, 0, 0, -1, 0, text);
        call<void>(0x3FD740, text);
    }
    int16_t currentAction() const { return at<int16_t>(self, 0x3F8); }
    int16_t sequence() const { return at<int16_t>(self, 0x4710); }
    Animation animation() const { return {at<void*>(self, 0x3C40)}; }
    // State flags, such as hasted, slowed or silenced.
    uint32_t state() const {
        return at<uint32_t>(self, at<int>(self, 0x4EA4) != 0 ? 0x1120 : 0x1DC8);
    }
    uint8_t personalSpace() const {
        return (at<uint8_t>(self, 0x3C48) & 4) ? at<uint8_t>(self, 0x3C50)
                                               : animation().personalSpace();
    }
    // The path being walked: a list of map cells, how many, and the next one.
    int*& path() const { return at<int*>(self, 0x4758); }
    int16_t& pathLength() const { return at<int16_t>(self, 0x4760); }
    int16_t& pathNext() const { return at<int16_t>(self, 0x47D8); }
    bool hasPath() const { return path() != nullptr; }
    bool walksBackwards() const { return at<int>(self, 0x47DC) != 0 || at<int>(self, 0x47E0) != 0; }
    // Alive, free to act, and controlled by this player.
    bool canBeOrdered() const { return call<int64_t>(0x3A7570, self, 0) != 0; }

    // The search map marks where creatures stand, so others path around them.
    void leaveSearchMap(Point cell) const {
        int& onMap = at<int>(self, 0x5250);
        at<int>(self, 0x5254) = onMap != 0;
        if (onMap == 0) return;
        call<void>(0x24D090, area().searchMap(), &cell, at<uint8_t>(self, 0x38), personalSpace(),
                   at<int>(self, 0x492C));
        onMap = 0;
    }
    void rejoinSearchMap(Point cell) const {
        int& onMap = at<int>(self, 0x5250);
        int& wasOnMap = at<int>(self, 0x5254);
        if (onMap == 0 && wasOnMap != 0) {
            call<void>(0x24C420, area().searchMap(), &cell, at<uint8_t>(self, 0x38),
                       personalSpace(), at<int>(self, 0x492C));
            onMap = 1;
        }
        wasOnMap = 0;
    }
    // Not 0 while stepping aside for someone. Others then leave them alone.
    int& steppingAside() const { return at<int>(self, 0x493C); }
    // Moves friendly creatures out of the way, as normal walking does.
    void nudgeOthersAside(Point from, Point to) const {
        call<int>(0x34F1D0, self, &from, &to);
    }
    void rememberPosition() const {
        at<Point>(self, 0x472C) = position();
        at<Point>(self, 0x4734) = position();
    }
    void addExactMovement(int dx, int dy) const {
        at<int>(self, 0x4714) += dx * 1024;
        at<int>(self, 0x4718) += dy * 1024;
    }
    void setFacing(int direction) const {
        call<void>(0x373BF0, self, static_cast<int16_t>(direction));
    }
    void setSequence(Sequence s) const { call<void>(0x3752C0, self, static_cast<int16_t>(s)); }

    // Uncovers the map around the character, by the PC game's own walking rules.
    void updateFog() const {
        Point& last = at<Point>(self, 0x473C);
        const Point now = position();
        if (last.x / kFogTile == now.x / kFogTile && last.y / kFogTile == now.y / kFogTile) return;
        void* fog = area().fogMap();
        if (call<int64_t>(0x256780, fog, id()) == 0) return;

        void* session = at<void*>(g_base, 0x667560);
        const bool ownVisionOnly = at<int>(at<void*>(chitin(), 0x1090), 0x7CB8) != 0;
        if (ownVisionOnly && at<uint8_t>(session, 0x2C9) == 1 &&
            at<int>(session, 0x374) != at<int>(self, 0x50)) {
            return;
        }
        constexpr uint8_t kBlocksSight = 255;
        Point cell{now.x / kCellWidth, now.y / kCellHeight};
        uint16_t terrain = 0;
        const bool canSee = call<uint8_t>(0x24C8F0, area().searchMap(), &cell,
                                          ptrAt<void>(self, 0x3C09), &terrain,
                                          uint8_t{0}) != kBlocksSight;
        at<uint8_t>(self, 0x4703) = canSee;
        if (!canSee) return;

        call<void>(0x257330, fog, &last, &position(), id(), ptrAt<void>(self, 0x3C19),
                   uint32_t{at<uint8_t>(self, 0x52F0)}, at<void*>(self, 0x4748), uint8_t{0});
        last = now;
    }
    void dropPath() const {
        call<void>(0x353620, self);  // pending path search
        call<void>(0x38FEF0, self);  // stored paths
        call<void>(0x3535F0, self);  // current path
    }
    // Forgets what the character was doing, and sets "no action" in its place.
    void clearActions() const {
        void* noAction = g_base + 0x667480;
        callVirtual<void>(self, 0xF0, uint8_t{1});
        call<void>(0x35F6C0, self);  // restart the footstep sounds
        callVirtual<void>(self, 0xE0, noAction);
        callVirtual<void>(self, 0x118, noAction);
    }
    // Tells other players' games that this character changed.
    void markChanged() const { at<int>(self, 0x52E0) = 1; }

    unsigned& footstepCounter() const { return at<unsigned>(self, 0x3A70); }
    uint8_t& footstepSlot() const { return at<uint8_t>(self, 0x3AB8); }
    void* footstepSound(int slot) const { return ptrAt<void>(self, 0x3A30 + slot * 0x20); }
    // Two other sounds the character carries along.
    void* carriedSound(int slot) const { return ptrAt<void>(self, 0x3AC0 + slot * 0x80); }
};

// The game frees paths itself, so they must come from the game's own memory.
inline int* newPath(int cells) { return static_cast<int*>(call<void*>(0x502678, cells * sizeof(int))); }
inline int pathCell(Point cell) { return cell.y * at<int16_t>(g_base, 0x59B004) + cell.x; }

inline Sprite findSprite(int id) {
    void* object = nullptr;
    if (id == -1 || call<uint8_t>(0x276700, id, &object) != 0 || object == nullptr) return {nullptr};
    constexpr uint8_t kSprite = 0x31;
    if (callVirtual<uint8_t>(object, 0x08) != kSprite) return {nullptr};
    return {object};
}

namespace sound {
inline void listener(Point& at_, int& z) {
    call<void>(0x40F710, at<void*>(chitin(), 0x128), &at_, &z);
}
inline void moveTo(void* s, Point p, int z) { call<void>(0x40EAE0, s, p.x, p.y, z); }
inline void stop(void* s) { call<int64_t>(0x40F000, s); }
inline void play(void* s, const char* name, int priority, int volume, Point p, int z) {
    uint64_t resource = 0;
    call<void*>(0x3FF7C0, &resource, name);
    call<void>(0x40EDE0, s, &resource, 1, 1);
    call<void>(0x40EC90, s, static_cast<uint8_t>(priority));
    call<void>(0x40EE00, s, volume);
    call<void>(0x40E180, s, p.x, p.y, z, 0);
}
}  // namespace sound

// True when the running program is the exact build these numbers belong to.
inline bool attach() {
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    return nt->FileHeader.TimeDateStamp == kBuildTimestamp &&
           nt->OptionalHeader.SizeOfImage == kImageSize &&
           at<uint8_t*>(g_base, kWorldActivatedSlot) == g_base + kWorldActivated &&
           at<uint8_t*>(g_base, kWorldUpdateSlot) == g_base + kWorldUpdate &&
           at<uint8_t*>(g_base, kCharacterThinkSlot) == g_base + kCharacterThink &&
           at<uint8_t*>(g_base, kCharacterTurnSlot) == g_base + kCharacterTurn;
}

}  // namespace engine
