/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_write_test.c — 偽のチビ、偽の MBC5、偽の W29GL032CB で、消して書く所を確かめる。
 * 偽のフラッシュは、書くと 1 から 0 にしかならず、消すのに時間がかかり、線の番地（22 本）だけを見る。 */
#include "flash_write.h"
#include <stdio.h>
#include <string.h>

static int npass, nfail;
#define OK(c) do { if (c) npass++; else { nfail++; printf("NG %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t fl[BLANK_SIZE], old[BLANK_SIZE], want[BLANK_SIZE], now[BLANK_SIZE], game[BLANK_SIZE], back[BLANK_SIZE];
static uint8_t er[FW_SECTORS], wt[FW_SECTORS];
static uint8_t q[0x1000]; static uint32_t qn, addr, size, clk;
static uint32_t rb, ram, step, toggle, writes, erases, programs, bad;
static uint32_t eraseEnd, eraseSec; static int erasing;
static uint32_t slowAt, slowEvery, busyLeft, batches;    /* 書きおわりが遅いバイト：次の命令をいくつか聞きのがす */
static uint32_t dropWrite, deadWrite, stuckAddr, weakAddr, weakLeft, neverErase;

static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static uint32_t line(uint32_t a) { return (a < 0x4000 ? a : (rb & 0xFF) << 14 | (a & 0x3FFF)) & (BLANK_SIZE - 1); }
static uint32_t sec_of(uint32_t a) { return a < 0x10000 ? a >> 13 : (a >> 16) + 7; }
static void settle(void) {
    if (erasing && clk >= eraseEnd && !neverErase) { memset(fl + fw_sector_addr(eraseSec), 0xFF, fw_sector_size(eraseSec)); erasing = 0; }
}
static void cart_write(uint32_t a, uint8_t v) {
    uint32_t x = line(a), low = x & 0xFFF;                  /* フラッシュが見るのは、この時のバンクの線 */
    writes++;
    if (a < 0x2000) ram = (v & 15) == 0x0A;
    else if (a < 0x3000) rb = (rb & 0x100) | v;
    else if (a < 0x4000) rb = (rb & 0xFF) | (uint32_t)(v & 1) << 8;
    else if (a >= 0x8000) bad++;
    settle();
    if (busyLeft) { busyLeft--; return; }                   /* まだ書いている間は、フラッシュは聞いていない（MBC は聞いている） */
    if (erasing) { bad++; return; }                         /* 消している間に書いてはいけない */
    if (step == 3) {                                        /* A0 の次は、何が来ても値 */
        step = 0; programs++;
        if (x == stuckAddr) return;
        if (x == weakAddr && weakLeft) { weakLeft--; return; }
        fl[x] &= v;
        if (slowEvery && programs % slowEvery == 0) busyLeft = slowAt;
        return;
    }
    if (v == 0xF0) { step = 0; return; }
    if (step == 0 && low == 0xAAA && v == 0xAA) step = 1;
    else if (step == 1 && low == 0x555 && v == 0x55) step = 2;
    else if (step == 2 && low == 0xAAA && v == 0xA0) step = 3;
    else if (step == 2 && low == 0xAAA && v == 0x80) step = 4;
    else if (step == 4 && low == 0xAAA && v == 0xAA) step = 5;
    else if (step == 5 && low == 0x555 && v == 0x55) step = 6;
    else if (step == 6 && v == 0x30) { step = 0; erasing = 1; eraseSec = sec_of(x); eraseEnd = clk + 150; erases++; }
    else { if (step == 6 || (step == 2 && v != 0xA0)) bad++; step = 0; }   /* 全部消す命令（10）や、知らない命令 */
}
static uint8_t cart_read(uint32_t a) {
    uint32_t x = line(a);
    settle();
    if (erasing) { toggle ^= 0x44; return (uint8_t)(toggle | 0x08); }
    return fl[x];
}
static int f_write(void *c, const uint8_t *b, uint32_t n) {
    (void)c;
    if (b[0] == GBX_CMD_DMG_CART_WRITE && n > 6 && n % 6 == 0) {          /* まとめて送られた命令 */
        batches++;
        for (uint32_t i = 0; i < n; i += 6) if (b[i] != GBX_CMD_DMG_CART_WRITE) bad++; else if (f_write(c, b + i, 6)) return -1;
        return 0;
    }
    if (!(b[0] == GBX_CMD_DMG_CART_WRITE && n == 6)) busyLeft = 0;      /* ほかの命令の間に、書きおわる */
    if (b[0] == GBX_CMD_SET_VARIABLE && n == 10) {
        if (b[1] == 4) addr = be(b + 6); else if (b[1] == 2) size = be(b + 6);
    } else if (b[0] == GBX_CMD_DMG_CART_WRITE && n == 6) {
        if (deadWrite && writes >= deadWrite) return -1;    /* USB が抜けた */
        if (dropWrite && writes == dropWrite) { writes++; return 0; }   /* 1 つこぼれた */
        cart_write(be(b + 1), b[5]);
    } else if (n == 1 && b[0] == GBX_CMD_DMG_CART_READ) {
        for (uint32_t i = 0; i < size; i++) q[qn++] = cart_read(addr++);
        clk++;
    } else if (n == 1 && b[0] == GBX_CMD_DMG_MBC_RESET) { q[qn++] = 1; rb = 1; ram = 0; }
    else if (n != 1 || (b[0] != GBX_CMD_SET_MODE_DMG && b[0] != GBX_CMD_SET_VOLTAGE_5V)) bad++;
    return 0;
}
static int f_read(void *c, uint8_t *b, uint32_t cap, uint32_t w) {
    (void)c;
    uint32_t n = qn < cap ? qn : cap;
    memcpy(b, q, n); memmove(q, q + n, qn - n); qn -= n;
    if (!n) clk += w ? w : 1;
    return (int)n;
}
static uint64_t f_now(void *c) { (void)c; return clk; }
static const GbxIo io = { 0, f_write, f_read, f_now };

