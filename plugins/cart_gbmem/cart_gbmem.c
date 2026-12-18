/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * cart_gbmem.c -- GB Memory Cartridge (G-MMC1, Nintendo Power) for MusashiGB (cart API v1 +
 * the 2026-12-11 additions: cart_handles_rom, wantReset, setMap, romRead).
 *
 * Sources: the menu's own routines in Riko's dump (bank 0 $0DDF-$0E36 read every block's header
 * with the whole flash shown, $130E-$1334 / $1366-$1397 switch to a game, $1536-$15B0 is the hidden
 * GBMC check), public write-ups of the cartridge, and Riko's hardware dumps (2026-12-11).
 *
 * The cartridge: 1 MiB flash (8 blocks of 128 KiB) and 128 KiB SRAM behind a MegaChips MX15002
 * ("G-MMC1"). A hidden 256-byte "map" in the flash says, for each entry, which MBC to act as and
 * where the ROM and RAM of that entry start. At power-on the chip loads entry 0 (the menu).
 *   Map entry n = bytes 3n..3n+2:
 *     byte 0  bits 7-5 MBC (0 none, 1 MBC1, 2 MBC2, 3 MBC3, 4 MBC5-ish, 5 MBC5)
 *             bits 4-2 ROM size (0 32K, 1 64K, 2 128K, 3 256K, 4 512K, 5 1M, 7 16K)
 *             bits 1-0 RAM size, low bits (0 none, 1 2K, 2 8K, 3 32K; 4 64K / 5 128K need bit 2,
 *                      taken from byte 1 bit 7 -- ★ unverified until a real map is read)
 *     byte 1  bits 5-0 ROM offset in 32 KiB steps
 *     byte 2  bits 5-0 RAM offset in 2 KiB steps
 *   The menu is A8 00 00: MBC5, 128 KiB at 0, no RAM (the GBMC check compares exactly this).
 * The command window $0120-$013F: writes are latched; writing $A5 to $013F runs the command in
 * $0120. Reads show the window only while it is open (otherwise the flash).
 *   09 (with $0121 = AA, $0122 = 55)  open the window
 *   04  show the whole flash and SRAM (MBC5-like), MBC registers backed up and reset
 *   05  back to the selected entry, MBC registers restored
 *   08  close the window          10 / 11  MBC registers off / on
 *   80-BF  switch to entry (low 6 bits) and reset the Game Boy     C0-FF  switch without reset
 *   02 03 0A 0F (write protect, flash writes): accepted and ignored -- this cart is read-only here.
 * Writes in $0000-$1FFF (the window included) also reach the MBC (RAM enable).
 *
 * Without <ROM>.map the map is rebuilt from the menu's own list at flash $1C000 + $200 * n
 * (n = 0..7: entry number, first block, block count) and each game's own header (MBC type, ROM
 * and RAM size); RAM offsets are then laid out in list order. The host logs that it is a guess.
 *
 * No state outside ctx: everything lives in ctx->state (64 bytes) and ctx->ram (the 128 KiB SRAM).
 * No libc, no OS calls, no imports.
 */
#include "emu_cart.h"

#if defined(_WIN32)
#define EXPORT __declspec(dllexport)
int __stdcall _DllMainCRTStartup(void *h, unsigned r, void *p) { (void)h; (void)r; (void)p; return 1; }
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#define GM_MAGIC 0x47   /* 'G' */
#define GM_VERSION 1
#define GM_ENTRIES 8    /* the menu and up to 7 games */
#define GM_FLASH 0x100000u
#define GM_SRAM 0x20000u

/* flags */
#define F_OPEN   0x01   /* command window open */
#define F_ALL    0x02   /* whole flash shown (command 04) */
#define F_MBCOFF 0x04   /* MBC registers off (command 10) */
#define F_RAMEN  0x08   /* RAM enabled ($0000 = 0A) */
#define F_RESET  0x10   /* reset asked by the last write (80-BF) */
#define F_MAPSET 0x20   /* the map came from <ROM>.map, not a guess */
#define F_MAPOK  0x40   /* map[] is filled (guess or real) */

