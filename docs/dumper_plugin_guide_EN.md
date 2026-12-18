# Writing a dumper plugin (dumper plugin API v1)

From MusashiGB 0.8.3, a DLL in the `plugins` folder (`dumper_*.dll`) can drive a cartridge dumper.
This guide explains how to write one for your own dumper.

日本語：[dumper_plugin_guide.md](dumper_plugin_guide.md)

- Contract (API): `include/dumper_plugin.h`
- Template: `templates/dumper_template/` (as built, a minimal DLL that loads and shows in the menu)
- Sample: `plugins/dumper_musashi/` (CheapDumperJP: COM port, timeouts, cancel, MBC6/MBC7, restore retries)

---

## 1. Division of work: the DLL and MusashiGB

This is the most important rule. **The DLL only talks to the device and returns raw bytes.**

| The DLL | MusashiGB |
|---|---|
| Opens and closes the device (COM port, USB) | The menu and window for choosing a dumper, the port list |
| Sends commands and receives the bytes that come back | Checks that the ROM header is valid, checks sizes |
| Reports timeouts, cancellation and failures | Names and writes the ROM and .sav files (on the main thread) |
| Reports progress | Save lock, backup before restoring (.sav.bak), read-back and compare after restoring (.verify) |
| | Clears unused clock bits and builds the .sav trailer |

Because MusashiGB does all of this, **a plugin author never has to write save protection**. In turn, the DLL must not write files or alter the data.

## 2. Getting started

1. Copy the whole `templates/dumper_template` folder.
2. Rename `dumper_template.c` to `dumper_<name>.c`. **The DLL name must start with `dumper_` and be all lowercase.**
3. In "1. 名前とできること" (name and capabilities), set the name, version, supported systems (`systems`) and capabilities (`caps`).
4. Fill in the TODOs in "2. 機械と話す部分" (the device part): `dev_open`, `dev_close`, `dev_read_rom`, `dev_read_save`.
5. If your device can also read a clock or restore saves, write `dumpClock` / `restoreSave` and add them to the table and to `caps`.
6. Adapt the test to your device and make it pass (section 5).
7. Build and put the DLL in MusashiGB's `plugins` folder.

## 3. The functions

The DLL exports three functions.

```c
uint32_t          dumper_api_version(void);   /* returns DUMPER_API_VERSION (1) */
const DumperInfo *dumper_info(void);          /* name, version, capabilities, systems */
const DumperApi  *dumper_api(void);           /* the function table */
```

### DumperInfo

| Field | Meaning |
|---|---|
| `apiVersion` / `structSize` | `DUMPER_API_VERSION` and `sizeof(DumperInfo)`. Write them as they are |
| `name` | Name shown in the menu (UTF-8). MusashiGB adds "(plugin)" |
| `version` | Plugin version |
| `caps` | Capabilities: `ROM`, `SAVE`, `CLOCK`, `RESTORE`, `PORT` (needs a port). Missing ones get no button |
| `systems` | Supported systems, comma-separated, with the same names as console plugins (e.g. `"gb,gbc"`, `"md"`). The menu item is enabled only when it matches the current system (greyed out otherwise) |

### Table functions (DumperApi)

All return 0 on success or a negative `DUMPER_E_*` on failure. **Before failing, send the reason as one line with `host->log`.** MusashiGB shows the last log line before the failure as the error message.

| Function | What it does |
|---|---|
| `open(host, port, &session)` | Opens the device and waits until it is ready (e.g. an Arduino reset). `port` is NULL without `PORT` |
| `close(session)` | Closes. Must always return, even for NULL or a second call |
| `dumpRom(session, host, cart, buf, cap, &size)` | Reads the ROM. `cart->header` is NULL (not known yet) |
| `dumpSave(session, host, cart, buf, cap, &size)` | Reads the save. `cart->saveSize` is the size MusashiGB derived from the header (a hint) |
| `dumpClock(session, host, cart, buf, cap, &size)` | Reads the cartridge clock (optional). Format depends on the system; 5 bytes for gb MBC3 |
| `restoreSave(session, host, cart, data, size, &written)` | Writes a save back (optional). `written` is the size actually written |

MusashiGB keeps the device open and calls several functions in a row:
- Save: `open` → `dumpSave` → (with a clock) `dumpClock` → `close`
- Restore: `open` → `dumpSave` (backup) → `restoreSave` → `dumpSave` (verify) → `close`

### DumperCart (cartridge information from MusashiGB)

| Field | Meaning |
|---|---|
| `system` | One of your `systems`. For any other system, return `DUMPER_E_UNSUPPORTED` **without sending anything to the device** |
| `header` / `headerSize` | Start of the loaded game's ROM. 0x150 bytes for gb/gbc. NULL for a ROM dump |
| `saveSize` | Expected save size. 0 means no save |

