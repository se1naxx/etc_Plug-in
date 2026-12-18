# Writing a screen filter plugin (filter plugin API v1)

From MusashiGB 0.8.6, DLLs in the `plugins` folder (`filter_*.dll`) can add filters that change how the screen looks.
This is a guide to writing your own.

日本語：[filter_plugin_guide.md](filter_plugin_guide.md)

- API: `include/filter_plugin.h`
- Template: `templates/filter_template/` (as built, it shows "見本：くっきり" and "見本：横じま" in the menu)
- Sample: `plugins/filter_lcd/` (LCD: grid, ghosting, shadow, five variants, frame history, two screens)

---

## 1. Who does what

**A filter only computes.** It is the safest kind of plugin.

| The DLL | MusashiGB |
|---|---|
| Draws each pixel as a k x k block (grid, scanlines, ghosting...) | Colors (DMG palette, Color correction) |
| Keeps previous frames (if it does its own ghosting) | Picks the scale k (from the window height, 2 to 8) |
| | Stretches the result to the window (GDI) |
| | Its own ghosting (ghost=), the menu, saving the setting |

- **Do not use:** files, network, threads, the registry or any OS function. The sample DLLs import nothing from Windows.
- **Do not color-correct:** the input is already colored; correcting again would apply it twice.
- MusashiGB 0.8.6 and later refuse DLLs that import a network DLL (ws2_32, wininet, ...). This check is only an extra safeguard.

## 2. Getting started

1. Copy `templates/filter_template`.
2. Rename the files to `filter_<name>.c`. **The DLL name must start with `filter_` and be all lowercase.**
3. Edit "1. 名前とできること" (name and capabilities) in `filter_template.c`.
4. Fill in the TODO in "2. 1 フレームを描く" (draw one frame).
5. Pass the test (`filter_template_test.c`), then build with `build.sh` (or `build_msvc.bat` / `build_mingw.bat`).
6. Put the DLL in MusashiGB's `plugins` folder. It is done when View -> Filter lists it as "name: variant".

## 3. FilterInfo

| Field | Meaning |
|---|---|
| `name` | Name shown in the menu (UTF-8) |
| `version` | Plugin version |
| `caps` | `FILTER_CAP_HISTORY` (keeps previous frames), `FILTER_CAP_NO_GHOST` (host ghosting off while in use), `FILTER_CAP_SMOOTH` (smooth final stretch) |
| `systems` | Screens it handles, e.g. `FILTER_SYS_BIT(FILTER_SYS_DMG)`. **0 means the DLL is not loaded.** Other screens grey it out in the menu |
| `scales` | Usable scales: bit k = k times (`0x1FC` = 2 to 8). Fixed 2x: `1u << 2` |
| `variants` | Variant names separated by `\n` (e.g. `"DMG\nPocket"`). `""` for one variant |

## 4. How it is called

1. **open**: when the screen type, size, scale and variant are known. If any of them changes, the host closes and reopens.
2. **apply**: every frame. Read `src` (`width x height`, `0x00RRGGBB`) and write **every pixel** of `dst` (`width*k x height*k`), with the top byte 0. Use `srcStride` / `dstStride` (pixels per row).
3. **reset** (optional): on reset, state load, ROM change and fast-forward toggle. Forget previous frames.
4. **close**: closes the session.

- **Link play:** two sessions are open (1P and 2P). Keep state per screen (the samples have two static slots).
- **Screen size:** DMG and Color are 160x144; Super Game Boy is 256x224 (the GB screen is at (48,40)).
- **Speed:** aim for under 2 ms per frame at 4x. It is called 60 times a second.
- **Failure:** if apply returns a negative value, the host closes the session and uses "none" for the rest of the play session.

## 5. Ghosting (using previous frames)

- Set `FILTER_CAP_HISTORY | FILTER_CAP_NO_GHOST` so the host's ghosting does not stack on yours.
- Keep the previous screen in memory set up at open; forget it on reset.
- Blend so that the result **always reaches the current color**. Rounding to nearest can stop one step short, so black never quite becomes black (`toward` in `filter_lcd.c` truncates toward zero).
- Strong ghosting blurs fast-scrolling games. Keep it light, or offer a "no ghosting" variant.

## 6. Testing

The template's test plays the host (open -> apply -> close). For your filter, check at least:

- every pixel is written and the top byte is 0 (even if the input's top byte is dirty)
- two screens work independently, a third is refused
- bad values (scale, stride, NULL) are refused
- with ghosting: it reaches the current color within a few frames, and reset forgets

Check the look with **images you draw yourself**, not game screens (see `PREVIEW=` in `filter_lcd_test.c`).

## 7. Requests

- Include the **MusashiGBProject** credit in your documentation.
- Do not copy filter code from other emulators (it is often GPL). Read the published ideas and write your own.