/* ctx->state layout: bytes only */
typedef struct {
    uint8_t magic, version;
    uint8_t flags;
    uint8_t entry;                 /* selected map entry */
    uint8_t latch[8];              /* $0120-$0127 as written */
    uint8_t romLo, romHi, ramBank, mode;      /* MBC registers */
    uint8_t bRomLo, bRomHi, bRamBank, bMode;  /* backup for 04 / 05 */
    uint8_t wp;                    /* $0121 bits 1-0 (write protect steps), kept for reads */
    uint8_t map[GM_ENTRIES * 3];   /* entries 0-7 */
    uint8_t pad[64 - 21 - GM_ENTRIES * 3];
} GMState;
typedef char gm_state_fits[sizeof(GMState) == EMU_CART_STATE_SIZE ? 1 : -1];
#define S (*(GMState *)c->state)

static void gmClear(uint8_t *p, int n) { for (int i = 0; i < n; i++) p[i] = 0; }

/* ------------------------------------------------------------------ map */

static uint32_t romSizeOf(uint8_t code) { return code == 7 ? 0x4000u : (code <= 5 ? 0x8000u << code : 0x8000u); }
static uint32_t ramSizeOf(uint8_t code) {
    static const uint32_t s[8] = { 0, 0x800, 0x2000, 0x8000, 0x10000, 0x20000, 0, 0 };
    return s[code & 7];
}
typedef struct { uint8_t mbc, romCode, ramCode; uint32_t romOff, romSize, ramOff, ramSize; } Entry;

static Entry decode(const uint8_t *e) {
    Entry r;
    r.mbc = (uint8_t)(e[0] >> 5);
    r.romCode = (uint8_t)((e[0] >> 2) & 7);
    r.ramCode = (uint8_t)((e[0] & 3) | ((e[1] >> 7) << 2));
    r.romOff = (uint32_t)(e[1] & 0x3F) * 0x8000u;
    r.romSize = romSizeOf(r.romCode);
    r.ramOff = (uint32_t)(e[2] & 0x3F) * 0x800u;
    r.ramSize = ramSizeOf(r.ramCode);
    return r;
}
static void encode(uint8_t *e, uint8_t mbc, uint8_t romCode, uint8_t ramCode, uint32_t romOff, uint32_t ramOff) {
    e[0] = (uint8_t)((mbc << 5) | ((romCode & 7) << 2) | (ramCode & 3));
    e[1] = (uint8_t)(((romOff / 0x8000u) & 0x3F) | ((ramCode >> 2) & 1) << 7);
    e[2] = (uint8_t)((ramOff / 0x800u) & 0x3F);
}

/* the game's own header -> G-MMC1 MBC number (0 none, 1 MBC1, 2 MBC2, 3 MBC3, 5 MBC5) */
static uint8_t mbcOfType(uint8_t t) {
    if (t >= 0x01 && t <= 0x03) return 1;
    if (t == 0x05 || t == 0x06) return 2;
    if (t >= 0x0F && t <= 0x13) return 3;
    if (t >= 0x19 && t <= 0x1E) return 5;
    return 0;
}
static uint8_t romCodeOf(uint32_t bytes) {
    if (bytes <= 0x4000u) return 7;
    uint8_t code = 0;
    while (code < 5 && (0x8000u << code) < bytes) code++;
    return code;
}
static uint8_t ramCodeOfHeader(uint8_t c, uint8_t mbc) {
    if (mbc == 2) return 1;                      /* MBC2: 512 x 4 bits inside 2 KiB */
    switch (c) { case 1: return 1; case 2: return 2; case 3: return 3; case 4: return 5; case 5: return 4; default: return 0; }
}

/* rebuild the map from the menu's list (flash $1C000 + $200 * n) and each game's header */
static void guessMap(EmuCartCtx *c) {
    gmClear(S.map, sizeof S.map);
    encode(&S.map[0], 5, 2, 0, 0, 0);           /* the menu: A8 00 00 */
    uint32_t ramNext = 0;
    for (int n = 1; n < GM_ENTRIES; n++) {
        uint32_t d = 0x1C000u + 0x200u * (uint32_t)n;
        if (d + 8 > c->romSize) break;
        const uint8_t *e = c->rom + d;
        uint8_t first = e[1], count = e[3];
        if (e[0] != n || first == 0 || first > 7 || count == 0 || first + count > 8) continue;
        uint32_t base = (uint32_t)first * 0x20000u, size = (uint32_t)count * 0x20000u;
        if (base + 0x150 > c->romSize) continue;
        const uint8_t *h = c->rom + base;
        uint8_t mbc = mbcOfType(h[0x147]);
        uint32_t gsize = h[0x148] <= 8 ? 0x8000u << h[0x148] : size;
        if (gsize > size) gsize = size;
        uint8_t ramCode = ramCodeOfHeader(h[0x149], mbc);
        uint32_t rs = ramSizeOf(ramCode);
        if (rs && ramNext % rs) ramNext += rs - ramNext % rs;   /* keep each save aligned to its size */
        if (ramNext + rs > GM_SRAM) { ramCode = 0; rs = 0; }
        encode(&S.map[n * 3], mbc, romCodeOf(gsize), ramCode, base, ramNext);
        ramNext += rs;
    }
    S.flags = (uint8_t)((S.flags & ~F_MAPSET) | F_MAPOK);
}

