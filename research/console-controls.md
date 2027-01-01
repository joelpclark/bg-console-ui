# How the console controls work

Notes on walking, targeting and the camera in the console release (engine 2.5.17), studied with Ghidra. The numbers come from the program itself. Nothing here has been measured on a running console yet. Points marked *inferred* are a reading of the code, not proven.

"Update" means one game update. Both versions run 30 per second by default.

## Two modes

| | Drive | Tactics |
|---|---|---|
| Left stick | walks the lead character | pans the camera, added to the right stick |
| Right stick | pans the camera | pans the camera |

- D-pad right switches between them. It can't return to Drive during combat.
- B in Tactics cancels targeting. If there was nothing to cancel, it returns to Drive, except during combat.
- Combat switches Drive to Tactics by itself. If it did, the end of combat switches back. (*Inferred:* the flag being read is the area's combat countdown.)

The sticks do nothing while a menu has the controls, while an action is being targeted, or when the world screen is not in front.

## Reading a stick

1. Length = whole-number part of `sqrt(x² + y²)`, out of 32767.
2. If the length is at or below the dead zone, the result is zero. The dead zone is 20% by default (`Joystick Vector Dead Zone` under `Program Options`).
3. Otherwise the direction is kept and the length becomes `(length − dead) / (32767 − dead)`, so movement starts from zero at the edge of the dead zone.

The dead zone is round, not separate for each axis. The result is not capped, so a stick that reads past 32767 on a diagonal gives slightly more than 1.

## Walking (Drive)

Each update:

1. **Smoothing:** `stick = 0.2 × new + 0.8 × previous`, for x and y separately. This only runs while the stick is out of the dead zone. Letting go stops the character at once.
2. **Speed:** `v` is the walk speed from the character's animation.

   | State | v is 2 or more | v is below 2 |
   |---|---|---|
   | Normal | `0.5v + 1` | `0.5v` |
   | Hasted | `v + 1` | `0.5v` |
   | Slowed | `0.25v + 1` | `0.5v` |

   The console also has a multiplier for each animation. The only value found being set while playing is 1.

3. **Each axis on its own:**
   - 0.25 or more: limited to 1, then multiplied by speed.
   - Below zero: limited to between −1 and −0.25, then multiplied by speed.
   - From 0 up to 0.25: used as it is, **without** multiplying by speed.
4. Whole pixels are moved now and the remainder carries over to the next update.
5. **Facing:** one of 16 directions, 22.5° each, from the movement direction.
6. **Walls:** x is tried first, then y. A step is refused if the new map cell is harder to cross than the current one. A refused step slides the character up to 2 pixels along the other axis, as long as the stick is also pushed along that axis.

The rest of the selected group follows the leader using the current formation.

See "Following the leader" below.

### Legs and footsteps

A character at normal speed gets a turn on every second update, and a hasted one on every update. Walking to a clicked spot happens in those turns. The stick moves the leader on every update.

**Legs.** The walking animation starts whenever the stick is out of the dead zone. In each of the leader's turns, the length of the current speed (pixels per update) is added to a count. The animation moves to its next picture only when the count is above 2, and the count then goes back to 0. So the legs slow down with a gentle push. The PC version moves them on in every turn.

**Footsteps.** A step is due every so many moves, 5 for people. Two sound slots take turns. With the stick that is 6 steps a second, twice as many as walking to a clicked spot on PC.

- Before a step, the old sound in its slot is stopped only if the update number divides by 3. The PC version always stops it.
- A step whose slot is still playing is left out. The sounds last about half a second and each slot comes round after a third of a second, so about one step in three is not heard. This is worked out from the rules and the sound lengths, not measured on a console.
- What is left sounds like a gallop: two steps, a gap, two steps. The mod plays a step for every 5 pictures of the walking animation instead, as walking to a clicked spot does. `ConsoleFootsteps=1` brings the console timing back.

**Followers.** A party member following the leader (action 472) at normal speed gets a turn on every update. Their legs add up the walk speed `v` instead, and move on when the count reaches `1.5 × v`.

### Following the leader

Each time the leader moves, every other member of the selected group gets a new place to walk to.

**The place.** The formation is turned to the direction of the smoothed stick, and the member's offset is added to a base point. The shapes are the same in both versions. The base point is the leader's position, except in these formations (`dx, dy` is the stick's direction with length 1):

| Formation number | Base point |
|---|---|
| 0 | nobody follows |
| 3 | 86 pixels ahead and 10 to the side: `x − 10·dy + 86·dx`, `y + 10·dx + 86·dy` |
| 5 | the leader's position, with the formation turned another 45° |
| 6, 7 | 32 to the side: `x − 32·dy`, `y + 32·dx` |
| 8 | 90 ahead |
| 10 | 6 to the other side: `x + 6·dy`, `y − 6·dx` |

If the place is blocked, the game looks for room between it and the member, up to 10 map cells. If there is none, the member goes to the base point, so several members can end up on the same spot.

**Who follows.** Someone who is carrying too much says so and stays. Someone in a dialogue, cutscene, rest, shop or a few other actions stays. Everything else is dropped, so a follower who is casting a spell stops casting.

**Walking.**

- The speed is the walk speed times `distance / 50`, kept between 0.6 and 1.5, so those who fall behind hurry.
- So at a full push they trail about 30 pixels behind their place, and close the gap when the leader stops.
- At normal and hasted pace they step at every update. Slowed ones wait for their turn, every fourth update, and then take one big step, which looks like jerking. This is worked out from the rules, not measured on a console.
- With nothing in between, they walk straight to the place. Otherwise they follow a path, which is renewed every 15 updates.
- Only walls and closed doors stop them. They walk through creatures.
- When the leader walks into someone who is following, that person is not pushed aside. Others are.

**What the mod does differently.**

- The path is found by our own search. It prefers to go around creatures.
- A follower who loses the straight line finishes the piece they are on before turning. Without this they shake at corners.
- `StayTogether=1`: a follower comes to the leader when the way to their place is a long detour. The console sends them all the way around the wall. And next to a wall, a follower without room for their place keeps heading for the base point for half a second, because the answer can change at every step. `StayTogether=0` turns both off.
- `KeepPace=1`: followers walk at least as fast as the leader, so they stay in their place while walking. Slowed ones take small steps at every update, at half speed. `KeepPace=0` is the console's way.
- Followers stop when a fight starts, because the stick does not move anyone in a fight yet.

### Quirks

These look like mistakes in the console version. The first and last were also checked in the raw instructions.

- **Pull to the left and up.** Because of step 3, a tiny lean left or up counts as a quarter push, but the same lean right or down barely moves. Walking straight down with the stick a hair to the left drifts left.
- **Old direction remembered.** The smoothing keeps its last value while the stick is at rest. A new push starts out leaning towards the previous direction for a few updates.
- **Sliding down walls.** When x is blocked, the slide always goes down the map, even with the stick pushed up. The y step that follows starts again from the original target, so it mostly undoes this. When y is blocked, the slide follows the stick correctly and is kept.

These rules never move the character against either axis of the stick. So wherever following a slanted wall means going slightly against the stick, the character stops. This is worked out from the rules, not measured on a console.

## Picking a target (Drive)

The target is picked again when the character moves, when the facing changes by 0.01 radians or more, or when the current target dies.

**Candidates** are containers, doors, creatures and regions that are:

- within 400 pixels, and
- inside a 90° cone in front of the character (45° each side), and
- reachable: the game spreads out from the character over connected map cells, and the object must touch that area. So something behind a wall is not picked. Undetected secret doors are skipped.

Doors and regions also count when only part of their shape is in the cone. Map exits at the edge of the area count as one extra candidate.

**Score**, lowest wins:

```
score = whole part of  weight × (angle^1.5 + 2)^1.5 × ln(distance + 1)
```

`angle` is in radians between the facing and the object, and `distance` is in whole pixels.

| Object | Weight |
|---|---|
| Travel region the character is standing in | 0 |
| Travel region | 10 |
| Creature | 15 |
| Door, container, detected trap | 25 |
| Map exit at the area edge | 30 |
| Information region | 50 |

**Switch Target** (D-pad left) moves to the next higher score and wraps around to the lowest.

## Camera

**Panning.** Movement per update is `stick × ramp × 22 × zoom`, in map pixels, and the view centre stays inside the area. The ramp starts at 0.2 and rises by 0.05 per update while either stick is pushed, until it reaches 1. After that it falls by 0.2 per update. Full speed takes 16 updates, about half a second.

**Following.** While walking with the right stick at rest, the camera closes in on the leader. Each update multiplies the remaining distance by `1 − 3.333 / (updates per second / 2)`, which is 0.78 at 30 updates per second. It counts as arrived within 5 pixels on both axes. Moving the right stick stops the following.

**Zoom.** Starts at 0.45. Smaller numbers are closer.

| Control | Effect |
|---|---|
| D-pad up / down | 0.05 closer / further per update, between about 0.3 and 1.2 |
| Right stick button, held | 0.15 closer while held, then back on release |
| Right stick button, released | centres the camera on the leader |

## Buttons on the world screen

Names follow the SDL layout, where A is the bottom button. How the letters printed on the console's buttons match these is not checked yet.

| Button | Drive | Tactics |
|---|---|---|
| A | the target's own click action, or walk to the map exit | acts on the target at the cursor |
| A, held 500 ms | highlights objects (*inferred* from the control's label) | same |
| B | stops and drops the current action | see "Two modes" |
| Start | pause | pause |
| L1 / R1 | previous / next party member, on release | same |
| L1 + R1 | selects the whole party | same |

## What the PC version already has

Names are from the public EEex function list for 2.7.3.

| Need | On PC |
|---|---|
| Read sticks and buttons | SDL's game controller functions are built in |
| Party follows the leader | `CAIGroup::FollowLeader` (*inferred* to be the same routine) |
| Facing | `CGameSprite::SetDirection` |
| Is a spot walkable | `CGameArea::CheckWalkable` |
| Camera position and zoom | `CInfinity::SetViewPosition`, `CInfinity::SetZoom` |
| Act on the target | each object's `OnActionButton` |

No PC function is named for stick walking, so that part has to be written. The mod has its own code for the followers too, and uses the PC game's formation shapes.

## Still open

- **Online play:** the PC game's character update message includes a position, so a player on the unmodded PC version may see stick walking correctly. This needs a real two-player test.
- How the console menus move focus from one item to another.
- Cursor movement in Tactics, and a few rare exclusions in target picking.
- Whether EEex alone can run code every update, or a small library of our own is needed. Its list of script events has none for gamepads or for each update.
