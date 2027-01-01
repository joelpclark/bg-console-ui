#include "movement.h"

#include <algorithm>

#include "stick.h"

using engine::Point;
using engine::Sprite;

namespace movement {

void footsteps(Sprite who, bool consoleTiming) {
    constexpr uint32_t kSilenced = 0x1000;
    const engine::Game game = engine::game();
    const engine::Area area = who.area();
    const Point position = who.position();
    const bool audible = !(who.state() & kSilenced) && area.self == game.visibleArea().self &&
                         (game.partyFootsteps() || game.portraitOf(who.id()) == -1);
    if (audible && who.footstepCounter()++ % std::max(1u, who.animation().footstepInterval()) == 0) {
        const Point cell = cellAt(position);
        char buffer[16] = {};
        const char* name = who.animation().footstep(
            buffer, static_cast<int16_t>(area.terrainAt(cell.x, cell.y)));
        const int slot = (who.footstepSlot() - 1) & 1;  // two sounds, in turn
        who.footstepSlot() = static_cast<uint8_t>(slot);

        Point ear{};
        int earHeight = 0;
        engine::sound::listener(ear, earHeight);
        const int64_t dx = ear.x - position.x, dy = ear.y - position.y;
        const int64_t distance = dy * dy / 144 + dx * dx / 256;
        const int priority = static_cast<int>(std::max<int64_t>(0, 99 - distance * 99 / 6400));

        void* sound = who.footstepSound(slot);
        if (!consoleTiming || stick::footstepCutsIn(engine::updateCount()))
            engine::sound::stop(sound);
        engine::sound::play(sound, name ? name : "", priority, 100, position, who.height());
    }
}

void carrySounds(Sprite who) {
    for (int i = 0; i < 2; ++i)
        engine::sound::moveTo(who.carriedSound(i), who.position(), who.height());
}

}  // namespace movement
