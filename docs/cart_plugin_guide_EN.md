# Writing a cartridge plugin (cart API v1)

From MusashiGB 0.8.1, cartridge types the core does not handle can run through a DLL in the
`plugins` folder (`cart_*.dll`). This guide explains how to write such a DLL.

日本語：[cart_plugin_guide.md](cart_plugin_guide.md)

- Contract (API): `include/emu_cart.h` (identical to MusashiGB's `sdk/emu_cart.h`)
- Template: `templates/cart_template/cart_template.c` (the smallest working example; copy and edit)
- Sample: `plugins/cart_mbc7/` (tilt control: MBC7 for Kirby Tilt 'n' Tumble, with an accelerometer and an EEPROM)

---

## 1. What a cartridge plugin can and cannot do

**Can**
- Cartridge bank switching (ROM and RAM)
- Battery-backed saves (any .sav layout)
- Parts that advance with time, such as clocks (`tick`)
- Input from MusashiGB (currently tilt only)
- Rumble (`rumble`)

**Cannot (v1)**
- Replace types the core handles itself (MBC1/2/3/5, TAMA5, HuC1, HuC3, ...).
  Built-in types always take priority.
- Touch the screen, sound or button input directly.
- Receive input other than tilt (for example camera images). New input kinds can be added later within v1.

---

## 2. Getting started

1. Copy the whole `templates/cart_template` folder.
2. Rename `cart_template.c` to `cart_<name>.c`.
   **The DLL name must start with `cart_` and be all lowercase.** MusashiGB loads only
   `plugins\cart_*.dll` as cartridge plugins (up to MusashiGB 0.8.4, a name with capitals is not loaded).
3. Set `CART_TYPE` to the value of the cartridge header byte `$0147` you want to run.
4. Edit the parts "1. どのカートか" (which cartridge) through "5. 表" (the table), in order.
5. Adapt the test (`cart_template_test.c`) to your cartridge and make it pass.
6. Build and put the DLL in MusashiGB's `plugins` folder.

---

## 3. Rules

| Rule | Why |
|---|---|
| **Keep no changing values in static or global variables.** Put everything in `ctx->state` (64 bytes) or `ctx->ram`. | Then it is saved in save states automatically. In link play one DLL serves two cores; state inside the DLL would mix them up. |
| **Do not use libc (memset, printf, ...) or Windows functions.** | Like the core, the DLL depends on nothing. Plain loops are enough. |
| **Use pointers in `ctx` only during the call.** Do not keep them. | On the next call they may point somewhere else. |
| **Define the state as a byte layout** (a struct of `uint8_t` only). | The layout stays the same across compilers, so save states stay compatible. |
| **Put a magic byte and a version number at the start of the state.** | You can tell an old state (still all zeros) or one saved by another version. |
| **Each type is handled by one DLL only.** | If two DLLs claim the same type, the first in file-name order wins. |

---

## 4. The functions

The core calls functions in the table when needed. All take an `EmuCartCtx *c`.

### Inside `c`

| Name | Contents |
|---|---|
| `state` | 64 bytes, saved in save states. Put every changing value here |
| `ram` / `ramCap` | The core's cartridge RAM (128 KiB). The source of the .sav; also in save states |
| `rom` / `romSize` | ROM data and size (rounded up to 16 KiB) |
| `nowSec` | Host time (seconds since 1970). Clock carts use it to add the time spent not playing |
| `setBanks(lo, hi)` | Choose the ROM offsets (in bytes) shown at `$0000-3FFF` and `$4000-7FFF` |
| `setDirty()` | Tell MusashiGB the save changed (MusashiGB writes the .sav every 3 seconds) |

The core reads ROM itself. The plugin only decides, with `setBanks`, which part is visible.
The visible offsets are part of the core's state, so the plugin need not remember them.

### Required

| Function | When it is called | What to do |
|---|---|---|
| `init(c, resetOnly)` | When a ROM is opened (0) and on reset (1) | Set the state to power-on values and choose the first banks with `setBanks`. Do not clear RAM on reset. The .sav is loaded after this |
| `write(c, a, v)` | Writes to `$0000-7FFF` | Cartridge registers such as bank switching |
| `ramRead(c, a)` | Reads from `$A000-BFFF` | Return RAM or a cartridge part's value; `$FF` if nothing |
| `ramWrite(c, a, v)` | Writes to `$A000-BFFF` | After writing RAM, call `setDirty()` |
| `sramSize(c)` | When the .sav size is needed | Size in bytes; 0 if there is no save |
| `sramSave(c, buf, max)` | When the .sav is written | Write into `buf` and return the size; 0 if `max` is too small |
| `sramLoad(c, buf, size)` | When the .sav is read | Restore from `buf`; 1 on success |

### Optional (put 0 in the table if not needed)

| Function | Contents |
|---|---|
| `ramPeek(c, a)` | For the debugger's memory view. Return the same value as `ramRead` **without changing anything**. Without it the debugger shows `$FF` |
| `tick(c, tcycles)` | Elapsed time in **normal-speed T-cycles** (4,194,304 per second), the same unit in double-speed mode. For clock carts |
| `input(c, kind, x, y)` | Input from MusashiGB. `EMU_CART_INPUT_TILT` is tilt in milli-g (0 = level; +x = right side down, +y = top edge away). Called once per frame |
| `rumble(c)` | Rumble state; 1 = on. MusashiGB rumbles the DS4 |

---

## 5. The table and the three exported functions

```c
static const EmuCartApi api = {
    EMU_CART_API_VERSION, sizeof(EmuCartApi),
    tInit, tWrite, tRamRead, tRamWrite, tSramSize, tSramSave, tSramLoad,
    tRamPeek, 0 /* tick */, 0 /* input */, 0 /* rumble */
};
EXPORT uint32_t cart_api_version(void) { return EMU_CART_API_VERSION; }
EXPORT int cart_handles(uint8_t cartType) { return cartType == CART_TYPE; }
EXPORT const EmuCartApi *cart_api(void) { return &api; }
```

- Write the first two table entries (API version and table size) exactly like this.
  MusashiGB uses them to recognise old or mismatched DLLs.
- `cart_handles` returns 1 for types it can handle. Handling several types is fine.

---

## 6. Building

Whatever the method, the key point is **not linking the C runtime**.

### Visual Studio

Open the "x64 Native Tools Command Prompt for VS" and run `build_msvc.bat`. It contains:

```
cl /nologo /O2 /GS- /W3 /c cart_template.c
link /nologo /DLL /NODEFAULTLIB /ENTRY:_DllMainCRTStartup /OUT:cart_template.dll cart_template.obj
```

- `/GS-` and `/NODEFAULTLIB` give a DLL without the C runtime.
- If the link reports `unresolved external symbol memset` (or `memcpy`), some code initialises or copies
  a large array or struct in one go. Rewrite it as a loop.

### MinGW-w64

`build_mingw.bat`:

```
gcc -O2 -shared -nostdlib -ffreestanding -fno-builtin -o cart_template.dll cart_template.c -Wl,-e,_DllMainCRTStartup
```

### Linux / macOS (clang + lld)

`build.sh` builds the Windows DLL and then runs the test.

---

## 7. Tests

`cart_template_test.c` is a small harness for trying the plugin **without MusashiGB**. It plays the core's part
(the 64-byte state, RAM, `setBanks`, `setDirty`) and reads and writes in the same order as a game.

```
cc -o cart_template_test cart_template_test.c
./cart_template_test
```

For your own cartridge, check at least:
- After a bank switch, the right bank is visible at `$4000-7FFF`
- RAM reads and writes work, and `setDirty` is called
- Saving the .sav and loading it back gives the same data
- **Saving the 64-byte state and restoring it puts the cartridge back in the same state** (save states)
- Reset (`init(c, 1)`) restores the registers and keeps RAM

---

## 8. Checking it in MusashiGB

Put the DLL in `plugins`, start MusashiGB, open a ROM and look at `logs\musashigb.log`.

| Log line | Meaning |
|---|---|
| `cart extension: cart_xxx.dll (API v1)` | Loaded |
| `cart: cart_xxx.dll attached for type $EE` | Used for this ROM |
| `cart extension error: cart_xxx.dll: no cart_api`, etc. | One of the three functions is not exported |
| `... API v2 (core is v1)` | API version mismatch |
| `cart: ... not attached for type $EE (core refused the table)` | The first two table entries are wrong, or a required function is missing |

If nothing is logged, check that the DLL name starts with a lowercase `cart_` and that it is in `plugins`.
Plugins → Plugin info → "Cartridge" also shows whether it loaded and whether the current game uses it.

---

## 9. Versioning

- `EMU_CART_API_VERSION` is the **API version**, separate from MusashiGB's version (0.8.1 and so on).
  As long as the API version stays 1, the same DLL keeps working with newer MusashiGB releases.
- Within v1, only optional functions **added at the end** of the table can appear. If the order or meaning
  changes, the API version becomes 2 and MusashiGB refuses older DLLs.
- When a new DLL is placed in an older MusashiGB, MusashiGB uses only the functions it knows.

---

## 10. Before you distribute

- **Do not include ROMs.**
- In your documentation, state the supported cartridge (the `$0147` value and the game name) and the required MusashiGB version.
- Documenting your .sav layout makes it easier to move saves to and from other emulators.
- **Safety:** a DLL is a program that runs directly inside MusashiGB. MusashiGB cannot check whether it is safe.
  Tell users to install DLLs only from authors they trust. Shipping the source helps them check.
- Include the **MusashiGBProject** credit in your documentation. If you used code from the template or samples,
  MIT requires you to keep the copyright notice and the license text.