static void fix(uint8_t *g) { uint8_t x = 0; for (int i = 0x134; i < 0x14D; i++) x = (uint8_t)(x - g[i] - 1); g[0x14D] = x; }
static void fill(uint8_t *g, uint32_t len, uint32_t s, uint8_t type, uint8_t rom, uint8_t r) {
    for (uint32_t i = 0; i < len; i++) { s = s * 1103515245u + 12345u; g[i] = (uint8_t)(s >> 16); if ((i >> 10) % 5 == 4) g[i] = 0xFF; }
    memcpy(g + 0x134, "TEST GAME\0\0\0\0\0\0", 16);
    g[0x147] = type; g[0x148] = rom; g[0x149] = r; fix(g);
}
static void cart(void) {
    memset(old, 0xFF, sizeof old); fill(old, 49 * BLANK_BANK, 7, 0x13, 5, 3);
    memcpy(fl, old, sizeof fl);
    qn = writes = erases = programs = bad = ram = step = 0; rb = 1; erasing = 0; clk = 0;
    dropWrite = deadWrite = weakLeft = neverErase = 0; slowAt = slowEvery = busyLeft = batches = 0; fw_fast = 0; stuckAddr = weakAddr = 0xFFFFFFFFu;
}
static uint32_t t0, t1; static void tick(int s, uint32_t d, uint32_t t) { if (d > t) bad++; if (s) t1 = d; else t0 = d; }
static int go(uint32_t len) {
    if (blank_read(&io, now, 0, 0)) return -99;
    fw_make_want(want, game, len);
    fw_plan(now, want, er, wt);
    return fw_run(&io, want, er, wt, tick);
}
static int closed(void) { return !ram && !step && !erasing && !bad; }

