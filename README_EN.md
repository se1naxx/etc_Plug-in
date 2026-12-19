**Notice (2026-12-19): Dumping with a GBxCart RW v1.3 (Chibi) and writing to Nintendo Power GB Memory cartridges (Muppi) have been checked on real hardware.**
**Use Chibi or MusashiDumper to dump, and Muppi to write. Dump and write only cartridges you own, for research, backup and play.**

# etc_Plug-in — official plugins for MusashiGB

Official plugins for [MusashiGB](https://github.com/se1naxx/MusashiGB) (MusashiGBProject), and a guide to writing your own.

日本語：[README.md](README.md)

## Plugins

| DLL | Name | What it does | Version |
|---|---|---|---|
| `cart_mbc7.dll` | Tilt control | Runs Kirby Tilt 'n' Tumble (MBC7, cartridge type `$22`) with its tilt sensor. Tilt a DualShock 4 to play | 1.0 |
| `cart_mmm01.dll` | Multi-game carts | Runs MMM01 carts such as Momotarou Collection 2 (cartridge types `$0B`-`$0D`) from their menu | 1.0 |
| `dumper_musashi.dll` | MusashiDumper (named `dumper_cheapdumperjp.dll` up to 1.4) | Uses the CheapDumperJP / MusashiRipper dumpers to read Game Boy / Color ROMs, saves and clocks (save restore needs firmware that supports it; with such firmware, restores to MBC7 and normal SRAM carts were verified on hardware; from 1.3 it also supports MusashiRipper; with MusashiRipper 1.0.0, dumps from ROM-only, MBC1M, MBC5, MBC30 (with clock), MBC7, TAMA5, HuC1, HuC3 and MMM01 carts were checked on hardware on 2026-12-07 to 11, restore not yet) | 2.0 |
| `filter_battery.dll` | Real battery | The battery drains as you play; at the end the screen fades out and a dark line flashes across (visual only; fast-forward drains it faster too). Drains on MusashiGB 0.8.7 or later (older versions just show the picture) | 1.2 |

`cart_mbc7.dll` and `dumper_musashi.dll` work with MusashiGB 0.8.3 or later; `filter_battery.dll` with 0.8.7 or later.

### Clocks when dumping with Chibi (v1.2.0a, for MusashiGB 0.9.0a)

| Cartridge | Clock |
|---|---|
| MBC3 (Pokemon Gold, Silver, Crystal and others) | The cartridge's time is copied together with the save (MusashiGB 0.9.0 or later) |
| HuC-3 (Robopon), TAMA5 (Tamagotchi 3) | **Needs MusashiGB 0.9.0a.** With 0.9.0a the cartridge's time is copied together with the save. With 0.9.0 it is not, and the clock starts from zero |

The HuC-3 clock answers slowly, so copying it takes a little time. If the clock does not answer, only the save is kept (reinsert the cartridge and try again).

## Installing

The release zip (`etc_Plug-in-v*.zip`) is under [Releases](../../releases).

1. Before extracting, right-click the zip → Properties → tick "Unblock" → OK.
2. Extract the zip.
3. Copy the `plugins` folder over your MusashiGB folder. Only DLLs with the same names are replaced; other files (`gb.dll`, your saves) stay.
4. Start MusashiGB. If Plugins → Plugin info lists `cart_mbc7.dll` and `dumper_musashi.dll`, you are done (delete an old `dumper_cheapdumperjp.dll` if it is still there).

See `README_etc_Plug-in_EN.txt` in the zip for details.

## Writing your own plugin

Start with [docs/PLUGIN_GUIDE_EN.md](docs/PLUGIN_GUIDE_EN.md). It covers cartridge (`cart_*.dll`), dumper (`dumper_*.dll`) and screen filter (`filter_*.dll`) plugins, with templates and samples.

## Building from source

With clang, lld and llvm-dlltool you can build without the Windows SDK (on Linux, macOS or Windows).

```
sh plugins/cart_mbc7/build.sh              # builds cart_mbc7.dll and runs its test (61 checks)
sh plugins/cart_mmm01/build.sh             # builds cart_mmm01.dll and runs its test (36 checks)
sh plugins/dumper_musashi/build.sh   # builds dumper_musashi.dll and runs its tests
sh plugins/filter_battery/build.sh         # builds filter_battery.dll (real battery) and runs its test (63 checks)
sh plugins/filter_lcd/build.sh             # screen filter sample (not distributed yet); runs its test (70 checks)
sh tools/make_release.sh 1.2       # makes dist/etc_Plug-in-v1.2.zip
```

The same source always produces byte-identical DLLs (`/Brepro`).

## License and requests

- **License:** MIT ([LICENSE](LICENSE)). Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
- **Misaki font:** Muppi draws its menu title images with glyphs from the Misaki font by Num Kadoma (free to use, modify and redistribute). See [CREDITS.md](CREDITS.md).
- **Request:** please do not use this software for harmful purposes. If you create a plugin, please include the MusashiGBProject credit.
- **ROMs:** no ROMs are included. Use ROMs dumped from cartridges you own.
- **The CheapDumperJP firmware** (the program inside the dumper) is not in this repository; it is licensed under GPL-3.0. This plugin only talks to the firmware over USB and contains none of its code.
- **Safety:** a plugin runs inside MusashiGB with the same rights as MusashiGB. Only install DLLs from sources you trust.
