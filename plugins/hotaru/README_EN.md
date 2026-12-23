# Hotaru manual

[日本語](README.md)

**Hotaru exchanges letters with a real Game Boy by infrared.**
It belongs to the MusashiGB family. The project is called **MusashiIR**; **Hotaru** is its nickname.

> This is a development version (window 0.4.0, Uno sketch 0.4.0). You need to build a small circuit yourself.
> No ROMs are included. All rights to the games belong to their respective owners.

![The Hotaru window with a letter (Japanese display)](images/window.png)

The window follows the language setting of MusashiGB. The picture shows the Japanese display:
つなぐ (Connect), 切る (Disconnect), 一覧を更新 (Refresh), つながり具合 (Connection), 聞く (Hearing), 届く (Reaching), 光 (Light), 手紙 (Letter), 保存... (Save...), 閉じる (Close). The message at the top, 手紙が届きました！, means "A letter has arrived!"

## What it can and cannot do

| It can | It cannot yet |
|---|---|
| Receive a KISS MAIL letter from a real Game Boy | Exchange files with the KISS menu |
| Send a letter you write in the window to a real Game Boy (since 0.4.0) | Talk to games that use another start mark, such as Pokémon Card GB |
| Save the letter as a text file | Use the infrared port of the Game Boy Color |
| Give the letter in the window to a game running inside MusashiGB (since 0.3.0) | |

The only game tested so far is **Robot Ponkottsu (Sun version, Japanese)**, on an original Game Boy (DMG).

## 1. What you need

![The parts (lot numbers and barcodes are blurred)](images/parts.jpg)

**Electronic parts**

| Part | Qty | What the author used |
|---|---|---|
| Arduino Uno R3 (a compatible board is fine) | 1 | A compatible board with a CH340C USB chip |
| USB cable for the Uno (one that carries data) | 1 | |
| Breadboard (30 rows) | 1 | EIC-801 |
| Phototransistor, 5 mm, 940 nm, black | 1 | L-51ROPT1D1 |
| Infrared LED, 5 mm, 940 nm | 1 | OSI5LA5113A |
| 10 kΩ resistor (brown, black, orange, gold) | 2 | 1/4 W |
| 100 Ω resistor (brown, black, brown, gold) | 3 | 1/4 W |
| Jumper wires, male to male | 8 | Any color |

The receiving part must be a **phototransistor with two legs**. A three-legged infrared remote receiver module will not work.

**Other things**

- A Windows PC
- The [Arduino IDE](https://www.arduino.cc/en/software), free software for writing the sketch to the Uno
- A MusashiGB version that lists Hotaru in the Plugins menu (newer than 0.9.0a). You can also try it without MusashiGB (see DEVELOPMENT.md)
- A real Game Boy and a cartridge with KISS MAIL. **Use ones you own**
- A TV remote, handy for checking that light is being seen

## 2. Build the circuit

**Keep the USB cable unplugged while you build.** Insert everything as shown below.

![Wiring picture](images/wiring_en.png)

**Easy mistakes**

- **The phototransistor and the LED go opposite ways.** The + side is the **short** leg of the phototransistor and the **long** leg of the LED
- The phototransistor goes in `f10` and `f11`. Its two legs must not touch
- Bend both round heads to face the same way

Here is the finished circuit. Your wire colors and routing can differ from the picture.

![The finished circuit](images/photo_wiring.jpg)

If you prefer a schematic:

![Schematic](images/schematic_en.png)

## 3. Write the sketch to the Uno

1. **If you have a cartridge dumper, unplug it from the PC**, so you cannot write to it by mistake
2. Connect the Uno by USB
3. Open `Hotaru_Uno.ino` in the `firmware/Hotaru_Uno` folder with the Arduino IDE
4. Choose "Arduino Uno" as the board and the Uno's COM number as the port
5. Press the arrow button (Upload)
6. **Close the Serial Monitor.** Hotaru cannot connect while it is open

If no port appears, you may need the CH340 driver.

## 4. Receive a letter

1. Put `tool_hotaru.dll` in the `plugins` folder of MusashiGB
2. Restart MusashiGB and open Hotaru from the Plugins menu
3. Choose the Uno's COM port and press Connect. "Waiting for a letter" means it is ready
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
The button only appears when Hotaru is opened from a MusashiGB version that supports it.

## 5. If it does not work

| What you see | What to check |
|---|---|
| Hotaru did not introduce itself | The COM number, and that `Hotaru_Uno.ino` is on the Uno |
| Cannot open COM | Close the Serial Monitor and any other program using the port |
| It keeps waiting and nothing changes | Press a button on a TV remote pointed at the black part. "Light seen" means the circuit works. If nothing appears, check the legs and wires |
| Light seen, but not a letter | Normal for a remote. For the game, change the angle or distance |
| This was not a KISS MAIL letter | Choose そうしんする (Send) inside KISS MAIL, not 送信 (Send) in the KISS menu |
| Stopped | Keep still and send again |
| The letter cannot use "…" | Kanji and some symbols do not exist in the game. Use kana, letters and digits |
| No Game Boy answered | Choose じゅしんする (Receive) in KISS MAIL, then press the button |
| This Uno sketch cannot send yet | Write the new `Hotaru_Uno.ino` to the Uno |
| The game is not waiting for a letter | Choose じゅしんする (Receive) in KISS MAIL, then press the button |
| MusashiGB could not take the letter | Close any open menu or dialog |

**The author had one leg in the wrong place too, and no light was seen.** This photo shows that moment.

![A leg in the wrong place](images/leg_out_en.jpg)

## 6. Safety

- Hotaru writes to the Uno **only when you press Send to GB**. It writes nothing until the device has identified itself as HOTARU and as able to send
- It disconnects after 6 seconds from any device that does not identify itself as HOTARU
- When opened from MusashiGB, it refuses the port MusashiGB remembers for your dumper. When opened without MusashiGB, it cannot know that port, so **do not choose your dumper's port**
- When receiving, it only sends the game the replies it needs. When sending, it hands over a letter only if the other side identifies itself as KISS-MAIL. The save data on a real cartridge has not yet been compared before and after sending, so **back up any save you care about first**
- Infrared light is invisible. Do not look closely into the LED while it is on
- Build and use it at your own risk

## 7. What has been tested (2026-12-23)

- An original Game Boy with Robot Ponkottsu: one letter received and saved, with window 0.2.2 and Uno sketch 0.3.2. An earlier prototype sketch on the same circuit also succeeded once
- With window 0.4.0 and Uno sketch 0.4.0, a letter written in the window (katakana title, hiragana text) was sent to Robot Ponkottsu on an original Game Boy (once)
- With window 0.3.0, letters in English and hiragana were received and then given to Robot Ponkottsu running inside MusashiGB (Windows, twice)
- Not tested yet: working distance, failure rate, the English display, other games, and the Game Boy Color

## Files

| File | Contents |
|---|---|
| `firmware/Hotaru_Uno` | The sketch for the Uno |
| `images` | Diagrams and photos |
| [DEVELOPMENT.md](DEVELOPMENT.md) | How it works, where the numbers come from, and how to build it (Japanese) |

## Credits

- Idea, circuit building, photos and choice of nickname: Rico (KuroiLoliko)
- Nickname suggested by: Muse
- Programs, diagrams and manual: Claude

Hotaru is a personal project. It is not affiliated with the makers of the games or the consoles.
