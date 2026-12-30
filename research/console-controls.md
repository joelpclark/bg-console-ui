# How the console controls work

Notes on walking, targeting and the camera in the console release (engine 2.5.17), studied with Ghidra. The numbers come from the program itself. Nothing here has been measured on a running console yet. Points marked *inferred* are a reading of the code, not proven.

"Update" means one game update. The PC game runs 30 per second by default.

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

The walking animation plays whenever the stick is out of the dead zone. The rest of the selected group follows the leader using the current formation.

### Quirks

These look like mistakes in the console version. Both were checked in the raw instructions.

- **Pull to the left and up.** Because of step 3, a tiny lean left or up counts as a quarter push, but the same lean right or down barely moves. Walking straight down with the stick a hair to the left drifts left.
- **Sliding down walls.** When x is blocked, the slide always goes down the map, even with the stick pushed up. When y is blocked, the slide follows the stick correctly.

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

No PC function is named for stick walking, so that part has to be written.

## Still open

- **Online play:** the PC game's character update message includes a position, so a player on the unmodded PC version may see stick walking correctly. This needs a real two-player test.
- How the console menus move focus from one item to another.
- Cursor movement in Tactics, and a few rare exclusions in target picking.
- Whether EEex alone can run code every update, or a small library of our own is needed. Its list of script events has none for gamepads or for each update.
