/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/*
 * cart_mmm01.c -- MMM01 cartridge extension for MusashiGB (cart API v1, see emu_cart.h).
 * Cartridge types $0B, $0C, $0D: multi-game carts (Momotarou Collection 2, ...).
 * Written from Pan Docs (MMM01) only.
 *
 * Power-on and reset (the Game Boy pulls /RES): "unmapped". The last 32 KiB of the ROM
 * (the menu) is at $0000-7FFF whatever the registers say, and the real header is at
 * (size - 32 KiB) + $100. Writing 1 to bit 6 of $0000 "maps": from then on the extended
 * bits below are locked until the next reset, and the cart behaves like an MBC1 inside
 * the window the menu chose.
 *   $0000-1FFF  bits 0-3 RAM enable ($A), bits 4-5 RAM bank mask*, bit 6 mapping enable*
 *   $2000-3FFF  bits 0-4 ROM bank low (masked bits locked), bits 5-6 ROM bank mid*
 *   $4000-5FFF  bits 0-1 RAM bank low (masked bits locked), bits 2-3 RAM bank high*,
 *               bits 4-5 ROM bank high*, bit 6 MBC1 mode write lock*
 *   $6000-7FFF  bit 0 MBC1 mode (unless locked), bits 1-5 ROM bank mask*, bit 6 multiplex*
 *   (* only while unmapped)
 * ROM bank mask: a 1 locks the matching ROM bank low bit (mask bit n+1 -> bank bit n,
 * bit 0 of the low bits is never locked). Only the unlocked low bits take part in the
 * "bank 0 reads as bank 1" rule. Multiplex swaps RAM bank low with ROM bank mid.
 *
 * Save: the RAM size from the menu's header ($0149 of the last 32 KiB), raw bytes.
 * No state outside ctx: everything lives in ctx->state (64 bytes) and ctx->ram.
 * No libc, no OS calls, no imports.
 */
#include "emu_cart.h"

#if defined(_WIN32)
#define EXPORT __declspec(dllexport)
int __stdcall _DllMainCRTStartup(void *h, unsigned r, void *p) { (void)h; (void)r; (void)p; return 1; }
#else
#define EXPORT __attribute__((visibility("default")))
#endif

#define MM_MAGIC 0x4D   /* 'M' */
#define MM_VERSION 1

/* ctx->state layout: bytes only, so it is the same on every compiler */
typedef struct {
    uint8_t magic, version;
    uint8_t mapped;            /* 1 after bit 6 of $0000 */
    uint8_t ramEn;             /* $0000 low nibble == $A */
    uint8_t ramMask;           /* $0000 bits 4-5 */
    uint8_t romLow, romMid, romHigh;
    uint8_t ramLow, ramHigh;
    uint8_t modeLock;          /* $4000 bit 6 */
    uint8_t mode;              /* $6000 bit 0 */
    uint8_t romMask;           /* $6000 bits 1-5, kept as a 5-bit value */
    uint8_t mux;               /* $6000 bit 6 */
    uint8_t pad[50];
} MMState;
#define S (*(MMState *)c->state)

static void mmClear(uint8_t *p, int n) { for (int i = 0; i < n; i++) p[i] = 0; }

static uint32_t mmBanks(EmuCartCtx *c) { uint32_t n = c->romSize >> 14; return n ? n : 1; }

/* which bits of ROM bank low the mask locks (mask bit n+1 locks bank bit n; bit 0 never) */
static uint8_t mmLock(EmuCartCtx *c) { return (uint8_t)(S.romMask & 0x1E); }

static void mmUpdate(EmuCartCtx *c) {
    uint32_t nb = mmBanks(c), lo, hi;
    if (!S.mapped) {
        lo = nb >= 2 ? nb - 2 : 0;           /* upper address bits forced to 1: the last 32 KiB */
        hi = nb >= 2 ? nb - 1 : 0;
    } else {
        uint8_t lk = mmLock(c);
        uint32_t mid = S.mux ? S.ramLow : S.romMid;
        uint32_t low = S.romLow & 0x1F;
        if ((low & (uint32_t)~lk & 0x1F) == 0) low |= 1;             /* bank 0 -> 1, unlocked bits only */
        hi = (uint32_t)S.romHigh << 7 | mid << 5 | low;
        uint32_t mid0 = S.mode ? mid : (S.mux ? 0 : S.romMid);       /* MBC1 mode 1 shows bank2 at $0000 too */
        lo = (uint32_t)S.romHigh << 7 | mid0 << 5 | (S.romLow & lk);
    }
    c->setBanks((lo % nb) << 14, (hi % nb) << 14);
}

static void mmReset(EmuCartCtx *c) {
    mmClear(c->state, EMU_CART_STATE_SIZE);   /* all registers 0, unmapped */
    S.magic = MM_MAGIC; S.version = MM_VERSION;
    mmUpdate(c);
}