Check `structSize` before reading a field (the template's `cart_ok`, `cart_header` and `cart_save_size` do this for you).

### Error codes

| Value | When |
|---|---|
| `DUMPER_E_NO_DEVICE` | The port cannot be opened, or the device does not answer |
| `DUMPER_E_NO_CART` | No cartridge, or it cannot be read |
| `DUMPER_E_NO_SAVE` | This cartridge has no save |
| `DUMPER_E_CANCELLED` | Stopped because `host->cancelled` returned 1 |
| `DUMPER_E_TIMEOUT` | The device did not answer in time |
| `DUMPER_E_TOO_SMALL` | MusashiGB's buffer is too small. Put the needed size in `*size` |
| `DUMPER_E_DEVICE` | Any other device-side failure |
| `DUMPER_E_UNSUPPORTED` | Not possible for this system or cartridge |

## 4. Rules

| Rule | Why |
|---|---|
| **The DLL owns its timeouts.** Even if the device goes silent, return within a fixed time | If the DLL never returns, MusashiGB's dump window cannot close |
| **In long operations, check `host->cancelled` regularly.** On 1, stop the device and return `DUMPER_E_CANCELLED` | So the Cancel button works. About every 50 ms |
| **Use the three `host` callbacks only while MusashiGB is calling you.** Do not keep them or call them from another thread | MusashiGB calls the DLL on a background thread, and the callbacks run on that thread |
| **MusashiGB copies the string passed to `log` immediately.** The DLL may discard it afterwards | — |
| **Write data into MusashiGB's `buf`.** Do not allocate and return memory | If it is too small, return `DUMPER_E_TOO_SMALL` with the needed size |
| **One open session at a time.** Refuse a second `open` | One static state is enough; no allocation needed |
| **Do not write files.** MusashiGB writes the ROM, .sav and log files | Save protection lives in one place, in MusashiGB |
| **OS functions are fine** (COM ports, etc.), but do not depend on libc | So the DLL works on its own without other files |

## 5. Tests

Much of a dumper plugin cannot be tried without the device, so **test against a fake device**.

- **Sample:** `plugins/dumper_musashi/cdj_test.c` (82 checks). The device code is split into transport (port reads and writes) and protocol (packets, flow, timeouts); on Linux a fake CheapDumperJP sits on the other end of a socketpair. Only the COM port layer differs from what runs on Windows.
- **At minimum, check:**
  - Success (ROM and save; progress reaches the end)
  - A silent device (`DUMPER_E_NO_DEVICE` / `DUMPER_E_TIMEOUT`, returning within the fixed time)
  - Cancel (returns quickly and tells the device to stop)
  - A device error (the reason is the last log line)
  - A buffer that is too small (`DUMPER_E_TOO_SMALL` and the needed size)
  - An unsupported system (nothing is sent to the device)
  - Several calls on one open session (backup → restore → verify)
- **Break it on purpose:** once the tests pass, break one spot in the code and check that a test fails. If none fails, that test is not checking anything.
- **The MusashiGB side:** the MusashiGB repository has fake plugins for testing MusashiGB itself under `src/host/testdata/dumper/` (wrong version, short table, missing exports, not a DLL, and so on).

## 6. Building

The key point is not linking the C runtime.

- **Linux / macOS (clang + lld):** `build.sh` builds the Windows DLL and runs the test.
- **Visual Studio:** run `build_msvc.bat` from the "x64 Native Tools Command Prompt for VS".
- **MinGW-w64:** `build_mingw.bat`.

If you use OS functions (`CreateFileW` and so on), link `kernel32.lib` with Visual Studio or MinGW. With clang + lld and no Windows SDK, you can make an import library with `llvm-dlltool` from a .def listing only the functions you use, as the sample's `kernel32_min.def` does.

## 7. Checking it in MusashiGB

Put the DLL in `plugins` and start MusashiGB.

| Where | When it loaded |
|---|---|
| `logs\musashigb.log` | `dumper plugin: <name> <version> (API v1)` |
| Plugins → Plugin info | Listed under "Dumper" with its systems |
| The "Dump ROM" menu | `<name> (plugin)...` appears (greyed out when `systems` does not match the current system) |

If it did not load, the reason is shown under "Not loaded" in Plugin info and in the log. Common reasons:
- One of the three functions is not exported
- `apiVersion` is not 1
- `DumperInfo` has no `systems` (an old draft layout)
- The name does not start with `dumper_`, or contains capitals

## 8. Before you distribute

- **Do not include ROMs.** Test data must be something you made yourself.
- **In your documentation, state:** the supported dumper (and firmware version), the supported systems, the required MusashiGB version, and the **MusashiGBProject** credit.
- **Mind the license of the dumper's firmware.** For example, CheapDumperJP's firmware is GPL-3.0. A DLL that only talks to the firmware over the wire is not affected, but if you copy firmware code into the DLL or ship patches to the firmware, you must follow that license.
- **Safety:** a DLL runs inside MusashiGB with the same rights as MusashiGB. Publish the source and the DLL's md5 so users can check it.
