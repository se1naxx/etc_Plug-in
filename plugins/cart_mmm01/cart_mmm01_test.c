/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cart_mmm01 unit test: a small fake core that plays the core's side of emu_cart.h,
   and a made-up 1 MiB ROM laid out like Momotarou Collection 2 (game 1 at banks 0-31,
   game 2 at 32-47, $FF fill, menu at 62-63). Every bank starts with its own number.
   Build: cc -O1 -I../../include -o cart_mmm01_test cart_mmm01_test.c && ./cart_mmm01_test */
#include <stdio.h>
#include <string.h>
#include "cart_mmm01.c"

static int fails, checks;
#define CHECK(cnd, ...) do { checks++; if (!(cnd)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint8_t state[EMU_CART_STATE_SIZE]; uint8_t ram[0x20000]; uint32_t lo, hi; int dirty; } Fake;
static Fake A, B, *cur;
static uint8_t rom[0x100000];
static uint32_t romSize = sizeof rom;
static void fSetBanks(uint32_t lo, uint32_t hi) { cur->lo = lo; cur->hi = hi; }
static void fSetDirty(void) { cur->dirty = 1; }
static const EmuCartApi *api;
static EmuCartCtx ctxOf(Fake *f) {
    cur = f;
    EmuCartCtx c = { f->state, f->ram, sizeof f->ram, rom, romSize, 0, fSetBanks, fSetDirty };
    return c;
}
static void W(uint16_t a, uint8_t v) {
    EmuCartCtx c = ctxOf(cur);
    if (a < 0x8000) api->write(&c, a, v);
    else if (a >= 0xA000 && a < 0xC000) api->ramWrite(&c, a, v);
}
static uint8_t R(uint16_t a) {
    EmuCartCtx c = ctxOf(cur);
    if (a < 0x4000) return rom[cur->lo + a];
    if (a < 0x8000) return rom[cur->hi + a - 0x4000];
    if (a >= 0xA000 && a < 0xC000) return api->ramRead(&c, a);
    return 0xFF;
}
static int bankLo(void) { return R(0x0000); }
static int bankHi(void) { return R(0x4000); }
static void power(Fake *f) { memset(f, 0, sizeof *f); EmuCartCtx c = ctxOf(f); api->init(&c, 0); }
static void reset(Fake *f) { EmuCartCtx c = ctxOf(f); api->init(&c, 1); }

static void makeRom(uint8_t ramCode) {
    for (uint32_t b = 0; b < romSize / 0x4000; b++) {
        uint8_t *p = rom + b * 0x4000;
        memset(p, (b >= 48 && b < 62) ? 0xFF : 0x00, 0x4000);
        p[0] = (uint8_t)b; p[1] = (uint8_t)~b;
    }
    rom[romSize - 0x8000 + 0x147] = 0x0D;    /* the menu's header */
    rom[romSize - 0x8000 + 0x148] = 0x05;
    rom[romSize - 0x8000 + 0x149] = ramCode;
    rom[0x147] = 0x01;                       /* game 1's header says MBC1 */
}

/* what the menu does to start a game: Pan Docs' recommended order */
static void startGame(uint8_t r2000, uint8_t r6000, uint8_t r4000, uint8_t r0000) {
    W(0x2000, r2000); W(0x6000, r6000); W(0x4000, r4000); W(0x0000, r0000);
}