/* a state from before this extension (all zero) or another version: start from power-on */
static void mmFix(EmuCartCtx *c) { if (S.magic != MM_MAGIC || S.version != MM_VERSION) mmReset(c); }

static void mmInit(EmuCartCtx *c, int resetOnly) { (void)resetOnly; mmReset(c); }   /* RAM stays */

static void mmWrite(EmuCartCtx *c, uint16_t a, uint8_t v) {
    mmFix(c);
    if (a < 0x2000) {
        S.ramEn = (v & 0x0F) == 0x0A;
        if (!S.mapped) {
            S.ramMask = (v >> 4) & 3;
            if (v & 0x40) S.mapped = 1;      /* write the mask first, then map (Pan Docs: two writes) */
        }
    } else if (a < 0x4000) {
        uint8_t lk = mmLock(c);
        S.romLow = (uint8_t)((S.romLow & lk) | (v & 0x1F & ~lk));
        if (!S.mapped) S.romMid = (v >> 5) & 3;
    } else if (a < 0x6000) {
        uint8_t rk = S.ramMask;              /* RAM bank mask bits lock RAM bank low bits */
        S.ramLow = (uint8_t)((S.ramLow & rk) | (v & 3 & ~rk));
        if (!S.mapped) { S.ramHigh = (v >> 2) & 3; S.romHigh = (v >> 4) & 3; S.modeLock = (v >> 6) & 1; }
    } else {
        if (!(S.mapped && S.modeLock)) S.mode = v & 1;
        if (!S.mapped) { S.romMask = (v >> 1) & 0x1F; S.mux = (v >> 6) & 1; }
    }
    mmUpdate(c);
}

static uint32_t mmRamSizeOf(EmuCartCtx *c) {
    if (c->romSize < 0x8000) return 0;
    uint8_t code = c->rom[c->romSize - 0x8000 + 0x149];
    static const uint32_t sizes[6] = { 0, 2048, 8192, 32768, 131072, 65536 };
    uint32_t n = code < 6 ? sizes[code] : 0;
    return n > c->ramCap ? c->ramCap : n;
}

/* RAM offset for $A000-BFFF, or -1 when nothing answers (open bus) */
static int32_t mmRamOff(EmuCartCtx *c, uint16_t a) {
    uint32_t size = mmRamSizeOf(c);
    if (!S.mapped || !S.ramEn || !size) return -1;   /* access while unmapped is unknown: treat as off */
    uint32_t low = S.mux ? S.romMid : S.ramLow;
    uint32_t bank = (uint32_t)S.ramHigh << 2 | low;
    return (int32_t)(((bank << 13) | (a & 0x1FFF)) % size);
}

static uint8_t mmRamRead(EmuCartCtx *c, uint16_t a) {
    mmFix(c);
    int32_t o = mmRamOff(c, a);
    return o < 0 ? 0xFF : c->ram[o];
}
static uint8_t mmRamPeek(EmuCartCtx *c, uint16_t a) {
    if (S.magic != MM_MAGIC) return 0xFF;            /* peek changes nothing, not even a fix */
    int32_t o = mmRamOff(c, a);
    return o < 0 ? 0xFF : c->ram[o];
}
static void mmRamWrite(EmuCartCtx *c, uint16_t a, uint8_t v) {
    mmFix(c);
    int32_t o = mmRamOff(c, a);
    if (o < 0) return;
    if (c->ram[o] != v) { c->ram[o] = v; c->setDirty(); }
}

static uint32_t mmSramSize(EmuCartCtx *c) { return mmRamSizeOf(c); }
static uint32_t mmSramSave(EmuCartCtx *c, uint8_t *buf, uint32_t max) {
    uint32_t n = mmRamSizeOf(c);
    if (!n || max < n) return 0;
    for (uint32_t i = 0; i < n; i++) buf[i] = c->ram[i];
    return n;
}
static int mmSramLoad(EmuCartCtx *c, const uint8_t *buf, uint32_t size) {
    uint32_t n = mmRamSizeOf(c);
    if (!n || size < n) return 0;                    /* a longer file (trailer) is fine */
    for (uint32_t i = 0; i < n; i++) c->ram[i] = buf[i];
    return 1;
}

static const EmuCartApi mmApi = {
    EMU_CART_API_VERSION, sizeof(EmuCartApi),
    mmInit, mmWrite, mmRamRead, mmRamWrite, mmSramSize, mmSramSave, mmSramLoad,
    mmRamPeek, 0 /* tick: none */, 0 /* input: none */, 0 /* rumble: none */
};

EXPORT uint32_t cart_api_version(void) { return EMU_CART_API_VERSION; }
EXPORT int cart_handles(uint8_t cartType) { return cartType == 0x0B || cartType == 0x0C || cartType == 0x0D; }
EXPORT const EmuCartApi *cart_api(void) { return &mmApi; }
