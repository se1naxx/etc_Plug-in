/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* flash_write.c — 説明は flash_write.h */
#include "flash_write.h"

#define PAGE 0x100u
uint32_t fw_where, fw_again;
int fw_fast;
static uint32_t fastBad;

uint32_t fw_sector_addr(uint32_t n) { return n < 8 ? n * 0x2000u : (n - 7) * 0x10000u; }
uint32_t fw_sector_size(uint32_t n) { return n < 8 ? 0x2000u : 0x10000u; }

void fw_game_look(const uint8_t *g, uint32_t len, const uint8_t *cart, FwGame *o) {
    uint8_t x = 0;
    uint32_t i;
    for (i = 0; i < sizeof *o; i++) ((volatile uint8_t *)o)[i] = 0;
    if (len < 0x8000 || len > BLANK_SIZE || (len & (len - 1))) { o->why = FW_GAME_SIZE; return; }
    for (i = 0; i < 16 && g[0x134 + i] >= 0x20 && g[0x134 + i] < 0x7F; i++) o->title[i] = (char)g[0x134 + i];
    o->type = g[0x147]; o->ramCode = g[0x149];
    o->romHeader = g[0x148] <= 7 ? 0x8000u << g[0x148] : 0;
    o->logoBlank = o->logoSame = 1;
    for (i = 0x104; i < 0x134; i++) {
        if (g[i] != 0x00) o->logoBlank = 0;
        if (g[i] != cart[i]) o->logoSame = 0;
    }
    for (i = 0x134; i < 0x14D; i++) x = (uint8_t)(x - g[i] - 1);
    if (x != g[0x14D]) o->why = FW_GAME_HEADER;
    else if (o->romHeader != len) o->why = FW_GAME_SIZE;
    else if (o->type != 0x00 && !(o->type >= 0x19 && o->type <= 0x1E)) o->why = FW_GAME_MAPPER;
    else if (o->ramCode > 3 || (o->type == 0 && o->ramCode)) o->why = FW_GAME_RAM;      /* このカートの RAM は 32KB まで */
}

int fw_compare_now(const uint8_t *now, const uint8_t *backup, const uint8_t *want) {
    int r = FW_NOW_SAME;
    for (uint32_t i = 0; i < BLANK_SIZE; i++) {
        if (now[i] == backup[i]) continue;
        if (now[i] != 0xFF && now[i] != want[i]) return FW_NOW_OTHER;
        r = FW_NOW_PART;
    }
    return r;
}

void fw_make_want(uint8_t *want, const uint8_t *game, uint32_t len) {
    for (uint32_t i = 0; i < BLANK_SIZE; i++) want[i] = i < len ? game[i] : 0xFF;
}

uint32_t fw_plan(const uint8_t *now, const uint8_t *want, uint8_t erase[FW_SECTORS], uint8_t write[FW_SECTORS]) {
    uint32_t n = 0;
    for (uint32_t s = 0; s < FW_SECTORS; s++) {
        uint32_t a = fw_sector_addr(s), e = a + fw_sector_size(s);
        int differ = 0, dirty = 0, data = 0;
        for (; a < e; a++) {
            if (now[a] != want[a]) differ = 1;
            if (now[a] != 0xFF) dirty = 1;
            if (want[a] != 0xFF) data = 1;
        }
        erase[s] = (uint8_t)(differ && dirty);
        write[s] = (uint8_t)(differ && data);
        n += erase[s];
    }
    return n;
}

/* 0 番のバンクは 0x0000 の側から、ほかは 0x4000 の側から見る。
 * 0 番に書く値は MBC5 のバンクの番号にも入ってしまうので、番号は毎回決めなおす */
static uint32_t cpu(uint32_t a) { return a < BLANK_BANK ? a : 0x4000u + (a & 0x3FFFu); }
static int bank(const GbxIo *io, uint32_t a) {
    int r;
    if (a < BLANK_BANK) return GBX_OK;
    if ((r = gbx_cart_write(io, 0x3000, 0))) return r;
    return gbx_cart_write(io, 0x2000, (uint8_t)(a >> 14));
}
/* AAA←AA、555←55。ここまでは、どの命令も同じ */
static int unlock(const GbxIo *io) {
    int r = gbx_cart_write(io, 0xAAA, 0xAA);
    return r ? r : gbx_cart_write(io, 0x555, 0x55);
}

static int erase_sector(const GbxIo *io, uint32_t s) {
    static uint8_t buf[BLANK_BANK];
    uint32_t a = fw_sector_addr(s), e = a + fw_sector_size(s), i;
    int r;
    fw_where = a;
    if ((r = bank(io, a)) || (r = unlock(io)) || (r = gbx_cart_write(io, 0xAAA, 0x80))
        || (r = unlock(io)) || (r = gbx_cart_write(io, cpu(a), 0x30))) return r;
    /* 消している間は、読むと DQ7 が 0。全部 FF に見えたら終わり。最大 2 秒なので、5 秒でやめる。
     * 待つ間は読むだけで、カートへは何も書かない */
    uint64_t end = io->now(io->ctx) + 5000;
    for (;;) {
        if ((r = gbx_rom_read(io, cpu(a), buf, 0x40))) return r;
        for (i = 0; i < 0x40 && buf[i] == 0xFF; i++) { }
        if (i == 0x40) break;
        if (io->now(io->ctx) > end) return FW_E_ERASE;
    }
    while (a < e) {                                        /* 区画の全部が FF か */
        uint32_t n = e - a < BLANK_BANK ? e - a : BLANK_BANK;
        if ((r = bank(io, a)) || (r = gbx_rom_read(io, cpu(a), buf, n))) return r;
        for (i = 0; i < n; i++) if (buf[i] != 0xFF) { fw_where = a + i; return FW_E_ERASE; }
        a += n;
    }
    return GBX_OK;
}

