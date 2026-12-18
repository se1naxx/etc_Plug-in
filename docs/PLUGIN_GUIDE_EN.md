# Writing MusashiGB plugins (start here)

MusashiGB is an emulator you can extend with DLLs placed in its `plugins` folder.
This is the first document to read if you want to write a plugin.

日本語：[PLUGIN_GUIDE.md](PLUGIN_GUIDE.md)

---

## 1. Kinds of plugin

| Kind | File name | What it does | Contract (header) | How-to |
|---|---|---|---|---|
| Console | e.g. `gb.dll` | The console itself (CPU, video, audio) | `emu_plugin.h` (MusashiGB's sdk) | See MusashiGB's `src/core` |
| Cartridge | `cart_*.dll` | Cartridge types the core does not handle (carts with special hardware) | `include/emu_cart.h` | [cart_plugin_guide_EN.md](cart_plugin_guide_EN.md) |
| Dumper | `dumper_*.dll` | Talks to a cartridge dumper to read ROMs and saves | `include/dumper_plugin.h` | [dumper_plugin_guide_EN.md](dumper_plugin_guide_EN.md) |
| Screen filter | `filter_*.dll` | Changes how the screen looks (LCD grid, ghosting...). MusashiGB 0.8.6 or later | `include/filter_plugin.h` | [filter_plugin_guide_EN.md](filter_plugin_guide_EN.md) |

Console plugins are rarely written, so this guide focuses on cartridge, dumper and screen filter plugins.

- **Cartridge, dumper and filter plugins are recognised by the start of the file name:** `cart_` for cartridges, `dumper_` for dumpers, `filter_` for screen filters. **Use an all-lowercase file name** (for example `dumper_mydumper.dll`). Up to MusashiGB 0.8.4, a name with capitals such as `Dumper_My.DLL` is not loaded.
- **Any other DLL is loaded as a console plugin.** A cartridge, dumper or filter DLL with a different name will not load correctly.

## 2. Where to put it, and checking that it loaded

1. Put the DLL in the `plugins` folder next to `MusashiGB.exe`.
2. Start MusashiGB and open Plugins → Plugin info.
   - A loaded plugin is listed under "Cartridge" or "Dumper".
   - A DLL that was not loaded is listed under "Not loaded", with the reason.
3. More detail is in `logs\musashigb.log`.

When MusashiGB finds a DLL that does not fit (wrong version, missing functions, not a DLL at all), it **skips it without crashing**. Other plugins and features keep working.

## 3. Rules shared by every plugin

- **API version and table size.** Every contract has an API version (1 for all of them today) and a table size (`structSize`). MusashiGB uses the two to tell old and new DLLs apart. While a contract stays at v1, functions are only ever **added at the end** of the table. If the order or meaning changes, the version becomes 2.
- **Write plugins in C.** MusashiGB itself is written in Go. Loading a DLL built with Go puts two Go runtimes in one process, which is not supported.
- **Do not depend on the C runtime.** None of the sample DLLs use libc, so a DLL works on its own without any other files.
- **Do not do MusashiGB's job in the DLL.** Reading and writing files, backing up and verifying saves, checking ROM headers: MusashiGB does these. A DLL does only its own part.
- **Write the tests first.** Every sample has a test that runs without MusashiGB (against a fake core or a fake device).

## 4. Safety (for authors and for users)

A DLL runs inside MusashiGB with the same rights as MusashiGB. **MusashiGB has no way to check whether a DLL is safe.** A malicious DLL could read or send files on the computer.

- **Authors:** please do not use this software for harmful purposes. Publishing the source with your DLL makes it easier for users to check it.
- **Users:** only install DLLs from authors you trust. Comparing the DLL's md5 (or similar) with the value the author published is a good check.
- **MusashiGB 0.8.6 and later** refuse DLLs that import a network DLL (ws2_32, wininet, ...) before loading them. A DLL that looks functions up only at run time is not caught, so this is an extra safeguard; the real protection is still installing DLLs only from authors you trust.

## 5. Request and license

- **Request:** if you create a plugin, please include the **MusashiGBProject** credit in its documentation (for example "a plugin for MusashiGB (MusashiGBProject)").
- **License:** this repository (etc_Plug-in) is under the MIT License (Copyright (c) 2026 KuroiLoliko (MusashiGBProject)). If you copy code from the templates or samples, MIT requires you to keep the copyright notice and the license text.
- **Do not distribute ROMs.** Never ship commercial game ROMs with a plugin. For tests, use ROMs you made yourself or fake data.

## 6. What is in this repository

| Path | Contents |
|---|---|
| `include/` | The contract headers (identical to MusashiGB's `sdk`) |
| `plugins/cart_mbc7/` | Tilt control (MBC7, Kirby Tilt 'n' Tumble). The sample cartridge plugin |
| `plugins/dumper_musashi/` | MusashiDumper (ムサシダンパー): the dumper plugin for CheapDumperJP and MusashiRipper. The sample dumper plugin |
| `plugins/filter_lcd/` | LCD filter. The sample screen filter plugin |
| `templates/cart_template/` | Template for a cartridge plugin |
| `templates/dumper_template/` | Template for a dumper plugin |
| `templates/filter_template/` | Template for a screen filter plugin |
| `docs/` | This guide and the guide for each kind |

Fake plugins for testing MusashiGB itself (deliberately broken DLLs and so on) are in the MusashiGB repository under `src/host/testdata/dumper/`.