/* ------------------------------------------------------------------ banks */

static void update(EmuCartCtx *c) {
    uint32_t nb = c->romSize >> 14; if (!nb) nb = 1;
    uint32_t lo, hi;
    if (S.flags & F_ALL) {                       /* MBC5-like over the whole flash */
        uint32_t b = S.romLo & 0x3F; if (!b) b = 1;
        lo = 0; hi = b;
    } else {
        Entry e = decode(&S.map[S.entry * 3]);
        uint32_t banks = e.romSize >> 14; if (!banks) banks = 1;
        uint32_t base = e.romOff >> 14, b = 1, b0 = 0;
        switch (e.mbc) {
        case 0: b = 1; break;
        case 1: {
            uint32_t low = S.romLo & 0x1F; if (!low) low = 1;
            b = (uint32_t)(S.romHi & 3) << 5 | low;
            b0 = S.mode ? (uint32_t)(S.romHi & 3) << 5 : 0;
            break;
        }
        case 2: b = S.romLo & 0x0F; if (!b) b = 1; break;
        case 3: b = S.romLo & 0x7F; if (!b) b = 1; break;
        default: b = (uint32_t)(S.romHi & 1) << 8 | S.romLo; break;   /* MBC5 (and 4: MBC5-like) */
        }
        lo = base + b0 % banks;
        hi = base + b % banks;
    }
    c->setBanks((lo % nb) << 14, (hi % nb) << 14);
}

static void mbcReset(EmuCartCtx *c) { S.romLo = 1; S.romHi = 0; S.ramBank = 0; S.mode = 0; S.flags &= (uint8_t)~F_RAMEN; }

static void powerOn(EmuCartCtx *c) {
    uint8_t keepMap[GM_ENTRIES * 3]; uint8_t mapFlags = 0;
    if (S.magic == GM_MAGIC && S.version == GM_VERSION && (S.flags & F_MAPOK)) {
        for (int i = 0; i < GM_ENTRIES * 3; i++) keepMap[i] = S.map[i];
        mapFlags = S.flags & (F_MAPOK | F_MAPSET);
    }
    gmClear(c->state, EMU_CART_STATE_SIZE);
    S.magic = GM_MAGIC; S.version = GM_VERSION;
    if (mapFlags) { for (int i = 0; i < GM_ENTRIES * 3; i++) S.map[i] = keepMap[i]; S.flags = mapFlags; }
    else guessMap(c);
    S.entry = 0;
    mbcReset(c);
    update(c);
}

/* a state from before this extension (all zero) or another version: start from power-on */
static void fix(EmuCartCtx *c) { if (S.magic != GM_MAGIC || S.version != GM_VERSION) powerOn(c); }

/* ROM load (0): power-on. Reset (1): after our own reset request the chip keeps the selected entry
   (the Game Boy restarts at $0100 into that game); a user reset arrives with a cleared state and
   becomes a power-on (menu). */
static void gmInit(EmuCartCtx *c, int resetOnly) {
    if (resetOnly && S.magic == GM_MAGIC && S.version == GM_VERSION) {
        S.flags &= (uint8_t)~(F_RESET | F_OPEN | F_ALL | F_MBCOFF);
        mbcReset(c);
        update(c);
        return;
    }
    powerOn(c);
}