/* はやい書き方。1 バイト分は AAA←AA、555←55、AAA←A0、番地←値、0000←F0（書きおわりを待つ間。書いている間は聞かれない） */
#define FAST_N 8u
static uint32_t put(uint8_t *b, uint32_t n, uint32_t a, uint8_t v) {
    b[n] = GBX_CMD_DMG_CART_WRITE; b[n + 1] = (uint8_t)(a >> 24); b[n + 2] = (uint8_t)(a >> 16); b[n + 3] = (uint8_t)(a >> 8); b[n + 4] = (uint8_t)a; b[n + 5] = v;
    return n + 6;
}
static int fast_page(const GbxIo *io, uint32_t a, const uint8_t *want) {
    uint8_t b[FAST_N * 30];
    uint32_t n = 0;
    for (uint32_t i = 0; i < PAGE; i++) {
        if (want[i] != 0xFF) {
            fw_where = a + i;
            n = put(b, n, 0xAAA, 0xAA); n = put(b, n, 0x555, 0x55); n = put(b, n, 0xAAA, 0xA0);
            n = put(b, n, cpu(a + i), want[i]); n = put(b, n, 0x0000, 0xF0);
        }
        if (n && (n == sizeof b || i == PAGE - 1)) { if (io->write(io->ctx, b, n)) return GBX_E_IO; n = 0; }
    }
    return GBX_OK;
}

/* 0x100 バイトを書いて、読んでくらべる。違うバイトだけ、3 回まで書きなおす */
static int write_page(const GbxIo *io, uint32_t a, const uint8_t *want) {
    uint8_t got[PAGE];
    uint32_t i;
    int r;
    for (i = 0; i < PAGE; i++) got[i] = 0xFF;
    for (int turn = 0; turn < 4; turn++) {
        uint32_t left = 0;
        if (turn && (r = gbx_cart_write(io, 0x0000, 0xF0))) return r;
        if ((r = bank(io, a))) return r;                             /* 1 番から後ろのページなら、書いている間に番号は変わらない */
        if (!turn && fw_fast) { if ((r = fast_page(io, a, want))) return r; }
        else for (i = 0; i < PAGE; i++) {
            if (got[i] == want[i]) continue;
            fw_where = a + i;
            if (want[i] & (uint8_t)~got[i]) return FW_E_VERIFY;      /* 0 から 1 へは、消さないと戻せない */
            if (turn) fw_again++;
            if ((r = unlock(io)) || (r = gbx_cart_write(io, 0xAAA, 0xA0))
                || (r = gbx_cart_write(io, cpu(a + i), want[i]))) return r;
        }
        if ((r = gbx_rom_read(io, cpu(a), got, PAGE))) return r;
        for (i = PAGE; i-- > 0; ) if (got[i] != want[i]) { left++; fw_where = a + i; }
        if (!left) return GBX_OK;
        if (!turn && fw_fast && ++fastBad > FW_FAST_BAD) fw_fast = 0;
    }
    return FW_E_VERIFY;
}

static int body(const GbxIo *io, const uint8_t *want, const uint8_t erase[FW_SECTORS], const uint8_t write[FW_SECTORS], void (*tick)(int, uint32_t, uint32_t)) {
    uint32_t s, total = 0, done = 0;
    int r;
    gbx_stat_reset();
    if ((r = gbx_mode_dmg(io)) || (r = gbx_cart_write(io, 0x0000, 0xF0))) return r;
    for (s = 0; s < FW_SECTORS; s++) total += erase[s];
    for (s = 0; s < FW_SECTORS; s++) if (erase[s]) {
        if ((r = erase_sector(io, s))) return r;
        if (tick) tick(0, ++done, total);
    }
    for (total = done = 0, s = 0; s < FW_SECTORS; s++) if (write[s]) total += fw_sector_size(s) / PAGE;
    for (s = 0; s < FW_SECTORS; s++) if (write[s])
        for (uint32_t a = fw_sector_addr(s), e = a + fw_sector_size(s); a < e; a += PAGE) {
            uint32_t i;
            for (i = 0; i < PAGE && want[a + i] == 0xFF; i++) { }
            if (i < PAGE && (r = write_page(io, a, want + a))) return r;
            if (tick) tick(1, ++done, total);
        }
    return GBX_OK;
}

int fw_run(const GbxIo *io, const uint8_t *want, const uint8_t erase[FW_SECTORS], const uint8_t write[FW_SECTORS], void (*tick)(int, uint32_t, uint32_t)) {
    int r, r2, r3, r4;
    fw_where = fw_again = fastBad = 0;
    r = body(io, want, erase, write, tick);
    r2 = gbx_cart_write(io, 0x0000, 0xF0);
    r3 = gbx_cart_write(io, 0x0000, 0x00);                  /* 前が失敗しても、閉じる所まで全部ためす */
    r4 = gbx_mbc_reset(io);
    return r ? r : r2 ? r2 : r3 ? r3 : r4;
}