int main(void) {
    FwGame g; uint32_t i, a;

    for (i = a = 0; i < FW_SECTORS; i++) { if (fw_sector_addr(i) != a || sec_of(a) != i || sec_of(a + fw_sector_size(i) - 1) != i) break; a += fw_sector_size(i); }
    OK(i == FW_SECTORS && a == BLANK_SIZE);                 /* 区画の表に、すきまも重なりもない */

    cart(); fill(game, 0x8000, 99, 0, 0, 0);                /* 32KB を書く。前のゲームは全部消える */
    fw_game_look(game, 0x8000, old, &g); OK(g.why == FW_GAME_OK && !strcmp(g.title, "TEST GAME") && !g.logoSame && !g.logoBlank);
    OK(go(0x8000) == GBX_OK && !memcmp(fl, want, sizeof fl) && closed());
    OK(erases == 20 && t0 == 20 && fw_again == 0);          /* 0〜48 番のバンク：8KB が 8、64KB が 12 */
    a = programs; OK(go(0x8000) == GBX_OK && erases == 20 && programs == a);      /* 同じ中身なら、何もしない */

    cart(); fill(game, 0x100000, 5, 0x1B, 5, 3);            /* 1MB。バンクの番号と 0 番のバンクの両方 */
    fw_game_look(game, 0x100000, old, &g); OK(g.why == FW_GAME_OK);
    OK(go(0x100000) == GBX_OK && !memcmp(fl, want, sizeof fl) && closed());

    cart(); fill(game, 0x8000, 3, 0, 0, 0);                 /* 0 番のバンクに、鍵や番号に見える値がたくさんある */
    for (i = 0x200; i < 0x4000; i++) game[i] = (i & 1) ? 0x0A : 0x30;
    for (i = 0x4000; i < 0x8000; i++) game[i] = (i & 1) ? 0xAA : 0x55;
    OK(go(0x8000) == GBX_OK && !memcmp(fl, want, sizeof fl) && closed());

    cart(); fill(game, 0x8000, 99, 0, 0, 0); weakAddr = 0x4321; weakLeft = 2; game[0x4321] = 0x12;      /* 書けていないバイトは書きなおす */
    OK(go(0x8000) == GBX_OK && fw_again == 2 && !memcmp(fl, want, sizeof fl) && closed());
    cart(); stuckAddr = 0x4321;                             /* どうしても書けない → 番地が分かって止まる */
    OK(go(0x8000) == FW_E_VERIFY && fw_where == 0x4321 && closed());
    cart(); neverErase = 1;                                 /* 消しおわらない → 必ず止まる。次の区画へ行かない */
    OK(go(0x8000) == FW_E_ERASE && erases == 1 && fw_where == 0 && programs == 0);

    /* どこで線が抜けても必ず終わり、もう一度やれば続きから仕上がる */
    int all = 1, part = 0;
    for (uint32_t d = 300; d < 70000; d += 3331) {
        cart(); deadWrite = d;
        int r = go(0x8000);
        if (r == GBX_OK) break;
        settle(); clk += 5000; settle(); step = 0; rb = 1; qn = 0; deadWrite = 0; bad = 0;
        blank_read(&io, now, 0, 0);
        int k = fw_compare_now(now, old, want);
        if (k == FW_NOW_OTHER) all = 0;
        if (k == FW_NOW_PART) part++;
        if (go(0x8000) != GBX_OK || memcmp(fl, want, sizeof fl)) all = 0;
    }
    OK(all && part > 10);
    /* 命令が 1 つこぼれた時。書く所の確かめだけでは気づけない形があるので、道具は最後に必ず全部を読んでくらべる */
    int slip = 0, tries = 0;
    for (uint32_t d = 257; d < 60000; d += 1709, tries++) {
        cart(); dropWrite = d;
        int r = go(0x8000);
        dropWrite = 0; blank_read(&io, back, 0, 0);
        if (r == GBX_OK && blank_diff(back, want, sizeof back, &a)) slip++;
        OK(!erasing);
    }
    printf("（命令が 1 つこぼれた %d 回のうち、最後の読みくらべで見つかる形は %d 回）\n", tries, slip);

    /* はやい書き方 */
    for (uint32_t ty = 0x19; ty <= 0x1E; ty++) { fill(game, 0x8000, 99, (uint8_t)ty, 0, 3); fw_game_look(game, 0x8000, old, &g); OK(g.why == FW_GAME_OK); }
    cart(); fw_fast = 1; fill(game, BLANK_SIZE, 5, 0x1E, 7, 3); fw_game_look(game, BLANK_SIZE, old, &g); OK(g.why == FW_GAME_OK);
    OK(go(BLANK_SIZE) == GBX_OK && !memcmp(fl, want, sizeof fl) && closed() && batches > 1000 && fw_again == 0 && fw_fast);
    cart(); fw_fast = 1; fill(game, 0x8000, 3, 0, 0, 0);    /* 0 番のバンクに、鍵・番号・命令に見える値 */
    for (i = 0x200; i < 0x4000; i++) game[i] = (i & 1) ? 0x0A : 0x30;
    for (i = 0x4000; i < 0x8000; i++) game[i] = (i & 1) ? 0xAA : 0x55;
    OK(go(0x8000) == GBX_OK && !memcmp(fl, want, sizeof fl) && closed());
    for (uint32_t k = 1; k <= 12; k++) for (uint32_t ev = 97; ev < 9000; ev = ev * 5 + 1) {   /* 書きおわりが遅く、次の命令を聞きのがす */
        cart(); fw_fast = 1; fill(game, 0x8000, 99, 0, 0, 0); slowAt = k; slowEvery = ev;
        int r = go(0x8000); slowEvery = 0;
        OK(r == GBX_OK && !memcmp(fl, want, sizeof fl) && closed());
        if (k >= 2 && ev == 97) OK(!fw_fast);               /* 多い時は、残りをゆっくりにする */
    }
    slip = tries = 0; uint32_t stop = 0;
    for (uint32_t d = 257; d < 60000; d += 1709, tries++) { /* はやい時に、命令が 1 つこぼれる。書けたと言うなら、全部の読みくらべで分かる */
        cart(); fw_fast = 1; fill(game, 0x8000, 99, 0, 0, 0); dropWrite = d;
        int r = go(0x8000); dropWrite = 0; OK(!erasing);
        blank_read(&io, back, 0, 0);
        if (r == GBX_OK && blank_diff(back, want, sizeof back, &a)) slip++;
        if (r != GBX_OK) stop++;
        bad = 0; fw_fast = 1; OK(go(0x8000) == GBX_OK && !memcmp(fl, want, sizeof fl));      /* もう一度やれば、仕上がる */
    }
    printf("（はやい時：こぼれた %d 回のうち、止まる %u 回、最後の読みくらべで見つかる %d 回）\n", tries, stop, slip);

    cart(); fw_make_want(want, game, 0x8000);               /* 控えとくらべる所 */
    OK(fw_compare_now(old, old, want) == FW_NOW_SAME);
    memcpy(now, old, sizeof now); memset(now + 0x2000, 0xFF, 0x2000); OK(fw_compare_now(now, old, want) == FW_NOW_PART);
    for (i = 0x2000; i < 0x2100; i++) now[i] = want[i];
    OK(fw_compare_now(now, old, want) == FW_NOW_PART);
    for (i = 0x3000; i < 0x3FFF && (old[i] == 0x11 || want[i] == 0x11); i++) { }
    now[i] = 0x11; OK(fw_compare_now(now, old, want) == FW_NOW_OTHER);

    fill(game, 0x8000, 1, 0, 0, 0);                         /* 書く前に断る形 */
    memcpy(game + 0x104, old + 0x104, 48); fw_game_look(game, 0x8000, old, &g); OK(g.logoSame && !g.logoBlank);
    memset(game + 0x104, 0, 48); fw_game_look(game, 0x8000, old, &g); OK(g.logoBlank && g.why == FW_GAME_OK);
    game[0x140] ^= 1; fw_game_look(game, 0x8000, old, &g); OK(g.why == FW_GAME_HEADER); game[0x140] ^= 1;
    fw_game_look(game, 0x7FFF, old, &g); OK(g.why == FW_GAME_SIZE);
    fw_game_look(game, 0x10000, old, &g); OK(g.why == FW_GAME_SIZE);
    game[0x147] = 0x13; fix(game); fw_game_look(game, 0x8000, old, &g); OK(g.why == FW_GAME_MAPPER);
    game[0x147] = 0x1B; game[0x149] = 4; fix(game); fw_game_look(game, 0x8000, old, &g); OK(g.why == FW_GAME_RAM);
    printf("消して書く：%d 通り、%d だめ\n", npass, nfail);
    return nfail != 0;
}
