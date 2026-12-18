/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* cart_mbc7 unit test: a small fake core that plays the core's side of emu_cart.h
   (ctx with 64-byte state, 128 KiB RAM, setBanks/setDirty), then the same MBC7 checks
   as etc_ver's mbc7_test.c, driven through the API table, plus API-only checks.
   Build: cc -O1 -o cart_mbc7_test cart_mbc7_test.c && ./cart_mbc7_test */
#include <stdio.h>
#include <string.h>
#include "cart_mbc7.c"

static int fails, checks;
#define CHECK(cnd, ...) do { checks++; if (!(cnd)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- fake core: one "GB" = its state bytes, RAM, banks, dirty flag ---- */
typedef struct { uint8_t state[EMU_CART_STATE_SIZE]; uint8_t ram[0x20000]; uint32_t lo, hi; int dirty; } Fake;
static Fake A, B, *cur;
static uint8_t rom[0x20000];
static void fSetBanks(uint32_t lo, uint32_t hi) { cur->lo = lo; cur->hi = hi; }
static void fSetDirty(void) { cur->dirty = 1; }
static const EmuCartApi *api;
static EmuCartCtx ctxOf(Fake *f) {
    cur = f;
    EmuCartCtx c = { f->state, f->ram, sizeof f->ram, rom, sizeof rom, 0, fSetBanks, fSetDirty };
    return c;
}
static void busWrite(uint16_t a, uint8_t v) {
    EmuCartCtx c = ctxOf(cur);
    if (a < 0x8000) api->write(&c, a, v);
    else if (a >= 0xA000 && a < 0xC000) api->ramWrite(&c, a, v);
}
static uint8_t busRead(uint16_t a) {
    EmuCartCtx c = ctxOf(cur);
    if (a < 0x4000) return rom[cur->lo + a];
    if (a < 0x8000) return rom[cur->hi + a - 0x4000];
    if (a >= 0xA000 && a < 0xC000) return api->ramRead(&c, a);
    return 0xFF;
}
static uint8_t busPeek(uint16_t a) { EmuCartCtx c = ctxOf(cur); return api->ramPeek(&c, a); }
static void load(Fake *f) { memset(f, 0, sizeof *f); EmuCartCtx c = ctxOf(f); api->init(&c, 0); }
static void tilt(int x, int y) { EmuCartCtx c = ctxOf(cur); api->input(&c, EMU_CART_INPUT_TILT, x, y); }
static uint16_t word(int i) { return (uint16_t)(cur->ram[i * 2] << 8 | cur->ram[i * 2 + 1]); }

/* ---- the game's side: Pan Docs bit-banging, as in mbc7_test.c ---- */
static void ee(uint8_t v) { busWrite(0xA080, v); }
static int bit(int di) { ee((uint8_t)(0x80 | (di << 1))); ee((uint8_t)(0xC0 | (di << 1))); return busRead(0xA080) & 1; }
static void csHigh(void) { ee(0x00); ee(0x80); }
static void deselect(void) { ee(0x00); }
static int cmd(int bits10) { csHigh(); bit(0); bit(1); int d = 0; for (int i = 9; i >= 0; i--) d = bit((bits10 >> i) & 1); return d; }
static int waitReady(void) {
    deselect(); csHigh();
    int n = 0;
    if (busRead(0xA080) & 1) return 0;
    while (!bit(0)) if (++n > 100) return -1;
    return n + 1;
}
static void ewen(void) { cmd(0x0C0); deselect(); }
static void ewds(void) { cmd(0x000); deselect(); }
static void writeWord(int a, uint16_t w) { cmd(0x100 | a); for (int i = 15; i >= 0; i--) bit((w >> i) & 1); }
static uint16_t readWord(int a, int *dummy) {
    int d = cmd(0x200 | a); if (dummy) *dummy = d;
    uint16_t w = 0; for (int i = 0; i < 16; i++) w = (uint16_t)((w << 1) | bit(0)); return w;
}
static uint16_t rd16(uint16_t lo) { return (uint16_t)(busRead(lo) | (busRead((uint16_t)(lo + 0x10)) << 8)); }