static void command(EmuCartCtx *c, uint8_t cmd) {
    if (cmd == 0x09) { if (S.latch[1] == 0xAA && S.latch[2] == 0x55) S.flags |= F_OPEN; return; }
    if (!(S.flags & F_OPEN)) return;
    if (cmd == 0x04) {
        if (!(S.flags & F_ALL)) { S.bRomLo = S.romLo; S.bRomHi = S.romHi; S.bRamBank = S.ramBank; S.bMode = S.mode; }
        S.flags |= F_ALL; mbcReset(c);
    } else if (cmd == 0x05) {
        S.flags &= (uint8_t)~F_ALL;
        S.romLo = S.bRomLo; S.romHi = S.bRomHi; S.ramBank = S.bRamBank; S.mode = S.bMode;
    } else if (cmd == 0x08) S.flags &= (uint8_t)~F_OPEN;
    else if (cmd == 0x10) S.flags |= F_MBCOFF;
    else if (cmd == 0x11) S.flags &= (uint8_t)~F_MBCOFF;
    else if (cmd == 0x0A) { if (S.latch[5] == 0x62 && S.latch[6] == 0x04) S.wp |= 1; }
    else if (cmd == 0x02) { if (S.wp & 1) S.wp |= 2; }
    else if (cmd == 0x03) { if (S.wp & 1) S.wp &= (uint8_t)~2; }
    else if (cmd >= 0x80) {
        S.entry = (uint8_t)(cmd & 0x3F);
        if (S.entry >= GM_ENTRIES) S.entry = 0;   /* ★ entries past 7 are not kept here: fall back to the menu */
        S.flags &= (uint8_t)~(F_ALL | F_OPEN);    /* the game must see its own header at $0120-$013F */
        mbcReset(c);
        if (cmd < 0xC0) S.flags |= F_RESET;
    }
    /* 0x0F (write one flash byte) and anything else: nothing -- the flash is read-only here */
}

static void gmWrite(EmuCartCtx *c, uint16_t a, uint8_t v) {
    fix(c);
    if (a >= 0x0120 && a <= 0x013F) {
        if (a < 0x0128) S.latch[a - 0x0120] = v;
        if (a == 0x013F && v == 0xA5) command(c, S.latch[0]);
    }
    if (!(S.flags & F_MBCOFF)) {
        uint8_t mbc = (S.flags & F_ALL) ? 5 : decode(&S.map[S.entry * 3]).mbc;
        if (mbc == 2) {
            if (a < 0x4000) {
                if (a & 0x0100) S.romLo = v & 0x0F;   /* address bit 8 picks the register (Pan Docs) */
                else S.flags = (uint8_t)((S.flags & ~F_RAMEN) | ((v & 0x0F) == 0x0A ? F_RAMEN : 0));
            }
        } else if (a < 0x2000) {
            uint8_t on = (S.flags & F_ALL) || mbc == 5 ? v == 0x0A : (v & 0x0F) == 0x0A;
            S.flags = (uint8_t)((S.flags & ~F_RAMEN) | (on ? F_RAMEN : 0));
        } else if (a < 0x4000) {
            if (mbc == 5 && !(S.flags & F_ALL) && a >= 0x3000) S.romHi = v & 1;
            else if (mbc == 1) S.romLo = v & 0x1F;
            else S.romLo = v;
        } else if (a < 0x6000) {
            if (mbc == 1) S.romHi = v & 3;
            S.ramBank = v;
        } else if (mbc == 1) S.mode = v & 1;
    }
    update(c);
}

/* ------------------------------------------------------------------ RAM */

/* SRAM offset for $A000-BFFF, or -1 when nothing answers (open bus) */
static int32_t ramOff(EmuCartCtx *c, uint16_t a) {
    if (!(S.flags & F_RAMEN)) return -1;
    if (S.flags & F_ALL) return (int32_t)(((uint32_t)(S.ramBank & 0x0F) << 13 | (a & 0x1FFF)) % GM_SRAM);
    Entry e = decode(&S.map[S.entry * 3]);
    if (!e.ramSize) return -1;
    uint32_t bank = 0;
    if (e.mbc == 2) return (int32_t)((e.ramOff + (a & 0x1FF)) % GM_SRAM);
    if (e.mbc == 1) bank = S.mode ? (S.ramBank & 3) : 0;
    else if (e.mbc == 3) { if ((S.ramBank & 0x0F) >= 8) return -1; bank = S.ramBank & 3; }   /* no clock on G-MMC1 */
    else if (e.mbc >= 4) bank = S.ramBank & 0x0F;
    return (int32_t)((e.ramOff + ((bank << 13 | (a & 0x1FFF)) % e.ramSize)) % GM_SRAM);
}
static uint8_t gmRamRead(EmuCartCtx *c, uint16_t a) {
    fix(c);
    int32_t o = ramOff(c, a);
    if (o < 0) return 0xFF;
    if (!(S.flags & F_ALL) && decode(&S.map[S.entry * 3]).mbc == 2) return (uint8_t)(0xF0 | c->ram[o]);
    return c->ram[o];
}
static uint8_t gmRamPeek(EmuCartCtx *c, uint16_t a) {
    if (S.magic != GM_MAGIC) return 0xFF;
    int32_t o = ramOff(c, a);
    return o < 0 ? 0xFF : c->ram[o];
}
static void gmRamWrite(EmuCartCtx *c, uint16_t a, uint8_t v) {
    fix(c);
    int32_t o = ramOff(c, a);
    if (o < 0) return;
    if (!(S.flags & F_ALL) && decode(&S.map[S.entry * 3]).mbc == 2) v &= 0x0F;
    if (c->ram[o] != v) { c->ram[o] = v; c->setDirty(); }
}

