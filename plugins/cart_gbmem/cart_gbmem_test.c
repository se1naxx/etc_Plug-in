/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cart_gbmem unit test: a fake core playing the core's side of emu_cart.h (with the 2026-12-11
   additions) and a made-up 1 MiB flash laid out like a GB Memory cartridge:
     block 0     menu (MBC5, 128 KiB), list at $1C000
     blocks 1-2  game 1: MBC1, 256 KiB, no RAM          (like Riko's cart: Kirby)
     block 3     game 2: MBC5, 128 KiB, 32 KiB RAM
     block 4     game 3: MBC3, 128 KiB, 8 KiB RAM
     blocks 5-7  empty ($FF)
   Every 16 KiB bank starts with its own number. With GBMEM_ROM=<1 MiB dump> it also boots a real
   dump's game 1 (research only; the dump is never stored in the repository).
   Build: cc -O1 -I. -I../../include -o cart_gbmem_test cart_gbmem_test.c && ./cart_gbmem_test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cart_gbmem.c"

static int fails, checks;
#define CHECK(cnd, ...) do { checks++; if (!(cnd)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint8_t state[EMU_CART_STATE_SIZE]; uint8_t ram[0x20000]; uint32_t lo, hi; int dirty; } Fake;
static Fake A, *cur = &A;
static uint8_t rom[0x100000];
static uint32_t romSize = sizeof rom;
static void fSetBanks(uint32_t lo, uint32_t hi) { cur->lo = lo; cur->hi = hi; }
static void fSetDirty(void) { cur->dirty = 1; }
static const EmuCartApi *api;
static int resets;
static EmuCartCtx ctx(void) { EmuCartCtx c = { cur->state, cur->ram, sizeof cur->ram, rom, romSize, 0, fSetBanks, fSetDirty }; return c; }
/* the core's side of wantReset: look after every write, reset keeping state and RAM */
static void W(uint16_t a, uint8_t v) {
    EmuCartCtx c = ctx();
    if (a < 0x8000) {
        api->write(&c, a, v);
        if (EMU_CART_HAS(api, wantReset) && api->wantReset(&c)) { resets++; api->init(&c, 1); }
    } else if (a >= 0xA000 && a < 0xC000) api->ramWrite(&c, a, v);
}
static uint8_t R(uint16_t a) {
    EmuCartCtx c = ctx();
    if (a >= 0x0100 && a <= 0x01FF && EMU_CART_HAS(api, romRead)) { int v = api->romRead(&c, a); if (v >= 0) return (uint8_t)v; }
    if (a < 0x4000) return rom[(cur->lo + a) % romSize];
    if (a < 0x8000) return rom[(cur->hi + a - 0x4000) % romSize];
    if (a >= 0xA000 && a < 0xC000) return api->ramRead(&c, a);
    return 0xFF;
}
static int bankLo(void) { return (int)(cur->lo >> 14); }
static int bankHi(void) { return (int)(cur->hi >> 14); }
static void power(void) { memset(cur, 0, sizeof *cur); EmuCartCtx c = ctx(); api->init(&c, 0); }
static void userReset(void) { memset(cur->state, 0, sizeof cur->state); EmuCartCtx c = ctx(); api->init(&c, 1); }

static void header(uint32_t base, const char *title, uint8_t type, uint8_t romc, uint8_t ramc) {
    uint8_t *h = rom + base + 0x100;
    memset(h + 0x34, 0, 16); memcpy(h + 0x34, title, strlen(title));
    h[0x47] = type; h[0x48] = romc; h[0x49] = ramc;
}
static void dirEntry(int n, uint8_t first, uint8_t count) {
    uint8_t *e = rom + 0x1C000 + 0x200 * n;
    memset(e, 0, 0x200); e[0] = (uint8_t)n; e[1] = first; e[3] = count;
}
static void makeRom(void) {
    for (uint32_t b = 0; b < 64; b++) { uint8_t *p = rom + b * 0x4000; memset(p, b >= 40 ? 0xFF : 0x00, 0x4000); if (b < 40) { p[0] = (uint8_t)b; p[0x2000] = (uint8_t)b; } }
    memset(rom + 0x1C000, 0xFF, 0x4000);         /* list: empty entries are $FF */
    header(0, "NP M-MENU  MENU", 0x19, 0x02, 0x00);
    dirEntry(0, 0, 1);
    header(0x20000, "GAMEONE", 0x01, 0x03, 0x00); dirEntry(1, 1, 2);
    header(0x60000, "GAMETWO", 0x1B, 0x02, 0x03); dirEntry(2, 3, 1);
    header(0x80000, "GAMETHREE", 0x13, 0x02, 0x02); dirEntry(3, 4, 1);
}
/* what the menu does ($0DDF / $1366 / $130E) */
static void openWin(void) { (void)R(0x0120); W(0x0120, 0x09); W(0x0121, 0xAA); W(0x0122, 0x55); W(0x013F, 0xA5); }
static void cmd(uint8_t c) { W(0x0120, c); W(0x013F, 0xA5); }

int main(void) {
    api = cart_api();
    CHECK(cart_api_version() == 1 && api->structSize == sizeof(EmuCartApi), "API v1 with the 2026-12-11 additions");
    CHECK(EMU_CART_HAS(api, wantReset) && EMU_CART_HAS(api, setMap) && EMU_CART_HAS(api, romRead), "the three new entries are present");
    makeRom();

    /* 1. which ROMs */
    CHECK(cart_handles_rom(rom + 0x100, 0x100000) == 1, "claims the menu header with 1 MiB");
    CHECK(cart_handles_rom(rom + 0x100, 0x20000) == 0, "not a 128 KiB menu-only dump");
    CHECK(cart_handles_rom(rom + 0x20100, 0x100000) == 0, "not another title");
    { uint8_t h[0x50]; memcpy(h, rom + 0x100, 0x50); memcpy(h + 0x34, "MUPPI MENU\0\0\0\0\0", 15);
      CHECK(cart_handles_rom(h, 0x100000) == 1, "claims Muppi's own menu too"); }
    CHECK(cart_handles(0x19) == 0 && cart_handles(0x0B) == 0, "never by $0147 alone");

    /* 2. power-on: the menu, MBC5 128 KiB at block 0 */
    power();
    CHECK(bankLo() == 0 && bankHi() == 1, "power-on: menu banks 0/1 (%d/%d)", bankLo(), bankHi());
    W(0x2000, 5); CHECK(bankHi() == 5, "menu MBC5 bank 5");
    W(0x2000, 9); CHECK(bankHi() == 1, "menu wraps inside its 128 KiB (bank 9 -> 1)");
    CHECK(R(0xA000) == 0xFF, "menu has no RAM");
    CHECK(R(0x013F) == rom[0x13F] && R(0x0122) == rom[0x122], "window closed: the flash shows");

    /* 3. the guessed map */
    {
        EmuCartCtx c = ctx(); GMState *st = (GMState *)c.state;
        CHECK(st->map[0] == 0xA8 && st->map[1] == 0 && st->map[2] == 0, "entry 0 = A8 00 00");
        Entry e1 = decode(&st->map[3]), e2 = decode(&st->map[6]), e3 = decode(&st->map[9]);
        CHECK(e1.mbc == 1 && e1.romOff == 0x20000 && e1.romSize == 0x40000 && e1.ramSize == 0, "game 1: MBC1 256 KiB at block 1, no RAM");
        CHECK(e2.mbc == 5 && e2.romOff == 0x60000 && e2.romSize == 0x20000 && e2.ramSize == 0x8000 && e2.ramOff == 0, "game 2: MBC5 128 KiB, 32 KiB RAM at 0");
        CHECK(e3.mbc == 3 && e3.romOff == 0x80000 && e3.ramSize == 0x2000 && e3.ramOff == 0x8000, "game 3: MBC3, 8 KiB RAM after game 2's");
        CHECK(st->map[12] == 0 && st->map[13] == 0, "unused entries stay 0");
    }

    /* 4. the hidden check ($1536-$15B0): open the window, read $013F and $0122-$0124 */
    openWin();
    CHECK(R(0x013F) == 0xA5 && R(0x0120) == 0x21, "window open: $013F = A5, $0120 = 21");
    CHECK(R(0x0122) == 0xA8 && R(0x0123) == 0x00 && R(0x0124) == 0x00, "window open: current map A8 00 00 (GBMC check OK)");
    CHECK(R(0x0125) == 0x87 && R(0x0126) == 0x78 && R(0x0127) == 0x5A, "fixed registers 87 78 5A");
    CHECK(R(0x0110) == rom[0x110], "outside the window: the flash");

    /* 5. whole flash ($0DDF): 04, read each block's header via $2000 = block * 8, 05, 08 */
    cmd(0x04);
    CHECK(R(0x0122) == 0x9A && R(0x0123) == 0x80, "whole flash: 9A 80 00");
    for (int blk = 0; blk < 8; blk++) { W(0x2000, (uint8_t)(blk << 3)); CHECK(bankHi() == (blk ? blk * 8 : 1), "block %d -> bank %d", blk, bankHi()); }
    W(0x0000, 0x0A); W(0x4000, 0x0F); W(0xA000, 0x5C);
    CHECK(cur->ram[0x1E000] == 0x5C && R(0xA000) == 0x5C, "whole flash: SRAM bank 15 = 128 KiB");
    W(0x2000, 0x01); cmd(0x05); cmd(0x08);
    CHECK(bankLo() == 0 && bankHi() == 1 && R(0x013F) == rom[0x13F], "back to the menu, window closed");

    /* 6. start game 1 like the menu ($130E): open, 80|1 -> reset into the game */
    int r0 = resets;
    openWin(); cmd(0x81);
    CHECK(resets == r0 + 1, "80|1 asks for exactly one reset");
    CHECK(bankLo() == 8 && bankHi() == 9, "game 1 at $0000 after the reset (banks %d/%d)", bankLo(), bankHi());
    CHECK(R(0x0134) == 'G' && R(0x013F) == rom[0x2013F], "the game sees its own header (window closed)");
    W(0x2000, 0x0F); CHECK(bankHi() == 8 + 15, "MBC1 bank 15 of game 1");
    W(0x2000, 0x10); CHECK(bankHi() == 8, "game 1 wraps inside 256 KiB (bank 16 -> its bank 0)");
    W(0x2000, 0x00); CHECK(bankHi() == 9, "MBC1 bank 0 -> 1");
    W(0x0000, 0x0A); CHECK(R(0xA000) == 0xFF, "game 1 has no RAM");
    { EmuCartCtx c = ctx(); CHECK(api->wantReset(&c) == 0, "no second reset"); }
    userReset();
    CHECK(bankLo() == 0 && bankHi() == 1, "a user reset goes back to the menu");

    /* 7. game 2 (MBC5 + 32 KiB RAM) and game 3 (MBC3 + 8 KiB) without reset (C0|n) */
    openWin(); cmd(0xC2);
    CHECK(resets == r0 + 1 && bankLo() == 24 && bankHi() == 25, "C0|2: game 2 without reset (%d/%d)", bankLo(), bankHi());
    W(0x0000, 0x0A); W(0x4000, 0x03); W(0xA123, 0x77);
    CHECK(cur->ram[0x6123] == 0x77 && cur->dirty, "game 2 RAM bank 3 -> SRAM 0x6123");
    W(0x4000, 0x04); W(0xA000, 0x11); CHECK(cur->ram[0x0000] == 0x11, "game 2 RAM wraps inside 32 KiB");
    openWin(); cmd(0xC3);
    W(0x0000, 0x0A); W(0x4000, 0x00); W(0xA000, 0x66);
    CHECK(cur->ram[0x8000] == 0x66, "game 3 RAM at SRAM 0x8000");
    W(0x4000, 0x08); CHECK(R(0xA000) == 0xFF, "game 3: no clock registers on G-MMC1");
    W(0x2000, 0x07); CHECK(bankHi() == 32 + 7, "MBC3 bank 7 of game 3");

    /* 8. <ROM>.map wins over the guess; a bad map ($7F != 0) is ignored */
    {
        uint8_t m[256]; memset(m, 0xFF, sizeof m); m[0x7F] = 0x00;
        m[0] = 0xA8; m[1] = 0; m[2] = 0;
        m[3] = 0x2C; m[4] = 0x04; m[5] = 0x00;                 /* MBC1 256 KiB at 128 KiB */
        EmuCartCtx c = ctx();
        uint8_t bad[256]; memcpy(bad, m, 256); bad[0x7F] = 0x12; bad[3] = 0xA4;
        api->setMap(&c, bad, 256);
        CHECK(((GMState *)c.state)->map[3] != 0xA4, "a map with $7F != 0 is ignored");
        api->setMap(&c, m, 256);
        CHECK(((GMState *)c.state)->map[3] == 0x2C && (((GMState *)c.state)->flags & F_MAPSET), "the real map replaces the guess");
        api->setMap(&c, m, 10);
        CHECK(((GMState *)c.state)->map[3] == 0x2C, "a short map is not taken");
        api->init(&c, 0);   /* the core re-inits the same state (e.g. re-open): the real map stays */
        CHECK((((GMState *)cur->state)->flags & F_MAPSET) && ((GMState *)cur->state)->map[3] == 0x2C, "re-init keeps a real map");
    }

    /* 9. .sav = the whole 128 KiB SRAM; romRead is pure */
    {
        EmuCartCtx c = ctx();
        static uint8_t sav[0x20000];
        CHECK(api->sramSize(&c) == 0x20000 && api->sramSave(&c, sav, sizeof sav) == 0x20000 && sav[0x8000] == 0x66, ".sav is 128 KiB raw");
        uint8_t before[64]; memcpy(before, cur->state, 64);
        openWin();
        memcpy(before, cur->state, 64);
        for (uint16_t a = 0x0100; a <= 0x01FF; a++) (void)api->romRead(&c, a);
        CHECK(memcmp(before, cur->state, 64) == 0, "romRead changes nothing");
        cmd(0x08);
    }

    /* 10. a real dump (research only): boot game 1 from the menu and check its header */
    const char *path = getenv("GBMEM_ROM");
    if (path) {
        FILE *f = fopen(path, "rb");
        size_t n = f ? fread(rom, 1, sizeof rom, f) : 0;
        if (f) fclose(f);
        CHECK(n == 0x100000 && cart_handles_rom(rom + 0x100, (uint32_t)n), "real dump is claimed");
        power();
        GMState *st = (GMState *)cur->state;
        printf("real dump: guessed map %02X %02X %02X / %02X %02X %02X\n", st->map[0], st->map[1], st->map[2], st->map[3], st->map[4], st->map[5]);
        openWin(); CHECK(R(0x0122) == 0xA8, "real dump: GBMC check reads A8");
        cmd(0x81);
        char t[17] = { 0 }; for (int i = 0; i < 16; i++) t[i] = (char)R((uint16_t)(0x0134 + i));
        printf("real dump: after 80|1 the header title reads \"%s\", type %02X\n", t, R(0x0147));
        CHECK(R(0x0147) == 0x01 && bankLo() == 8, "real dump: the game (MBC1) at $0000");
    }

    printf("cart_gbmem: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
