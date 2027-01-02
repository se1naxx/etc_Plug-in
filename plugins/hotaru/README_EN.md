# Hotaru manual

[日本語](README.md)

**Hotaru exchanges letters and high scores with a real Game Boy by infrared.**
It belongs to the MusashiGB family. The hardware side (the circuit and the Uno sketch) is nicknamed **Hachi** and lives in **[MusashiIR](https://github.com/se1naxx/MusashiIR)**.

**A game running inside an emulator and a real Game Boy exchanged KISS MAIL letters, linked by a homemade infrared circuit** (December 23, 2026, with an original Game Boy and Robot Ponkottsu).
The next day, **Pokemon Pinball high scores were exchanged in both directions** (December 24, 2026, with a Game Boy Color).

> As far as I know, this is the first infrared link between an emulator and a real console. (Rico)

Other emulators already link two emulated games by infrared. When we searched on December 24, 2026, we found no example of an emulated game linked with a real Game Boy. If you know of one, please tell us.

**The schematic and the Arduino code are all public. Feel free to use them!**
[MusashiIR](https://github.com/se1naxx/MusashiIR) has the parts list, the wiring diagram, `Hachi.ino` and notes on the infrared protocols. It is under the MIT License, so you are welcome to use it in your own programs and emulators.

> This is a development version (0.9.0). To talk to a real Game Boy, you need to build a small circuit yourself.
> No ROMs are included. All rights to the games belong to their respective owners.

![The Hotaru window](images/window_en.png)

The window follows the language setting of MusashiGB.

## Videos

Hotaru 0.8.0

- [Finding an alien in Chee-Chai Alien inside MusashiGB with the light of a remote control (12 seconds, no audio; about 2 seconds of waiting were cut)](docs/media/hotaru-0.8.0-remote-en.mp4)
- [A letter arriving from a real Game Boy Color and passed to the game inside MusashiGB (11 seconds, no audio)](docs/media/hotaru-0.8.0-letter-back.mp4)

Hotaru 0.5.3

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
| Save the letter as a text file | Use the Game Boy Color's own infrared port with games other than Pinball |
| Give the letter in the window to a game running inside MusashiGB (since 0.3.0) | |
| Take a letter written in a game inside MusashiGB (since 0.5.0) | |
| Exchange Pokemon Pinball high scores with a real console (since 0.6.0) | |

For letters, the only game tested so far is **Robot Ponkottsu (Sun version, Japanese)**, on an original Game Boy (DMG) and a Game Boy Color. Both use the infrared port on the **cartridge**.
For high scores, only the Japanese version of **Pokemon Pinball** on a Game Boy Color has been tested. It uses the infrared port of the **console**.

## 1. What you need

- A Windows PC and a MusashiGB version that lists Hotaru in the Plugins menu (the 0.9.0a download replaced on December 24, 2026, or later). **Exchanging scores needs a version newer than 0.9.0a**
- **[Hachi (MusashiIR)](https://github.com/se1naxx/MusashiIR)**, an infrared transceiver you build with an Arduino Uno. **The parts, schematic, photos and upload steps are in its own manual**
- A real Game Boy and a cartridge with KISS MAIL. **Use ones you own**

| Hotaru | Hachi (Uno) | What works |
|---|---|---|
| **0.6.0 or later** | **0.6.0 or later** | All of the below, plus exchanging Pokemon Pinball scores |
| 0.4.0 or later | 0.4.0 or later | Receiving and sending letters |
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

### Exchange Pokemon Pinball scores (since 0.6.0)

This exchanges high scores between a real Game Boy Color and Pokemon Pinball inside MusashiGB. Only the Japanese version has been tested.
**Both top 5 lists are replaced by the best five of the two, and the lower scores disappear.** Names travel with the scores. An identical record is listed only once.

1. **Back up the save of the real cartridge first** (if you used a dumper, unplug it from the PC afterwards)
2. Open Pokemon Pinball in MusashiGB. **Game** in Hotaru changes to "Pokemon Pinball (running)"
3. Open the high score screen both in MusashiGB and on the real console
4. **Put the real console on a table; do not hold it in your hand.** Point the infrared window on its top edge (marked COMM.) at the tips of the LED and the black part, 1 to 3 cm away
5. Press **Exchange scores** in Hotaru
6. Choose **そうしん (Send)** in MusashiGB. Once the scores are read, the game pauses and waits (up to 3 minutes)
7. Choose **そうしん (Send)** on the real console, pressing the button gently
8. "The scores were exchanged!" means success. Look at the high scores on both sides

If Hotaru says that our answer does not reach the game or that light was lost, move the console a little and choose そうしん **on the real console again**. MusashiGB keeps waiting.
To stop, press Stop in Hotaru or Esc in MusashiGB. The scores in MusashiGB stay as they were.

**Scores or names that the game cannot make are not passed on, either to MusashiGB or to the real console (since 0.8.2).** The game accepts and saves such scores as they are, and hands them to the next player.

### Carry Mystery Gifts of Pokemon Crystal (since 0.9.0, not yet tested with a real console)

A Mystery Gift between a real cartridge and the game in MusashiGB. **Hotaru only carries it.**
The two games decide what arrives. Hotaru has no way to make, choose, change or keep a gift.
Rules such as "once a day with the same person" are kept by the games themselves. Hachi only answers, so two Hachis never start a talk.

1. First make ふしぎな おくりもの (Mystery Gift) appear in the title menu of both games (talk to the girl on the 5th floor of the Goldenrod department store, in color)
2. **Back up the save of the real cartridge** (unplug the dumper from the PC when done)
3. Open the ふしぎな おくりもの screen in MusashiGB and on the real console
4. Press **Carry the gifts** in Hotaru, then press A in MusashiGB. The game pauses and waits (up to 3 minutes)
5. Point the real console's infrared window at Hachi and press A on it
6. When the real game says おくられた！, answer Yes in Hotaru. The gift is delivered to the game in MusashiGB too

If the real game does not say おくられた！, answer No. The game in MusashiGB stays as it was.
Japanese version of Crystal only.

### The Game list (since 0.6.0)

Only the infrared games from your MusashiGB list are shown, and the running game is selected first.
Hotaru sees just the 80 header bytes that tell a game apart. It never receives file names or the contents of a ROM.
For a game marked as not supported yet, you can only watch the connection meters.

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
| The real game's call is visible, but our answer does not reach it | Put the console's window straight in front of the LED. Too close can also be too bright to read |
| Part of the light was lost | Put the console on a table instead of holding it. Move it a little and choose そうしん again |
| We cannot tell whether our scores arrived | If the real game shows a failure, choose そうしん again. The same score is never listed twice |
| This Uno sketch cannot exchange scores yet | Write Hachi 0.6.0 or later (**both** `Hachi.ino` and `Pinball.h`) |
| This MusashiGB does not support it yet | Update MusashiGB |
| MusashiGB did not answer | Close any open menu or dialog |

To check the circuit, see [the MusashiIR manual](https://github.com/se1naxx/MusashiIR).

## 4. Safety

- Hotaru writes to the Uno **only when you press Send to GB or Exchange scores**. It writes nothing until the device has identified itself as HOTARU and as able to send
- It disconnects after 6 seconds from any device that does not identify itself as HOTARU
- When opened from MusashiGB, it refuses the port MusashiGB remembers for your dumper. When opened without MusashiGB, it cannot know that port, so **do not choose your dumper's port**
- When receiving, it only sends the game the replies it needs. When sending, it hands over a letter only if the other side identifies itself as KISS-MAIL. The save data on a real cartridge has not yet been compared before and after sending, so **back up any save you care about first**
- Exchanging scores **changes the high scores on both sides**. Hotaru asks whether you have a backup before it starts. If light is lost, Hachi does not answer OK, so the real game's scores stay as they are. A backup of the MusashiGB save is kept in the `saves` folder (its name contains `before-light`)
- Infrared light is invisible. Do not look closely into the LED while it is on
- Build and use it at your own risk

## Chee-Chai Alien with a TV remote (0.7.0 or later)

**Chee-Chai Alien** (Game Boy Color) searches for aliens with the light of a TV remote. Hotaru can pass the light of a real remote to the game inside MusashiGB. It needs a MusashiGB newer than 0.9.0a.

1. Open Chee-Chai Alien in MusashiGB. Hotaru shows it as the running game
2. Open the search screen of the game
3. Point the remote at the **black part** of Hachi and **hold** any button. The window says "Seen"
4. Press A when it locks on, then press A as fast as you can when the game tells you to. Click the MusashiGB window first, since the game takes the buttons

**From Hachi 0.7.0, the light is passed on with the same lengths and gaps as it was seen.** The meter and the number therefore depend on the kind of remote. Hotaru does not look at which remote or which button it is.
The window shows how the light is passed.

- **Just as it is seen**: Hachi 0.7.0 with a new enough MusashiGB
- **Stretched**: "Make it easy" is on, or Hachi or MusashiGB is old. Any remote fills the meter

Differences from a real Game Boy Color

- Hachi does not pass on how strong the light is. The working distance, and how distance changes the meter, are different
- Every remote is replayed with a 38 kHz blink, even if it uses another one
- A remote that lights up once per press (many air conditioners) does not advance while held. Press it again and again
- A remote whose first light is very short (some old audio and video remotes) may not work. Remotes that use radio instead of infrared cannot work

**If a remote does not work, please tell us its model name.** Without a remote, hold the R key in MusashiGB.


## Letter files from the KISS menu (0.9.0 or later)

A letter saved in KISS MAIL (the envelope) can be carried from the KISS menu of a real cartridge to the KISS menu inside MusashiGB. It needs **Hachi 0.8.0 or later**. It works only from the real console to MusashiGB.

1. On the real console, choose the letter in the KISS menu, then 送信 (Send) and A. Bring the infrared window close to Hachi
2. When the letter appears in the window, Hotaru has it
3. In MusashiGB, choose an empty slot in the KISS menu, then 受信 (Receive) and A
4. Press Give to MusashiGB in Hotaru

- **Back up the save of the real cartridge first.** By the game's own rules, sending a file changes the points and the count of transfers on the real cartridge, the same as sending it to a friend
- If it is cut off right at the end, the points may change although the file did not arrive
- **Only letters are carried.** Hachi refuses other files on the way
- The game does not take a file whose title it already has
- If you edit the letter in the window, it becomes an ordinary letter (give it with じゅしんする in KISS MAIL)
- The save of the game in MusashiGB changes at once. MusashiGB keeps a backup of the save from before

## Remote shower (0.9.0 or later)

**Robot Ponkottsu** (Japanese Robopon) has scenes where you shine a real remote control on the cartridge. Hotaru can pass that light to the game inside MusashiGB.

It needs **Hachi 0.7.0 or later** and **a MusashiGB that also passes a remote's light to the cartridge's infrared port**. With an older MusashiGB the window says it is passing the light, but the game does not react.

1. In Hotaru, choose the running Robot Ponkottsu
2. Bring the game to the screen that asks you to press a button of a remote
3. Point the remote at the **black part** of Hachi and **hold** a button for a while

- The light is passed on with the lengths and gaps as they were seen. That the result depends on the remote and the button is how the game works
- Hotaru does not look at which remote or which button it is. It does not store light or make it up
- A short press may not be enough. With a remote that lights up once per press (many air conditioners), press again and again
- The measured lengths change a little with the brightness. If the result differs from the real cartridge, change the angle or distance
- The R key does not work for the remote shower

## 5. What has been tested (2026-12-23)

- An original Game Boy with Robot Ponkottsu: one letter received and saved, with window 0.2.2 and Uno sketch 0.3.2. An earlier prototype sketch on the same circuit also succeeded once
- With window 0.4.0 and Uno sketch 0.4.0, a letter written in the window (katakana title, hiragana text) was sent to Robot Ponkottsu on an original Game Boy (once)
- With window 0.3.0, letters in English and hiragana were received and then given to Robot Ponkottsu running inside MusashiGB (Windows, twice)
- A letter with a title and eight lines was also sent to an original Game Boy, with every line break intact (window 0.4.0)
- A letter written in Robot Ponkottsu inside MusashiGB was taken into the window and sent on to an original Game Boy (window 0.5.0, Windows, once)
- December 24, 2026, window 0.5.3: automatic connection to the last port, and Cancel (Windows)
- The same day, with the Robot Ponkottsu cartridge in a **Game Boy Color**, a letter was sent and another received (window 0.5.3, once each, with Uno sketch 0.5.0)
- 0.5.4 only changes the guidance text and the width of the COM port list (no "Too bright" while every signal is being read)
- The same day, **Pokemon Pinball scores were exchanged between a Game Boy Color and MusashiGB** (window 0.6.1, Uno sketches 0.6.1 and 0.6.2, Windows). A record made in MusashiGB took 4th place on the real console. Held in the hand it failed several times; on a table, after adjusting the position, it worked on the second try
- December 25, 2026: **an alien was caught in Chee-Chai Alien inside MusashiGB with a real TV remote** (window 0.7.0, Uno sketch 0.6.3, Windows, once). Two short presses did not start it; holding the button did
- December 25, 2026: **four remotes of different kinds moved the meter** (window 0.8.0, Uno sketch 0.7.0, Windows): two for TVs, one for audio equipment, one for an air conditioner. Compared with a real Game Boy Color, the three that repeat while held gave similar numbers (10% against 9-23%, 49-50% against 51%, 47-48% against 40-42%; two tries each in MusashiGB, one to nine on the real console). The air conditioner remote depends on how fast you press, so it could not be compared
- With the same versions, a letter went there and back, and Pinball scores were exchanged (twice; the first took about 80 seconds)
- Not tested yet: old remotes with short light, remotes from other countries, working distance, failure rate, letters in other games, versions of Pinball from other regions, and an exchange that changes the Blue field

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
