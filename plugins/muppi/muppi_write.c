/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_write.c — 書き込みの計画（MuppiWritePlan）を確かめる。libc なし */
#include "../../include/muppi_write.h"

int muppi_write_check_w1(const MuppiWritePlan *p) {
    if (!p || p->version != MUPPI_WRITE_VERSION
        || p->structSize < offsetof(MuppiWritePlan, title) + sizeof(p->title)) return MUPPI_WE_FORMAT;
    if (p->flags & (MUPPI_W_HAS_MAP | MUPPI_W_HAS_DIR)) return MUPPI_WE_FUTURE;
    if (p->flags) return MUPPI_WE_FORMAT;                    /* 知らない印も断る */
    if (!p->data || !p->title || p->flashLen == 0) return MUPPI_WE_FORMAT;
    if ((p->flashStart % MUPPI_W_PAGE) || (p->flashLen % MUPPI_W_PAGE)) return MUPPI_WE_RANGE;
    if (p->flashStart < MUPPI_W_MIN || p->flashStart >= MUPPI_W_END || p->flashLen > MUPPI_W_END - p->flashStart)
        return MUPPI_WE_RANGE;
    uint32_t first = p->flashStart / MUPPI_W_BLOCK;
    uint32_t last = (p->flashStart + p->flashLen - 1) / MUPPI_W_BLOCK;
    if (p->firstBlock != first || p->blockCount != last - first + 1) return MUPPI_WE_MISMATCH;
    return MUPPI_WE_OK;
}

int muppi_write_build_w1(const uint8_t *rom, uint32_t romSize, uint32_t block, int stage, const char *title,
                         uint8_t *buf, uint32_t bufCap, MuppiWritePlan *out) {
    if (!rom || !buf || !out || !title || romSize < 0x8000) return MUPPI_WE_FORMAT;
    if (block < MUPPI_W_MIN / MUPPI_W_BLOCK || block >= MUPPI_W_END / MUPPI_W_BLOCK) return MUPPI_WE_RANGE;
    uint32_t base = block * MUPPI_W_BLOCK;
    if (romSize > MUPPI_W_END - base) return MUPPI_WE_RANGE;
    uint32_t off, len;
    if (stage == MUPPI_STAGE_TEST1) { off = 0x4000; len = MUPPI_W_PAGE; }
    else if (stage == MUPPI_STAGE_TEST2) { off = 0; len = MUPPI_W_PAGE; }
    else if (stage == MUPPI_STAGE_FULL) { off = 0; len = (romSize + MUPPI_W_PAGE - 1) / MUPPI_W_PAGE * MUPPI_W_PAGE; }
    else return MUPPI_WE_FORMAT;
    if (len > bufCap) return MUPPI_WE_FORMAT;
    for (uint32_t i = 0; i < len; i++) buf[i] = off + i < romSize ? rom[off + i] : 0xFF;
    uint8_t *z = (uint8_t *)out;
    for (uint32_t i = 0; i < sizeof *out; i++) z[i] = 0;
    out->version = MUPPI_WRITE_VERSION; out->structSize = sizeof *out; out->flags = 0;
    out->flashStart = base + off; out->flashLen = len; out->data = buf; out->title = title;
    out->firstBlock = out->flashStart / MUPPI_W_BLOCK;
    out->blockCount = (out->flashStart + len - 1) / MUPPI_W_BLOCK - out->firstBlock + 1;
    return muppi_write_check_w1(out);
}

int muppi_write_precheck(const uint8_t *flash, uint32_t flashSize, const MuppiWritePlan *p, uint32_t *where) {
    if (where) *where = 0;
    if (!flash || !p || !p->data || p->flashLen > flashSize || p->flashStart > flashSize - p->flashLen) return MUPPI_PRE_CONFLICT;
    uint32_t nSame = 0, nBlank = 0;
    for (uint32_t o = 0; o < p->flashLen; o += MUPPI_W_PAGE) {
        int blank = 1, same = 1;
        for (uint32_t i = 0; i < MUPPI_W_PAGE && o + i < p->flashLen; i++) {
            uint8_t v = flash[p->flashStart + o + i];
            if (v != 0xFF) blank = 0;
            if (v != p->data[o + i]) same = 0;
        }
        if (same) nSame++;
        else if (blank) nBlank++;
        else { if (where) *where = p->flashStart + o; return MUPPI_PRE_CONFLICT; }
    }
    if (!nBlank) return MUPPI_PRE_SAME;
    return nSame ? MUPPI_PRE_RESUME : MUPPI_PRE_NEW;
}

