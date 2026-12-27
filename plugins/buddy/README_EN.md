# Buddy (rapid fire)

[日本語](README.md)

A plugin that turns the A and B buttons into rapid fire while you hold them.
Buddy is an original beagle drawn for this plugin. **He wags his tail as many times as the button is pressed.**

> In development (0.2.0). Rapid fire was checked on Windows with 0.1.0; the gray look, hiding and remembering were not yet.

## How to use

1. Put `tool_buddy.dll` in the `plugins` folder of MusashiGB.
2. Choose "Buddy (rapid fire)..." in the Plugins menu.
3. Choose the speed (1 to 16 presses a second) and the buttons.
4. Hold A or B as usual. It fires only while you hold it.

The window can stay in front of the game, and clicking it does not take the keyboard away from the game.
Closing the window ends rapid fire.

"Hide" puts the picture away and leaves only a thin bar that says what Buddy is doing. Rapid fire goes on. "Come out" brings the window back.
The speed, the buttons and whether Buddy is hiding are the same the next time (`buddy.ini` in the `plugins` folder).

## Good to know

- **A rapid-fire button cannot be held down.** Turn it off for a button that you need to hold.
- **It does not work during link play.** The window turns gray and Buddy takes a nap. While a button is on rapid fire, link play cannot be started either.
- 16 a second is the limit. MusashiGB itself keeps it, so changing the plugin cannot go past it.
- The speed is counted in game time, so it goes faster together with the game in fast-forward.
- Some games do not look at the buttons on every frame. If 16 does not work well, try a little slower.
- Buddy never presses a button that you are not holding.
- The window is used with the mouse only.

It needs a MusashiGB that has rapid fire for tools. On older versions it only shows a message.

## Building

`sh build.sh` (needs clang, lld and llvm). `art/draw.py` makes the pictures. MIT license.