int main(void) {
    api = cart_api();
    CHECK(cart_api_version() == EMU_CART_API_VERSION, "api version");
    CHECK(api->apiVersion == EMU_CART_API_VERSION && api->structSize == sizeof(EmuCartApi), "table head");
    CHECK(cart_handles(0x0B) && cart_handles(0x0C) && cart_handles(0x0D), "handles $0B-$0D");
    CHECK(!cart_handles(0x01) && !cart_handles(0x0A) && !cart_handles(0x0E), "nothing else");

    makeRom(0x02);
    /* ---- power-on: the menu ---- */
    power(&A);
    CHECK(bankLo() == 62 && bankHi() == 63, "power-on shows the last 32 KiB (%d, %d)", bankLo(), bankHi());
    W(0x2000, 0x05);
    CHECK(bankLo() == 62 && bankHi() == 63, "unmapped: bank writes do not move the window");
    CHECK(R(0xA000) == 0xFF, "unmapped: RAM reads open bus");

    /* ---- game 2: 256 KiB at bank $20 (mask 10000 = 256 KiB) ---- */
    startGame(0x20, 0x10 << 1, 0x00, 0x40);
    CHECK(bankLo() == 0x20 && bankHi() == 0x21, "game 2 starts at bank $20 (%d, %d)", bankLo(), bankHi());
    W(0x2000, 0x0F);
    CHECK(bankHi() == 0x2F, "game 2 bank 15 -> $2F (%d)", bankHi());
    W(0x2000, 0x1F);
    CHECK(bankHi() == 0x2F, "masked bit 4 stays (%d)", bankHi());
    W(0x2000, 0x60 | 0x03);
    CHECK(bankHi() == 0x23, "bank mid is locked after mapping (%d)", bankHi());
    W(0x2000, 0x00);
    CHECK(bankHi() == 0x21, "bank 0 reads as bank 1 on the unlocked bits (%d)", bankHi());
    W(0x0000, 0x00); W(0x6000, 0x00);
    CHECK(bankLo() == 0x20, "writing bit 6 = 0 does not unmap (%d)", bankLo());

    /* ---- reset: back to the menu, RAM kept ---- */
    reset(&A);
    CHECK(bankLo() == 62 && bankHi() == 63, "reset shows the menu again");

    /* ---- game 1: 512 KiB at bank 0, mask 00000 ---- */
    startGame(0x00, 0x00, 0x00, 0x40);
    CHECK(bankLo() == 0 && bankHi() == 1, "game 1 starts at bank 0 (%d, %d)", bankLo(), bankHi());
    W(0x2000, 0x1F);
    CHECK(bankHi() == 0x1F, "game 1 bank $1F (%d)", bankHi());
    W(0x4000, 0x01);
    CHECK(bankHi() == 0x1F, "without multiplex, $4000 does not reach the ROM (%d)", bankHi());

    /* ---- the dumper's way: multiplex, then MBC1-style reads of all 64 banks ---- */
    reset(&A);
    startGame(0x01, 0x40, 0x00, 0x40);
    int ok = 1;
    for (int n = 1; n < 64; n++) {
        if ((n & 0x1F) == 0) { W(0x6000, 1); W(0x4000, (uint8_t)(n >> 5)); if (bankLo() != n) ok = 0; continue; }
        W(0x6000, 0); W(0x2000, (uint8_t)(n & 0x1F)); W(0x4000, (uint8_t)(n >> 5));
        if (bankHi() != n) ok = 0;
    }
    CHECK(ok, "multiplex: every bank 1-63 can be read, $20 from $0000 in mode 1");
    W(0x6000, 0);
    CHECK(bankLo() == 0, "mode 0: bank 0 at $0000");

    /* ---- RAM (8 KiB from the menu header) ---- */
    EmuCartCtx c = ctxOf(&A);
    CHECK(api->sramSize(&c) == 8192, "save size from the menu's header (%u)", api->sramSize(&c));
    reset(&A);
    startGame(0x20, 0x10 << 1, 0x00, 0x40);
    CHECK(R(0xA000) == 0xFF, "RAM off until $0A");
    A.dirty = 0;
    W(0x0000, 0x0A); W(0xA123, 0x5A);
    CHECK(R(0xA123) == 0x5A && A.ram[0x123] == 0x5A && A.dirty, "RAM write/read, dirty set");
    W(0x0000, 0x00);
    CHECK(R(0xA123) == 0xFF, "RAM off again");
    W(0xA123, 0x11);
    CHECK(A.ram[0x123] == 0x5A, "writes ignored while off");
    c = ctxOf(&A);
    CHECK(api->ramPeek(&c, 0xA123) == 0xFF, "peek follows the enable");
    uint8_t buf[0x20000];
    CHECK(api->sramSave(&c, buf, sizeof buf) == 8192 && buf[0x123] == 0x5A, "save");
    CHECK(api->sramSave(&c, buf, 100) == 0, "save refuses a small buffer");
    buf[0x123] = 0x77;
    CHECK(api->sramLoad(&c, buf, 8192 + 48) == 1 && A.ram[0x123] == 0x77, "load (a trailer is fine)");
    CHECK(api->sramLoad(&c, buf, 100) == 0, "load refuses a short file");
    reset(&A);
    CHECK(A.ram[0x123] == 0x77, "reset keeps RAM");

    /* ---- 32 KiB RAM: banks through $4000, RAM bank mask locks bits ---- */
    makeRom(0x03);
    power(&A);
    startGame(0x00, 0x00, 0x00, 0x40);
    W(0x0000, 0x0A);
    W(0x4000, 0x02); W(0xA000, 0x22);
    W(0x4000, 0x00); W(0xA000, 0x00);
    CHECK(A.ram[0x4000] == 0x22 && A.ram[0] == 0x00, "RAM bank 2 at $4000 offset");
    power(&A);
    W(0x0000, 0x30); startGame(0x00, 0x00, 0x00, 0x70);   /* mask 11 = 8 KiB: both bank bits locked */
    W(0x0000, 0x0A); W(0x4000, 0x03); W(0xA000, 0x33);
    CHECK(A.ram[0] == 0x33, "RAM bank mask locks RAM bank low");

    /* ---- two cores share the DLL: no state in the DLL ---- */
    makeRom(0x02);
    power(&A); power(&B);
    cur = &A; startGame(0x20, 0x10 << 1, 0x00, 0x40);
    cur = &B;
    CHECK(bankLo() == 62, "core B still at the menu");
    cur = &A;
    CHECK(bankLo() == 0x20, "core A in game 2");

    /* ---- an all-zero state (from before this extension) acts as power-on ---- */
    memset(A.state, 0, sizeof A.state);
    cur = &A; W(0x2000, 0x05);
    CHECK(bankLo() == 62 && bankHi() == 63, "zero state starts unmapped");

    /* ---- no RAM ---- */
    makeRom(0x00);
    power(&A); c = ctxOf(&A);
    CHECK(api->sramSize(&c) == 0, "no RAM in the header: no .sav");

    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