/* ヘッダーの種類 → 地図の種類のビット。作れない種類は -1 */
static int map_mapper(uint8_t t) {
    switch (t) {
    case 0x00: return 0;
    case 0x01: case 0x02: case 0x03: return 1;
    case 0x05: case 0x06: return 2;
    case 0x11: case 0x12: case 0x13: return 3;
    case 0x19: case 0x1A: case 0x1B: return 5;
    default: return -1;                              /* 時計つき・振動つき・ほか：まだ形を確かめていない */
    }
}
static int has_ram(uint8_t t) { return t == 0x02 || t == 0x03 || t == 0x12 || t == 0x13 || t == 0x1A || t == 0x1B; }

int muppi_save_code(uint8_t cartType, uint8_t ramCode, uint8_t *code, uint32_t *units) {
    *code = 0; *units = 0;
    if (map_mapper(cartType) < 0) return MUPPI_WE_FUTURE;
    if (cartType == 0x05 || cartType == 0x06) { *code = 1; *units = 1; return MUPPI_WE_OK; }   /* MBC2 のセーブ（512 × 4 ビット） */
    if (!has_ram(cartType) || ramCode == 0) return MUPPI_WE_OK;                               /* セーブなし */
    if (ramCode == 1 || ramCode == 2) { *code = 2; *units = 1; return MUPPI_WE_OK; }          /* 2 KB・8 KB → 8 KB の枠 */
    if (ramCode == 3) { *code = 3; *units = 4; return MUPPI_WE_OK; }                          /* 32 KB */
    return MUPPI_WE_FUTURE;                                                                   /* 64 KB・128 KB：形が分からない */
}

/* 項目の 3 バイトから、セーブの印と場所を読む */
static uint8_t entry_save(const uint8_t e[3]) { return (uint8_t)((e[0] & 3) << 1 | e[1] >> 7); }
static uint32_t save_units(uint8_t code) { return code == 1 || code == 2 ? 1 : code == 3 ? 4 : 0; }

int muppi_map_entry(uint8_t cartType, uint32_t romSize, uint8_t ramCode, uint32_t block, uint32_t ramBlock, uint8_t out[3]) {
    int mapper = map_mapper(cartType);
    if (mapper < 0) return MUPPI_WE_FUTURE;          /* まだ形が分からない種類 */
    uint8_t code; uint32_t units;
    int rc = muppi_save_code(cartType, ramCode, &code, &units);
    if (rc) return rc;
    if (block < 1 || block > 7) return MUPPI_WE_RANGE;
    uint8_t n = 0; uint32_t sz = 0x8000;
    while (sz < romSize && n < 5) { sz <<= 1; n++; }
    if (sz != romSize) return MUPPI_WE_FORMAT;       /* 32 KB〜1 MB の 2 のべき乗だけ */
    if (block * MUPPI_W_BLOCK + romSize > MUPPI_W_END) return MUPPI_WE_RANGE;
    if (!units) ramBlock = 0;
    else if (ramBlock + units > 16 || (units == 4 && ramBlock % 4)) return MUPPI_WE_RANGE;   /* 128 KB の中。32 KB は 4 の倍数の位置 */
    out[0] = (uint8_t)(mapper << 5 | n << 2 | code >> 1);
    out[1] = (uint8_t)((code & 1) << 7 | block * 4);
    out[2] = (uint8_t)(ramBlock * 4);
    return MUPPI_WE_OK;
}

int muppi_map_sram_used(const uint8_t map[128], uint8_t used[16]) {
    for (int i = 0; i < 16; i++) used[i] = 0;
    for (int k = 0; k < 8; k++) {
        const uint8_t *e = map + k * 3;
        if (e[0] == 0xFF && e[1] == 0xFF && e[2] == 0xFF) continue;
        uint32_t u = save_units(entry_save(e));
        if (!u) continue;
        uint32_t at = e[2] / 4u;
        if ((e[2] & 3) || at + u > 16) return MUPPI_WE_FORMAT;
        for (uint32_t i = 0; i < u; i++) { if (used[at + i]) return MUPPI_WE_FORMAT; used[at + i] = 1; }
    }
    return MUPPI_WE_OK;
}