/* the .sav is the whole 128 KiB SRAM, the same bytes the dumper reads */
static uint32_t gmSramSize(EmuCartCtx *c) { (void)c; return GM_SRAM; }
static uint32_t gmSramSave(EmuCartCtx *c, uint8_t *buf, uint32_t max) {
    if (max < GM_SRAM || c->ramCap < GM_SRAM) return 0;
    for (uint32_t i = 0; i < GM_SRAM; i++) buf[i] = c->ram[i];
    return GM_SRAM;
}
static int gmSramLoad(EmuCartCtx *c, const uint8_t *buf, uint32_t size) {
    if (size < GM_SRAM || c->ramCap < GM_SRAM) return 0;
    for (uint32_t i = 0; i < GM_SRAM; i++) c->ram[i] = buf[i];
    return 1;
}

/* ------------------------------------------------------------------ the 2026-12-11 additions */

static int gmWantReset(EmuCartCtx *c) {
    if (S.magic != GM_MAGIC || !(S.flags & F_RESET)) return 0;
    S.flags &= (uint8_t)~F_RESET;                /* once per request */
    return 1;
}

/* <ROM>.map: the raw 256-byte hidden sector. Byte $7F must be 0 for a valid map (as on the chip);
   otherwise keep the guess. Only entries 0-7 are kept. */
static void gmSetMap(EmuCartCtx *c, const uint8_t *map, uint32_t n) {
    fix(c);
    if (!map || n < GM_ENTRIES * 3) return;
    if (n > 0x7F && map[0x7F] != 0x00) return;
    for (int i = 0; i < GM_ENTRIES * 3; i++) S.map[i] = map[i];
    S.flags |= F_MAPSET | F_MAPOK;
    update(c);
}

/* the command window, while open. Pure: reads state only. */
static int gmRomRead(EmuCartCtx *c, uint16_t a) {
    if (S.magic != GM_MAGIC || !(S.flags & F_OPEN) || a < 0x0120 || a > 0x013F) return -1;
    switch (a) {
    case 0x0120: return 0x21;
    case 0x0121: return (int)(((S.entry & 0x3F) << 2) | (S.wp & 3));
    case 0x0122: case 0x0123: case 0x0124: {
        if (S.flags & F_ALL) { static const uint8_t all[3] = { 0x9A, 0x80, 0x00 }; return all[a - 0x0122]; }
        return S.map[S.entry * 3 + (a - 0x0122)];
    }
    case 0x0125: return 0x87;
    case 0x0126: return 0x78;
    case 0x0127: return 0x5A;
    case 0x013F: return 0xA5;
    default:     return 0x00;
    }
}

static const EmuCartApi gmApi = {
    EMU_CART_API_VERSION, sizeof(EmuCartApi),
    gmInit, gmWrite, gmRamRead, gmRamWrite, gmSramSize, gmSramSave, gmSramLoad,
    gmRamPeek, 0 /* tick */, 0 /* input */, 0 /* rumble */,
    gmWantReset, gmSetMap, gmRomRead
};

EXPORT uint32_t cart_api_version(void) { return EMU_CART_API_VERSION; }
EXPORT int cart_handles(uint8_t cartType) { (void)cartType; return 0; }   /* never by type: $19 is plain MBC5 */
EXPORT int cart_handles_rom(const uint8_t *hdr, uint32_t romSize) {
    static const char np[] = "NP M-MENU", mu[] = "MUPPI MENU";   /* the store's menu, or Muppi's own */
    if (!hdr || romSize != GM_FLASH || hdr[0x47] != 0x19 || hdr[0x48] != 0x02) return 0;
    int a = 1, b = 1;
    for (int i = 0; np[i]; i++) if (hdr[0x34 + i] != (uint8_t)np[i]) a = 0;
    for (int i = 0; mu[i]; i++) if (hdr[0x34 + i] != (uint8_t)mu[i]) b = 0;
    return a || b;
}
EXPORT const EmuCartApi *cart_api(void) { return &gmApi; }
