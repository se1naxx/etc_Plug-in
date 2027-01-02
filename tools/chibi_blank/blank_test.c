/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* blank_test.c — 偽のチビ（L1）と偽のカートで確かめる。実機も ROM も要らない。
 * カートへ送った書きこみを全部おぼえて、バンクの番号のほかに何も送っていないことを見る。 */
#include "blank_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int npass, nfail;
#define OK(c) do { if (c) npass++; else { nfail++; printf("NG %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t *rom, A[BLANK_SIZE], B[BLANK_SIZE];
static uint32_t romLen, bankN, addr, size, clk;
static uint8_t q[0x4000]; static uint32_t qn;
static uint32_t writes[70000][2], nw, unknown, resets, reads;
static int stuck, dropAt, deadAt, flipAt;

static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static void put(uint8_t v) { q[qn++] = v; }
static int f_write(void *c, const uint8_t *b, uint32_t n) {
    (void)c;
    if (b[0] == GBX_CMD_SET_VARIABLE && n == 10) {
        if (b[1] == 4 && be(b + 2) == GBX_VAR32_ADDRESS) addr = be(b + 6);
        else if (b[1] == 2 && be(b + 2) == GBX_VAR16_TRANSFER_SIZE) size = be(b + 6);
        else if (b[1] != 1) unknown++;
    } else if (b[0] == GBX_CMD_DMG_CART_WRITE && n == 6) {
        uint32_t a = be(b + 1);
        writes[nw][0] = a; writes[nw++][1] = b[5];
        if (!stuck && a >= 0x2000 && a < 0x3000) bankN = b[5];
    } else if (n == 1 && b[0] == GBX_CMD_DMG_CART_READ) {
        reads++;
        uint32_t k = size;
        if (deadAt && (int)reads >= deadAt) return 0;
        if ((int)reads == dropAt) k -= 7;                       /* 途中で 7 バイト届かない */
        for (uint32_t i = 0; i < k; i++, addr++) {
            uint32_t x = addr < 0x4000 ? addr : bankN * BLANK_BANK + (addr - 0x4000);
            uint8_t v = rom[x % romLen];
            if ((int)reads == flipAt && i == 5) v ^= 1;         /* 接触の悪いカート */
            put(v);
        }
    } else if (n == 1 && b[0] == GBX_CMD_DMG_MBC_RESET) { resets++; bankN = 1; put(1); }
    else if (n != 1 || (b[0] != GBX_CMD_SET_MODE_DMG && b[0] != GBX_CMD_SET_VOLTAGE_5V)) unknown++;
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

static void cart(uint32_t len, int fill) {
    free(rom); rom = malloc(len); romLen = len;
    uint32_t s = 12345;
    for (uint32_t i = 0; i < len; i++) { s = s * 1103515245u + 12345u; rom[i] = fill < 0 ? (uint8_t)(s >> 16) : (uint8_t)fill; }
    qn = nw = unknown = resets = reads = 0; bankN = 1; stuck = dropAt = deadAt = flipAt = 0;
}
/* 送ってよいのは、0x3000 に 0 と、0x2000 にバンクの番号だけ */
static int only_banks(void) {
    for (uint32_t i = 0; i < nw; i++)
        if (!(writes[i][0] == 0x3000 && writes[i][1] == 0) && writes[i][0] != 0x2000) return 0;
    return unknown == 0;
}
static uint32_t lastTick; static void tick(uint32_t d) { lastTick = d; }

int main(void) {
    BlankLook k; uint32_t first;

    cart(BLANK_SIZE, -1);                                       /* 4MB、中身あり */
    OK(blank_read(&io, A, 0, tick) == GBX_OK && lastTick == BLANK_BANKS);
    OK(blank_read(&io, B, 1, 0) == GBX_OK);
    OK(!memcmp(A, rom, BLANK_SIZE) && !memcmp(B, rom, BLANK_SIZE));
    OK(only_banks() && nw == 2 * BLANK_BANKS && resets == 4);
    OK(blank_diff(A, B, BLANK_SIZE, &first) == 0 && first == BLANK_SIZE);
    blank_look(A, &k); OK(!k.same && !k.rest && !k.flat && k.period == BLANK_SIZE && k.used == 256 && !k.header);

    cart(BLANK_SIZE, 0xFF);                                     /* まっさら */
    OK(blank_read(&io, A, 0, 0) == GBX_OK && only_banks());
    blank_look(A, &k); OK(k.same && k.value == 0xFF && k.used == 0 && !k.header);
    cart(BLANK_SIZE, 0x00);
    OK(blank_read(&io, A, 0, 0) == GBX_OK);
    blank_look(A, &k); OK(k.same && k.value == 0 && !k.header);

    for (uint32_t len = 0x8000; len < BLANK_SIZE; len <<= 1) {  /* 実物が小さいと、くり返す */
        cart(len, -1);
        OK(blank_read(&io, A, 0, 0) == GBX_OK);
        blank_look(A, &k); OK(k.period == len && !k.rest);
    }

    cart(BLANK_SIZE, 0xFF);                                     /* 32KB のゲームが入っている */
    uint8_t x = 0;
    for (uint32_t i = 0; i < 0x8000; i++) rom[i] = (uint8_t)(i * 7 >> 3);
    for (uint32_t i = 0x134; i < 0x14D; i++) x = (uint8_t)(x - rom[i] - 1);
    rom[0x14D] = x;
    OK(blank_read(&io, A, 0, 0) == GBX_OK);
    blank_look(A, &k); OK(k.header && k.used == 2 && k.period == BLANK_SIZE && !k.rest);
    A[0x14D] ^= 1; blank_look(A, &k); OK(!k.header);

    cart(BLANK_SIZE, -1); stuck = 1;                            /* バンクが切り替わらない（1 番のまま）。先頭は違う中身 */
    OK(memcmp(rom, rom + BLANK_BANK, BLANK_BANK) != 0);
    OK(blank_read(&io, A, 0, 0) == GBX_OK && blank_read(&io, B, 1, 0) == GBX_OK && !memcmp(A, B, BLANK_SIZE));
    blank_look(A, &k); OK(k.rest && !k.flat && !k.same && k.period == BLANK_SIZE);
    A[BLANK_SIZE - 1] ^= 1; blank_look(A, &k); OK(!k.rest);     /* 最後の 1 バイトだけ違う */
    cart(BLANK_SIZE, -1); stuck = 1;                            /* 先頭も同じ中身の時 */
    memcpy(rom, rom + BLANK_BANK, BLANK_BANK);
    OK(blank_read(&io, A, 0, 0) == GBX_OK);
    blank_look(A, &k); OK(k.rest && !k.flat && k.period == BLANK_BANK);

    cart(BLANK_SIZE, 0xFF);                                     /* 先頭のバンクだけに中身。後ろは空 */
    for (uint32_t i = 0; i < BLANK_BANK; i++) rom[i] = (uint8_t)(i * 7 >> 3);
    OK(blank_read(&io, A, 0, 0) == GBX_OK);
    blank_look(A, &k); OK(k.rest && k.flat && k.fill == 0xFF && k.used == 1 && !k.same);

    cart(BLANK_SIZE, -1); dropAt = 900;                         /* 途中で足りない → 読み直して、正しくそろう */
    OK(blank_read(&io, A, 0, 0) == GBX_OK && !memcmp(A, rom, BLANK_SIZE) && gbx_stat.retries == 1 && only_banks());
    cart(BLANK_SIZE, -1); deadAt = 900;                         /* 途中で黙る → 必ず終わる */
    OK(blank_read(&io, A, 0, 0) == GBX_E_TIMEOUT && only_banks());

    cart(BLANK_SIZE, -1); flipAt = 300;                         /* 1 ビット化けた → 2 回目との違いで分かる */
    OK(blank_read(&io, A, 0, 0) == GBX_OK && blank_read(&io, B, 1, 0) == GBX_OK);
    OK(blank_diff(A, B, BLANK_SIZE, &first) == 1 && first == 299 * 0x100 + 5);

    OK(blank_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
    printf("まっさらカートの控え：%d 通り、%d だめ\n", npass, nfail);
    free(rom);
    return nfail != 0;
}
