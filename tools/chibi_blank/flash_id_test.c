/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_id_test.c — 偽のチビと偽のフラッシュで、名前を聞く所を確かめる */
#include "flash_id.h"
#include <stdio.h>
#include <string.h>

static int npass, nfail;
#define OK(c) do { if (c) npass++; else { nfail++; printf("NG %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t rom[0x4000], q[0x1000];
static uint32_t qn, addr, size, clk, reads, nw, unknown;
static uint32_t wr[64][2];
static int flash, swap, idmode, step, ram, deadAt, liveAt, resets, stay;
static uint8_t ID[4];

static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static uint8_t line(uint8_t v) { return swap ? flash_swap01(v) : v; }
static void cart_write(uint32_t a, uint8_t raw) {
    uint8_t v = line(raw);
    wr[nw][0] = a; wr[nw++][1] = raw;
    if (a < 0x2000) ram = (raw & 15) == 0x0A;               /* 下 4 ビットだけ見る、ゆるい MBC5 のつもり */
    if (!flash) return;
    if (v == 0xF0) { if (!stay) idmode = 0; step = 0; }
    else if (step == 0 && a == 0xAAA && v == 0xAA) step = 1;
    else if (step == 1 && a == 0x555 && v == 0x55) step = 2;
    else if (step == 2 && a == 0xAAA && v == 0x90) { idmode = 1; step = 0; }
    else step = 0;
}
static uint8_t cart_read(uint32_t a) {
    if (!idmode) return rom[a & 0x3FFF];
    switch (a & 0xFF) { case 0: return line(ID[0]); case 2: return line(ID[1]); case 0x1C: return line(ID[2]); case 0x1E: return line(ID[3]); }
    return 0;
}
static int f_write(void *c, const uint8_t *b, uint32_t n) {
    (void)c;
    if (b[0] == GBX_CMD_SET_VARIABLE && n == 10) {
        if (b[1] == 4) addr = be(b + 6); else if (b[1] == 2) size = be(b + 6);
    } else if (b[0] == GBX_CMD_DMG_CART_WRITE && n == 6) cart_write(be(b + 1), b[5]);
    else if (n == 1 && b[0] == GBX_CMD_DMG_CART_READ) {
        reads++;
        if (deadAt && (int)reads >= deadAt && !(liveAt && (int)reads >= liveAt)) return 0;
        for (uint32_t i = 0; i < size; i++) q[qn++] = cart_read(addr++);
    } else if (n == 1 && b[0] == GBX_CMD_DMG_MBC_RESET) { q[qn++] = 1; resets++; }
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

static void cart(int fl, int sw, uint8_t dev) {
    for (uint32_t i = 0; i < sizeof rom; i++) rom[i] = (uint8_t)(i * 7 + 3);
    flash = fl; swap = sw; ID[0] = 1; ID[1] = 0x7E; ID[2] = dev; ID[3] = 0;
    qn = nw = unknown = reads = 0; idmode = step = ram = deadAt = liveAt = resets = stay = 0;
}
/* 消す（80・30・10）、書く（A0・25・29）命令と、決めた番地のほかへの書きこみが、1 つも無いこと */
static int harmless(void) {
    for (uint32_t i = 0; i < nw; i++) {
        uint32_t a = wr[i][0], v = wr[i][1];
        if (!((a == 0 && (v == 0xF0 || v == 0)) || (a == 0xAAA && (v == 0xAA || v == 0xA9 || v == 0x90)) || (a == 0x555 && (v == 0x55 || v == 0x56)))) return 0;
    }
    return unknown == 0;
}

int main(void) {
    FlashId f;
    cart(1, 0, 0x1A);                                       /* 本命 */
    OK(!flash_id_read(&io, &f) && f.kind == FLASH_ID_W29GL032CB && !f.swapped && f.restored);
    OK(harmless() && !idmode && !ram);
    cart(1, 1, 0x1A);                                       /* D0 と D1 が入れ替わった基板 */
    OK(!flash_id_read(&io, &f) && f.kind == FLASH_ID_W29GL032CB && f.swapped && f.restored);
    OK(harmless() && !idmode && !ram);
    cart(1, 0, 0x1D);                                       /* 似ているけれど別のチップ */
    OK(!flash_id_read(&io, &f) && f.kind == FLASH_ID_OTHER && f.id[2] == 0x1D && f.restored && harmless());
    cart(1, 0, 0x1A); ID[3] = 1;                            /* 上からの形（CT） */
    OK(!flash_id_read(&io, &f) && f.kind == FLASH_ID_OTHER);
    cart(0, 0, 0);                                          /* ふつうの ROM。答えない */
    OK(!flash_id_read(&io, &f) && f.kind == FLASH_ID_NONE && f.restored && harmless() && !ram);
    cart(1, 0, 0x1A); stay = 1;                             /* 名前の状態から戻らない → 分かる */
    OK(!flash_id_read(&io, &f) && !f.restored);
    cart(1, 0, 0x1A); deadAt = 2;                           /* 名前を読む所で黙る → 必ず終わり、F0 も送ってある */
    OK(flash_id_read(&io, &f) != 0 && !idmode && f.kind == FLASH_ID_NONE && harmless());
    OK(!ram && resets == 2);                                /* 失敗した時も、鍵を閉じて、MBC をもどしてある */
    cart(1, 0, 0x1A); deadAt = 2; liveAt = 0; reads = 0;    /* 途中だけ黙って、そのあと答える → 失敗は失敗、でも元にもどったことは分かる */
    { int hit = 0; for (int l = 3; l < 60 && !hit; l++) { cart(1, 0, 0x1A); deadAt = 2; liveAt = l; if (flash_id_read(&io, &f) && f.restored) hit = 1; if (idmode || ram || resets != 2) break; } OK(hit && f.kind == FLASH_ID_NONE && harmless()); }
    for (int v = 0; v < 256; v++) if (flash_swap01(flash_swap01((uint8_t)v)) != v) nfail++;
    OK(flash_swap01(0xAA) == 0xA9 && flash_swap01(0x55) == 0x56 && flash_swap01(0xF0) == 0xF0);
    printf("フラッシュの名前：%d 通り、%d だめ\n", npass, nfail);
    return nfail != 0;
}
