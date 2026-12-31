# BG Console UI

A free mod in progress that brings the console interface and gamepad controls to the PC versions of Baldur's Gate: Enhanced Edition and Baldur's Gate II: Enhanced Edition.

**Status:** early work. The party leader can be walked with the left stick. There is no download yet.

- [How the console controls work](research/console-controls.md)

## Rules for this repo

- All code here is written for this project, and all art is drawn for it.
- No game files, game art or decompiled code are committed. `tools/check_clean.py` checks for this before each commit.
- Art that the PC game already has is loaded from the player's own copy.

To turn the check on in a new clone:

```
git config core.hooksPath .githooks
git config --add bg.reference "<folder with your local reference files>"
```

## Legal

BG Console UI is unofficial Fan Content permitted under the Fan Content Policy. Not approved/endorsed by Wizards. Portions of the materials used are property of Wizards of the Coast. ©Wizards of the Coast LLC.