int muppi_map_sram_alloc(const uint8_t map[128], uint32_t units, uint32_t *ramBlock) {
    uint8_t used[16];
    *ramBlock = 0;
    int rc = muppi_map_sram_used(map, used);
    if (rc) return rc;
    if (!units) return MUPPI_WE_OK;
    uint32_t step = units == 4 ? 4 : 1;
    for (uint32_t at = 0; at + units <= 16; at += step) {
        uint32_t i = 0; while (i < units && !used[at + i]) i++;
        if (i == units) { *ramBlock = at; return MUPPI_WE_OK; }
    }
    return MUPPI_WE_RANGE;                           /* セーブの空きが足りない */
}

int muppi_map_apply(const uint8_t cur[128], uint32_t index, const uint8_t entry[3], uint8_t out[128]) {
    if (!cur || !entry || !out) return MUPPI_WE_FORMAT;
    if (cur[0x7F] != 0x00) return MUPPI_WE_FORMAT;
    if (index < 1 || index > 7) return MUPPI_WE_RANGE;
    if (cur[index * 3] != 0xFF || cur[index * 3 + 1] != 0xFF || cur[index * 3 + 2] != 0xFF) return MUPPI_WE_RANGE;
    uint8_t used[16];
    if (muppi_map_sram_used(cur, used)) return MUPPI_WE_FORMAT;
    uint32_t u = save_units(entry_save(entry)), at = entry[2] / 4u;
    if (u) {
        if ((entry[2] & 3) || at + u > 16) return MUPPI_WE_RANGE;
        for (uint32_t i = 0; i < u; i++) if (used[at + i]) return MUPPI_WE_RANGE;   /* ほかのゲームのセーブと重なる */
    } else if (entry[2] != 0) return MUPPI_WE_RANGE;
    for (int i = 0; i < 128; i++) out[i] = cur[i];
    for (int i = 0; i < 3; i++) out[index * 3 + i] = entry[i];
    return MUPPI_WE_OK;
}

