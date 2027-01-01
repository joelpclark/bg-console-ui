# How the console menus work

Notes on moving through menus with the controller in the console release (engine 2.5.17), studied with Ghidra. See [How the console controls work](console-controls.md) for walking, targeting and the camera. The numbers come from the program itself. Nothing here has been measured on a running console yet.

"Update" means one game update, 30 per second by default. Sizes are in pixels on a screen 1080 high.

## The focus

One item on the screen has the focus. It is drawn with a gold marker, and the buttons act on it. Each menu remembers where its focus was.

**What can have it.** Items that do something when pressed, and are visible and usable at the moment.

**Moving.** From the middle of the focused item to the middle of every other item:

```
score = (distance along the pushed direction) / (distance²)
```

The highest score above zero wins. Something near and straight ahead beats something far away or off to the side. The search goes from the top menu down and stops below a menu that blocks the ones under it.

**Lists.** Up and down first move through the rows, and the list scrolls along. At the end of the list the focus moves on to the next item. Entering a list from below starts at its last row, from above at its first.

**Sound.** Each move plays `GAM_10`, which the PC game also has.

## Holding a direction

Each direction of the stick and the D-pad has its own counter and threshold.

- A push counts when it rises more than 0.2 above the threshold. The threshold then goes to 0.5 above the push. It falls by 0.2 per update while the push is smaller, down to 0.25, and rises by 0.1 while it is larger. So a slow or shaky push does not count twice.
- Held above 0.95, the stick repeats after 8 updates and the D-pad after 16. After that, both repeat every 3 updates.
- The D-pad moves one update after it is pressed. Its counter starts again each time it is released. The stick's counter does not.
- When a menu opens while the stick is pushed, the stick does nothing until it has been back in the middle (0.1 or less on both axes).

## Buttons

| Button | In a menu |
|---|---|
| A | pressed: the item looks pressed. Released: it does its action |
| A, held more than 300 ms | the item's other action, like a right click on PC |
| B, on release | what the menu has set for it, or closes the menu |
| Right stick | scrolls, `0.15 × stick × milliseconds` pixels |

The triggers count as pressed above 0.3 and as released below 0.1.

## The marker

Gold, `#FFDA21`. It fades in over 7 draws to 80% strength. It is solid from 2 pixels outside the item to its edge, and fades out from there to 7 pixels inside. Round items have a round one.

## The menus wheel

The right trigger opens a wheel with eight slices, the left trigger one with the party. Clockwise from the top: world map, character record, inventory, mage spells, priest spells, journal, rest, area map.

- **Choosing:** the stick points at a slice, and A chooses it. Releasing the trigger that opened the wheel also chooses, unless it was held for less than 150 ms. Then the wheel stays open.
- **Other buttons:** B or the right trigger closes it, Back opens the options, L1 and R1 select the previous and next character.
- **Opening:** it grows from 90% to full size in 0.4 seconds: `1 − 0.1 × (1 − t)⁴`.
- **Time** stands still while it is open, except in multiplayer.
- Afterwards, the stick does not walk for 15 updates.

**Quirk:** the slices are not equally wide. The one at the lower right (mage spells) reacts to half the angle of the others, and the one next to it at the bottom (priest spells) to one and a half times as much.

## What the mod does

The wheel is the first menu from the console. The focus works in the PC game's own menus, which will be replaced one by one.

The mod presses items by sending the game a mouse click in the middle of the item, so each one does what it always does on PC. B sends Escape.

Different from the console:

- All eight slices are equally wide.
- The marker is hidden while the mouse is used. The first press of A then only shows it again.
- If the focused item goes away, the focus goes back to where it was before in that menu, or to the first item.
- After the wheel, B on the world map goes back to the game. The PC game goes to the area map.
- An item picked up in the inventory moves along with the marker.
- The marker is not round on round items yet.

Not there yet:

- The party wheel.
- Sliders, text boxes, lists that go sideways, and maps.
- Dialogue and containers in the world. Only the journal and menus that block the rest can be used there.
