# BG Console UI

A free mod in progress that brings the console interface and gamepad controls to the PC versions of Baldur's Gate: Enhanced Edition and Baldur's Gate II: Enhanced Edition.

**Status:** early work. The party leader can be walked with the left stick, and the rest of the group follows in formation. The right trigger opens the menus wheel, and most menus can be used with the controller. There is no download yet.

- [How the console controls work](research/console-controls.md)
- [How the console menus work](research/console-menus.md)

## Rules for this repo

- All code here is written for this project, and all art is drawn for it.
- No game files, game art or decompiled code are committed. `tools/check_clean.py` checks for this before each commit.
- Art that the PC game already has is loaded from the player's own copy.

To turn the check on in a new clone:

```
git config core.hooksPath .githooks
git config --add bg.reference "<folder with your local reference files>"
```

## Building

- The DLL: CMake and Visual Studio 2022, 64-bit.
- The art: `python art/make_wheel.py` draws the wheel and puts the files for the game in `mod/override`. It needs Microsoft Edge to turn the drawings into pictures. These files are left out of the repo because they are built, like the DLL.

`BGConsoleUI.dll` and `mod/bg-console-ui.ini` go in the game folder, next to the game's program. The files in `mod/override` go in its `override` folder. The game is started with [EEex](https://github.com/Bubb13/EEex).

## Testing

`tests/playground` skips the menus, continues the save folder `000000042-Playground` (any early save of Baldur's Gate, renamed) and moves to an open field with a full party. A panel adds enemies, heals, changes the speed and more. It is only for testing: copy its two files to the game's `override` folder, and remove them to play normally.

## Legal

BG Console UI is unofficial Fan Content permitted under the Fan Content Policy. Not approved/endorsed by Wizards. Portions of the materials used are property of Wizards of the Coast. ©Wizards of the Coast LLC.