int muppi_write_check_w2(const MuppiWritePlan *p) {
    if (!p || p->version != MUPPI_WRITE_VERSION
        || p->structSize < offsetof(MuppiWritePlan, mapEntry) + sizeof(p->mapEntry)) return MUPPI_WE_FORMAT;
    if (p->flags != MUPPI_W_HAS_MAP) return p->flags & MUPPI_W_HAS_DIR ? MUPPI_WE_FUTURE : MUPPI_WE_FORMAT;
    if (p->flashLen != 0 || !p->title) return MUPPI_WE_FORMAT;   /* 本体は書かない（もう書いてある） */
    if (p->mapIndex < 1 || p->mapIndex > 7) return MUPPI_WE_RANGE;
    const uint8_t *e = p->mapEntry;
    uint8_t m = e[0] >> 5, n = (e[0] >> 2) & 7, code = entry_save(e);
    if ((m != 0 && m != 1 && m != 2 && m != 3 && m != 5) || n > 5 || code > 3) return MUPPI_WE_FORMAT;   /* 作れる形だけ */
    if ((code == 1) != (m == 2)) return MUPPI_WE_FORMAT;          /* MBC2 のセーブは MBC2 だけ */
    if (m == 0 && code) return MUPPI_WE_FORMAT;                   /* ROM のみにセーブはない（作らない形） */
    uint32_t u = save_units(code), at = e[2] / 4u;
    if (u ? ((e[2] & 3) || at + u > 16 || (u == 4 && at % 4)) : e[2] != 0) return MUPPI_WE_RANGE;
    uint32_t blk = (e[1] & 0x7F) / 4u, blocks = ((0x8000u << n) + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    if ((e[1] & 3) || blk < 1 || blk + blocks > 8) return MUPPI_WE_RANGE;
    if (p->firstBlock != blk || p->blockCount != blocks) return MUPPI_WE_MISMATCH;
    return MUPPI_WE_OK;
}

int muppi_write_build_w2(uint8_t cartType, uint32_t romSize, uint8_t ramCode, uint32_t block, uint32_t ramBlock,
                         uint32_t index, const char *title, MuppiWritePlan *out) {
    if (!out || !title) return MUPPI_WE_FORMAT;
    uint8_t *z = (uint8_t *)out;
    for (uint32_t i = 0; i < sizeof *out; i++) z[i] = 0;
    uint8_t e[3];
    int rc = muppi_map_entry(cartType, romSize, ramCode, block, ramBlock, e);
    if (rc) return rc;
    out->version = MUPPI_WRITE_VERSION; out->structSize = sizeof *out; out->flags = MUPPI_W_HAS_MAP;
    out->title = title; out->firstBlock = block; out->blockCount = (romSize + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    out->mapIndex = index; out->mapEntry[0] = e[0]; out->mapEntry[1] = e[1]; out->mapEntry[2] = e[2];
    return muppi_write_check_w2(out);
}

static void put2(uint8_t *o, uint32_t v) { o[0] = (uint8_t)('0' + v / 10 % 10); o[1] = (uint8_t)('0' + v % 10); }

int muppi_dir_record(uint32_t index, const uint8_t entry[3], const char code[12],
                     const uint8_t *sjis, uint32_t sjisLen, const uint8_t bitmap[MUPPI_DIR_TITLE_BYTES],
                     uint32_t year, uint32_t month, uint32_t day, uint32_t hour, uint32_t minute, uint32_t second,
                     uint8_t out[512]) {
    static const char mark[8] = { 'M', 'U', 'P', 'P', 'I', '0', '0', '1' };   /* MUPPI_MARK。いつも入れる */
    if (!entry || !code || !bitmap || !out || (sjisLen && !sjis)) return MUPPI_WE_FORMAT;
    uint8_t m = entry[0] >> 5, n = (entry[0] >> 2) & 7, sc = entry_save(entry);
    if ((m != 0 && m != 1 && m != 2 && m != 3 && m != 5) || n > 5 || sc > 3 || (sc == 1) != (m == 2) || (m == 0 && sc)) return MUPPI_WE_FORMAT;
    uint32_t block = (entry[1] & 0x7F) / 4u, count = ((0x8000u << n) + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    uint32_t units = save_units(sc), ramBlock = entry[2] / 4u;
    if ((entry[1] & 3) || (entry[2] & 3)) return MUPPI_WE_FORMAT;
    if (index < 1 || index > 7 || block < 1 || block + count > 8) return MUPPI_WE_RANGE;
    if (units ? (ramBlock + units > 16) : entry[2] != 0) return MUPPI_WE_RANGE;
    static const uint16_t kSize[4] = { 0, 4, 64, 256 };      /* セーブの大きさ（128 バイト単位）：なし・MBC2・8 KB・32 KB */
    if (sjisLen > 44 || year < 1000 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31
        || hour > 23 || minute > 59 || second > 59) return MUPPI_WE_FORMAT;
    for (int i = 0; i < 512; i++) out[i] = 0xFF;
    out[0] = (uint8_t)index; out[1] = (uint8_t)block; out[2] = (uint8_t)(units ? ramBlock : 0); out[3] = (uint8_t)count;
    out[4] = 0; out[5] = (uint8_t)(kSize[sc] & 0xFF); out[6] = (uint8_t)(kSize[sc] >> 8);
    for (int i = 0; i < 12; i++) out[0x07 + i] = (uint8_t)code[i];
    for (int i = 0; i < 44; i++) out[0x13 + i] = i < (int)sjisLen ? sjis[i] : 0x20;
    for (int i = 0; i < MUPPI_DIR_TITLE_BYTES; i++) out[0x3F + i] = bitmap[i];
    for (int i = 0x3F + MUPPI_DIR_TITLE_BYTES; i < 0x1BF; i++) out[i] = 0x00;
    uint8_t *r = out + 0x1BF;   /* MM/DD/YYYYHH:MM:SS + 印 8 字 */
    put2(r, month); r[2] = '/'; put2(r + 3, day); r[5] = '/'; put2(r + 6, year / 100); put2(r + 8, year % 100);
    put2(r + 10, hour); r[12] = ':'; put2(r + 13, minute); r[15] = ':'; put2(r + 16, second);
    for (int i = 0; i < 8; i++) r[18 + i] = (uint8_t)mark[i];
    return MUPPI_WE_OK;
}

static int is_d(uint8_t c) { return c >= '0' && c <= '9'; }
int muppi_dir_has_mark(const uint8_t slot[512]) {
    if (!slot) return 0;
    const uint8_t *r = slot + 0x1BF;
    for (int i = 0; i < 18; i++) {   /* MM/DD/YYYYHH:MM:SS */
        uint8_t c = r[i];
        int sep = (i == 2 || i == 5) ? '/' : (i == 12 || i == 15) ? ':' : 0;
        if (sep ? c != sep : !is_d(c)) return 0;
    }
    if (r[18] != 'M' || r[19] != 'U' || r[20] != 'P' || r[21] != 'P' || r[22] != 'I') return 0;
    return is_d(r[23]) && is_d(r[24]) && is_d(r[25]);
}