int main(void) {
    for (int b = 0; b < 8; b++) rom[b * 0x4000 + 0x123] = (uint8_t)(0xB0 + b);
    rom[0x147] = 0x22; rom[0x148] = 2;

    /* ---- exports and table ---- */
    CHECK(cart_api_version() == EMU_CART_API_VERSION, "api version");
    CHECK(cart_handles(0x22) == 1 && cart_handles(0x1B) == 0 && cart_handles(0xFC) == 0, "handles only $22");
    api = cart_api();
    CHECK(api->apiVersion == 1 && api->structSize == sizeof(EmuCartApi), "table header");
    CHECK(api->init && api->write && api->ramRead && api->ramWrite && api->sramSize && api->sramSave && api->sramLoad, "required entries");
    CHECK(EMU_CART_HAS(api, ramPeek) && EMU_CART_HAS(api, input), "has ramPeek/input");
    CHECK(!EMU_CART_HAS(api, tick) && !EMU_CART_HAS(api, rumble), "no tick/rumble");
    { EmuCartApi old = *api; old.structSize = (uint32_t)offsetof(EmuCartApi, ramPeek); /* an older, shorter table */
      CHECK(!EMU_CART_HAS(&old, ramPeek) && !EMU_CART_HAS(&old, input), "short table hides optional entries"); }

    /* ---- load ---- */
    load(&A);
    { EmuCartCtx c = ctxOf(&A); CHECK(api->sramSize(&c) == 256, "sram size"); }
    { int ff = 1; for (int i = 0; i < 256; i++) ff &= A.ram[i] == 0xFF; CHECK(ff, "blank EEPROM must read FF"); }
    CHECK(A.ram[256] == 0, "only 256 bytes touched");
    CHECK(A.lo == 0 && A.hi == 0x4000, "banks after init %X %X", A.lo, A.hi);

    /* ROM banking */
    busWrite(0x2000, 3); CHECK(busRead(0x4123) == 0xB3, "bank 3 -> %02X", busRead(0x4123));
    busWrite(0x2000, 0); CHECK(busRead(0x4123) == 0xB0, "bank 0 -> %02X", busRead(0x4123));
    busWrite(0x2000, 0x0B); CHECK(busRead(0x4123) == 0xB3, "bank 11 wraps to 3 -> %02X", busRead(0x4123));
    busWrite(0x2000, 1);
    busWrite(0x0000, 0x0A); CHECK(A.hi == 0x4000, "enable write leaves the bank alone");

    /* registers need both enables */
    busWrite(0x0000, 0x00);
    CHECK(busRead(0xA020) == 0xFF, "disabled read");
    busWrite(0x0000, 0x0A);
    CHECK(busRead(0xA020) == 0xFF, "only enable 1");
    busWrite(0x4000, 0x40);
    CHECK(rd16(0xA020) == 0x8000 && rd16(0xA040) == 0x8000, "before first latch %04X %04X", rd16(0xA020), rd16(0xA040));
    CHECK(busRead(0xA060) == 0x00 && busRead(0xA070) == 0xFF && busRead(0xA010) == 0xFF && busRead(0xA090) == 0xFF, "fixed regs");
    CHECK(busRead(0xB000) == 0xFF, "B000");

    /* accelerometer */
    tilt(0, 0); busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0 && rd16(0xA040) == 0x81D0, "level %04X %04X", rd16(0xA020), rd16(0xA040));
    tilt(1000, -500);
    busWrite(0xA010, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0, "latch without erase must be ignored");
    busWrite(0xA305, 0x55); busWrite(0xAF1C, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0 - 0x70 && rd16(0xA040) == 0x81D0 - 0x38, "tilt right/bottom %04X %04X", rd16(0xA020), rd16(0xA040));
    CHECK(busRead(0xA923) == busRead(0xA020) && busRead(0xAF3E) == busRead(0xA030), "mirror read");
    tilt(-9000, 9000); busWrite(0xA000, 0x55);
    CHECK(rd16(0xA020) == 0x8000, "erase resets to 8000");
    busWrite(0xA010, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0 + 4 * 0x70 && rd16(0xA040) == 0x81D0 + 4 * 0x70, "clamp +-4g %04X", rd16(0xA020));
    tilt(100000, -100000); busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0 - 4 * 0x70 && rd16(0xA040) == 0x81D0 - 4 * 0x70, "huge input clamps, no wrap %04X %04X", rd16(0xA020), rd16(0xA040));
    { EmuCartCtx c = ctxOf(&A); api->input(&c, 99, 500, 500); }
    busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA);
    CHECK(rd16(0xA020) == 0x81D0 - 4 * 0x70, "unknown input kind ignored");

    /* EEPROM */
    for (int i = 0; i < 256; i++) A.ram[i] = 0xFF;
    A.dirty = 0;
    writeWord(5, 0x1234);
    CHECK(waitReady() == 0, "write-protected write must stay ready");
    CHECK(word(5) == 0xFFFF && !A.dirty, "write without EWEN ignored, not dirty");
    ewen();
    writeWord(5, 0x1234);
    int clocks = waitReady();
    CHECK(clocks > 0 && clocks <= 10, "busy then ready, clocks=%d", clocks);
    deselect();
    CHECK(word(5) == 0x1234 && A.dirty, "word 5 = %04X, dirty", word(5));
    /* .sav の並び：上位のバイトが先（mGBA、FlashGBX で実物のカートから吸い出した .sav と同じ） */
    CHECK(A.ram[10] == 0x12 && A.ram[11] == 0x34, "word 5 stored high byte first (%02X %02X)", A.ram[10], A.ram[11]);
    A.ram[20] = 0xAB; A.ram[21] = 0xCD; deselect();
    { int dm; uint16_t w = readWord(10, &dm); deselect(); CHECK(w == 0xABCD, "a loaded .sav reads high byte first (%04X)", w); }
    writeWord(6, 0xBEEF); waitReady(); deselect();
    writeWord(7, 0xCAFE); deselect(); csHigh();
    { int n = 0; while (!(busRead(0xA080) & 1)) if (++n > 1000) break;
      CHECK(n > 0 && n < 1000, "poll without clock, reads=%d", n); }
    deselect();
    CHECK(word(7) == 0xCAFE, "word 7 = %04X", word(7));
    /* peek: no side effects (busy does not count down) */
    writeWord(8, 0x1111); deselect(); csHigh();
    { uint8_t s0[64]; memcpy(s0, A.state, 64);
      for (int i = 0; i < 50; i++) busPeek(0xA080);
      CHECK(memcmp(s0, A.state, 64) == 0 && (busPeek(0xA080) & 1) == 0, "peek changes nothing"); }
    waitReady(); deselect();
    int dummy = -1;
    uint16_t w = readWord(5, &dummy);
    CHECK(dummy == 0, "dummy bit %d", dummy);
    CHECK(w == 0x1234, "read 5 = %04X", w);
    w = 0; for (int i = 0; i < 16; i++) w = (uint16_t)((w << 1) | bit(0));
    CHECK(w == 0xBEEF, "sequential read 6 = %04X", w);
    deselect();
    cmd(0x300 | 5); clocks = waitReady(); deselect();
    CHECK(word(5) == 0xFFFF && clocks > 0, "erase");
    cmd(0x040); for (int i = 15; i >= 0; i--) bit((0xABCD >> i) & 1); waitReady(); deselect();
    int all = 1; for (int i = 0; i < 128; i++) if (word(i) != 0xABCD) all = 0;
    CHECK(all, "WRAL");
    cmd(0x080); waitReady(); deselect();
    all = 1; for (int i = 0; i < 128; i++) if (word(i) != 0xFFFF) all = 0;
    CHECK(all, "ERAL");
    ewds();
    writeWord(9, 0x0000); waitReady(); deselect();
    CHECK(word(9) == 0xFFFF, "EWDS protects");
    ewen(); writeWord(127, 0x0102); waitReady(); deselect();
    writeWord(0x80 | 3, 0x0304); waitReady(); deselect();
    CHECK(word(3) == 0x0304, "address bit 7 ignored");

    /* save file layout */
    uint8_t sav[256];
    { EmuCartCtx c = ctxOf(&A);
      CHECK(api->sramSave(&c, sav, 255) == 0, "short buffer refused");
      CHECK(api->sramSave(&c, sav, sizeof sav) == 256, "sram save");
      CHECK(sav[254] == 0x01 && sav[255] == 0x02, "BE layout %02X %02X", sav[254], sav[255]);
      sav[10] = 0x56; sav[11] = 0x78;
      CHECK(api->sramLoad(&c, sav, 100) == 0, "short save refused"); }
    load(&A);
    { EmuCartCtx c = ctxOf(&A); CHECK(api->sramLoad(&c, sav, 256) == 1, "sram load"); }
    CHECK(word(5) == 0x5678 && word(127) == 0x0102, "sram load contents");

    /* reset: EEPROM kept (even all zeros), registers back to power-on */
    busWrite(0x0000, 0x0A); busWrite(0x4000, 0x40); busWrite(0x2000, 5);
    for (int i = 0; i < 256; i++) A.ram[i] = 0;
    { EmuCartCtx c = ctxOf(&A); api->init(&c, 1); }
    CHECK(A.ram[0] == 0 && A.ram[255] == 0, "reset keeps an all-zero EEPROM");
    CHECK(A.hi == 0x4000 && busRead(0xA020) == 0xFF, "reset: bank 1, enables off");
    busWrite(0x0000, 0x0A); busWrite(0x4000, 0x40);
    CHECK(rd16(0xA020) == 0x8000, "reset: latch erased");
    for (int i = 0; i < 256; i++) A.ram[i] = 0xFF;

    /* save state = the 64 state bytes (+ RAM): round trip */
    tilt(250, 0); busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA);
    uint16_t xs = rd16(0xA020);
    uint8_t st[64]; memcpy(st, A.state, 64);
    busWrite(0xA000, 0x55); busWrite(0x0000, 0);
    memcpy(A.state, st, 64);
    CHECK(rd16(0xA020) == xs && xs == 0x81D0 - 0x1C, "state keeps latch %04X", rd16(0xA020));

    /* etc_ver state: only the last 20 bytes set (its M7State), bytes 0-43 zero */
    {
        memcpy(st, A.state, 64);
        memset(A.state, 0, 44);
        CHECK(rd16(0xA020) == xs, "etc_ver state readable before any write %04X", rd16(0xA020));
        CHECK(memcmp(A.state + 44, st + 44, 20) == 0, "tail untouched");
        busWrite(0xA000, 0x55); tilt(-1000, 0); busWrite(0xA010, 0xAA);
        CHECK(rd16(0xA020) == 0x81D0 + 0x70, "etc_ver state: latch works after migration %04X", rd16(0xA020));
        uint32_t hi0 = A.hi; busWrite(0x0000, 0x0A);
        CHECK(A.hi == hi0, "etc_ver state: enable write keeps the core's bank");
        busWrite(0x0000, 0x00);
        CHECK(busRead(0xA020) == 0xFF, "etc_ver state: game can still disable");
        busWrite(0x0000, 0x0A);
    }
    /* peek on an etc_ver state writes nothing */
    { memset(A.state, 0, 44); uint8_t s0[64]; memcpy(s0, A.state, 64);
      busPeek(0xA020); CHECK(memcmp(s0, A.state, 64) == 0, "peek does not migrate"); }

    /* two cores, one table (link play): fully independent */
    load(&A); load(&B);
    cur = &A; busWrite(0x0000, 0x0A); busWrite(0x4000, 0x40); busWrite(0x2000, 2); tilt(1000, 0);
    cur = &B; busWrite(0x0000, 0x0A); busWrite(0x4000, 0x40); busWrite(0x2000, 6); tilt(0, 1000);
    cur = &A; busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA); ewen(); writeWord(1, 0xAAAA); waitReady(); deselect();
    cur = &B; busWrite(0xA000, 0x55); busWrite(0xA010, 0xAA);
    cur = &A; CHECK(busRead(0x4123) == 0xB2 && rd16(0xA020) == 0x81D0 - 0x70 && rd16(0xA040) == 0x81D0 && word(1) == 0xAAAA, "core A");
    cur = &B; CHECK(busRead(0x4123) == 0xB6 && rd16(0xA020) == 0x81D0 && rd16(0xA040) == 0x81D0 + 0x70 && word(1) == 0xFFFF, "core B");

    printf(fails ? "CART_MBC7 TEST: %d of %d FAILED\n" : "CART_MBC7 TEST: ALL %d PASS\n", fails ? fails : checks, checks);
    return fails != 0;
}
