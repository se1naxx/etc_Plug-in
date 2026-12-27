# Rosie (ear guard)

[日本語](README.md)

A plugin that turns the volume down when the sound of the game goes over a line you set.
Rosie is an original cocker spaniel drawn for this plugin. When it gets loud, she covers her ears with her paws.

> In development (0.4.0). 0.1.0 was checked on Windows, hiding with 0.3.0. Remembering and waking up with MusashiGB were not yet.

## How to use

1. Put `tool_rosie.dll` in the `plugins` folder of MusashiGB.
2. Start a game at your usual volume and choose "Rosie (ear guard)..." in the Plugins menu.
3. While the game makes sound, press "Put the line at the sound now". The line goes just above the loudest sound of the last 10 seconds. You can also drag it.
4. Press "Guard my ears".

The window can stay in front of the game. **Closing it ends the guard.**

"Hide" puts the picture away and leaves only a thin bar that says what Rosie is doing. The guard goes on. "Come out" brings the window back.

Rosie remembers the line, whether she was on guard and whether she is hiding (`rosie.ini` in the `plugins` folder). She starts the same way the next time you open her.
If you close MusashiGB while she is on guard, **she wakes up together with MusashiGB the next time** (this needs a MusashiGB that can do it). She does not if she was resting, or if you closed her own window.
**While she sleeps, the sound is not turned down.**

## How it turns the sound down

- It does the same as turning a volume knob down, instead of squashing only the loud parts, so the sound is not crushed.
- It starts before the loud part comes out. For that, the sound is 5 milliseconds late while it is on.
- When it is quiet again, it waits 0.5 seconds and comes back little by little.
- No sound over the line comes out of MusashiGB.

## Good to know

- **It does not promise that your ears are safe.** Rosie only knows how loud the sound from MusashiGB is. What reaches your ears depends on the volume of the PC and on the headphones, and the dB in the window is not the dB at your ears.
- Set the volume of the PC to a comfortable level first.
- It has no effect on other programs.
- The window is used with the mouse only.

It needs a MusashiGB that has the ear guard for tools. On older versions it only shows a message.

## Building

`sh build.sh` (needs clang, lld and llvm). `art/draw.py` makes the pictures. MIT license.
