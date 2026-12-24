# Hotaru manual

[日本語](README.md)

**Hotaru exchanges letters with a real Game Boy by infrared.**
It belongs to the MusashiGB family. The hardware side (the circuit and the Uno sketch) is nicknamed **Hachi** and lives in **[MusashiIR](https://github.com/se1naxx/MusashiIR)**.

**A game running inside an emulator and a real Game Boy exchanged KISS MAIL letters, linked by a homemade infrared circuit** (December 23, 2026, with an original Game Boy and Robot Ponkottsu).
As far as we could find, nobody else has shown this.

> This is a development version (0.5.4). To talk to a real Game Boy, you need to build a small circuit yourself.
> No ROMs are included. All rights to the games belong to their respective owners.

![The Hotaru window](images/window_en.png)

The window follows the language setting of MusashiGB.

## Videos (Hotaru 0.5.3)

![A letter received on a real Game Boy Color (Hotaru 0.5.3)](docs/media/hotaru-0.5.3-cgb.jpg)

A letter received on a real Game Boy Color (Hotaru 0.5.3).

- [Giving a letter from Hotaru to a game inside MusashiGB (13 seconds, no audio)](docs/media/hotaru-0.5.3-to-game.mp4)
- [Taking a letter from a game inside MusashiGB and sending it to a real Game Boy (62 seconds, no audio)](docs/media/hotaru-0.5.3-to-real-gb.mp4)

The videos and photo are kept in `docs/media`. No ROMs are included. All rights to the games belong to their respective owners. They are placed so they can be removed immediately if asked.

## What it can and cannot do

| It can | It cannot yet |
|---|---|
| Receive a KISS MAIL letter from a real Game Boy | Exchange files with the KISS menu |
| Send a letter you write in the window to a real Game Boy (since 0.4.0) | Talk to games that use another start mark, such as Pokémon Card GB |
| Save the letter as a text file | Use the infrared port of the Game Boy Color |
| Give the letter in the window to a game running inside MusashiGB (since 0.3.0) | |
| Take a letter written in a game inside MusashiGB (since 0.5.0) | |

The only game tested so far is **Robot Ponkottsu (Sun version, Japanese)**, on an original Game Boy (DMG) and a Game Boy Color. Both use the infrared port on the **cartridge**.

## 1. What you need

- A Windows PC and a MusashiGB version that lists Hotaru in the Plugins menu (the 0.9.0a download replaced on December 24, 2026, or later)
- **[Hachi (MusashiIR)](https://github.com/se1naxx/MusashiIR)**, an infrared transceiver you build with an Arduino Uno. **The parts, schematic, photos and upload steps are in its own manual**
- A real Game Boy and a cartridge with KISS MAIL. **Use ones you own**

| Hotaru | Hachi (Uno) | What works |
|---|---|---|
| **0.4.0 or later** | **0.4.0, 0.5.0** | Receiving and sending letters |
| 0.2.0 or later | 0.3.x | Receiving letters |

Without Hachi you can still write a letter in the window and give it to a game inside MusashiGB.

## 2. Receive a letter

1. Put `tool_hotaru.dll` in the `plugins` folder of MusashiGB
2. Restart MusashiGB and open Hotaru from the Plugins menu
3. Choose the Uno's COM port and press Connect. "Waiting for a letter" means it is ready
   - From the second time on, Hotaru connects to the last working port when you open it (since 0.5.3)
   - To stop this, clear "Connect automatically". To use another Uno, choose it from the list and press Connect
   - Only a port that has introduced itself as Hotaru is opened automatically. The note is kept in `hotaru.ini` in the `plugins` folder
4. On the Game Boy, open **GB KISS → KISS MAIL**, write a letter and choose **そうしんする (Send)**
5. Point the **infrared window of the cartridge** at the black part and the LED
6. Find the spot where Hearing and Reaching both show **25**. The Light needle is best in the **green center**
7. When you see "Connected!", keep still until it finishes

It worked if the game says つうしんがしゅうりょうしました (Communication finished). Press Save... to keep the letter as a file.

![The Game Boy after a successful transfer](images/gameboy_done.jpg)

### Send a letter to a real Game Boy (since 0.4.0)

**Back up the game's save data first.**

1. Write a title (up to 12 characters) and the text (up to 8 lines of 17 characters) in the Hotaru window. You can use hiragana, katakana, English letters, digits and symbols
2. On the Game Boy, open **KISS MAIL** and choose **じゅしんする (Receive)** so that it waits
3. Press **Send to GB** in Hotaru and point the infrared window of the cartridge at the parts
4. It starts by itself when Hearing and Reaching both show **25**. Keep still until it finishes
5. It worked if the game says つうしんがしゅうりょうしました (Communication finished). To keep the letter, choose セーブする (Save) in the game

The button reads Stop while sending. If no Game Boy answers, it gives up after about 40 seconds.

### Give the letter to a game inside MusashiGB (since 0.3.0)

1. Open a game with KISS MAIL in MusashiGB
2. In the game, open **KISS MAIL** and choose **じゅしんする (Receive)** so that it waits. 受信 (Receive) in the KISS menu is something else
3. Press **Give to MusashiGB** in Hotaru
4. It worked if the game says つうしんがしゅうりょうしました (Communication finished). To keep the letter, choose セーブする (Save) in the game

Before giving the letter, MusashiGB saves a copy of the current save data in its `saves` folder (the name contains `before-letter`). If the transfer is cut off, the game is put back as it was.
The button only appears when Hotaru is opened from MusashiGB. If it says "This MusashiGB does not support it yet", please use a newer MusashiGB.

### Take a letter from a game inside MusashiGB (since 0.5.0)

1. In the game inside MusashiGB, open **KISS MAIL**, write a letter and choose **そうしんする (Send)** so that it waits
2. Press **Take from MusashiGB** in Hotaru
3. It worked if the game says つうしんがしゅうりょうしました (Communication finished) and the letter appears in the window

Press **Send to GB** next to send the letter on to a real Game Boy.
If the transfer is cut off, the game is put back as it was. Sending a letter does not change the game's save data.

## 3. If it does not work

| What you see | What to check |
|---|---|
| COM… is only for your dumper | Choose the Uno's port. Hotaru does not open the dumper's port |
| You swap the Uno and your dumper on the same USB socket | They may get the same COM number. Close Hotaru before dumping. Hotaru cannot open a number that MusashiGB remembers as your dumper; in that case, plug the Uno into another socket |
| Two ports have the same product name | Uno clones and dumpers can use the same chip (CH340). Choose the one without "(dumper)". If unsure, unplug the Uno and press Refresh: the one that disappears is the Uno |
| Hotaru was not found | Nothing was written, so no harm is done. Check the COM number, the wiring, and that `Hachi.ino` is on the Uno |
| Cannot open COM | Close the Serial Monitor and any other program using the port |
| It keeps waiting and nothing changes | Press a button on a TV remote pointed at the black part. "Light seen" means the circuit works. If nothing appears, check the legs and wires |
| Light seen, but not a letter | Normal for a remote. For the game, change the angle or distance |
| This was not a KISS MAIL letter | Choose そうしんする (Send) inside KISS MAIL, not 送信 (Send) in the KISS menu |
| Stopped | Keep still and send again |
| The letter cannot use "…" | Kanji and some symbols do not exist in the game. Use kana, letters and digits. 、 works; 。 becomes "." because the game has no such mark (since 0.5.1) |
| No Game Boy answered | Choose じゅしんする (Receive) in KISS MAIL, then press the button |
| This Uno sketch cannot send yet | Write the new `Hachi.ino` to the Uno |
| The game is not waiting for a letter | Choose じゅしんする (Receive) in KISS MAIL, then press the button |
| The game is not sending a letter | Choose そうしんする (Send) in KISS MAIL, then press the button |
| MusashiGB did not answer | Close any open menu or dialog |

To check the circuit, see [the MusashiIR manual](https://github.com/se1naxx/MusashiIR).

## 4. Safety

- Hotaru writes to the Uno **only when you press Send to GB**. It writes nothing until the device has identified itself as HOTARU and as able to send
- It disconnects after 6 seconds from any device that does not identify itself as HOTARU
- When opened from MusashiGB, it refuses the port MusashiGB remembers for your dumper. When opened without MusashiGB, it cannot know that port, so **do not choose your dumper's port**
- When receiving, it only sends the game the replies it needs. When sending, it hands over a letter only if the other side identifies itself as KISS-MAIL. The save data on a real cartridge has not yet been compared before and after sending, so **back up any save you care about first**
- Infrared light is invisible. Do not look closely into the LED while it is on
- Build and use it at your own risk

## 5. What has been tested (2026-12-23)

- An original Game Boy with Robot Ponkottsu: one letter received and saved, with window 0.2.2 and Uno sketch 0.3.2. An earlier prototype sketch on the same circuit also succeeded once
- With window 0.4.0 and Uno sketch 0.4.0, a letter written in the window (katakana title, hiragana text) was sent to Robot Ponkottsu on an original Game Boy (once)
- With window 0.3.0, letters in English and hiragana were received and then given to Robot Ponkottsu running inside MusashiGB (Windows, twice)
- A letter with a title and eight lines was also sent to an original Game Boy, with every line break intact (window 0.4.0)
- A letter written in Robot Ponkottsu inside MusashiGB was taken into the window and sent on to an original Game Boy (window 0.5.0, Windows, once)
- December 24, 2026, window 0.5.3: automatic connection to the last port, and Cancel (Windows)
- The same day, with the Robot Ponkottsu cartridge in a **Game Boy Color**, a letter was sent and another received (window 0.5.3, once each, with Uno sketch 0.5.0)
- 0.5.4 only changes the guidance text and the width of the COM port list (no "Too bright" while every signal is being read)
- Not tested yet: working distance, failure rate, letters in other games, and letters over the Game Boy Color's own infrared port

## Files

| File | Contents |
|---|---|
| `images` | Diagrams and photos |
| [DEVELOPMENT.md](DEVELOPMENT.md) | How it works, what was tested, and how to build it (Japanese) |

## Credits

- Idea, circuit building, photos and choice of nickname: Rico (KuroiLoliko)
- Nickname suggested by: Muse
- Programs, diagrams and manual: Reco (Claude)

Hotaru is a personal project. It is not affiliated with the makers of the games or the consoles.
