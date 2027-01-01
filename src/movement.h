// Parts of walking that the leader and the followers share.
#pragma once

#include "engine.h"

namespace movement {

inline engine::Point cellAt(engine::Point p) { return {p.x / engine::kCellWidth, p.y / engine::kCellHeight}; }

// Call whenever a footstep may be due: every few calls one is played.
void footsteps(engine::Sprite who, bool consoleTiming);
// Keeps the sounds a character makes at the character.
void carrySounds(engine::Sprite who);

}  // namespace movement
