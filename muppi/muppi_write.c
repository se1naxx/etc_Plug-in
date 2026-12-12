/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_write.c — 書き込みの計画（MuppiWritePlan）を確かめる。libc なし */
#include "../include/muppi_write.h"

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

int muppi_map_entry(uint8_t cartType, uint32_t romSize, uint32_t ramSize, uint32_t block, uint8_t out[3]) {
    uint8_t mapper;
    if (cartType == 0x00) mapper = 0;
    else if (cartType == 0x01) mapper = 1;
    else if (cartType == 0x19) mapper = 5;
    else return MUPPI_WE_FUTURE;                     /* まだ形が分からない種類 */
    if (ramSize) return MUPPI_WE_FUTURE;             /* セーブありの形は、まだ確かめていない */
    if (block < 1 || block > 7) return MUPPI_WE_RANGE;
    uint8_t n = 0; uint32_t sz = 0x8000;
    while (sz < romSize && n < 5) { sz <<= 1; n++; }
    if (sz != romSize) return MUPPI_WE_FORMAT;       /* 32 KB〜1 MB の 2 のべき乗だけ */
    if (block * MUPPI_W_BLOCK + romSize > MUPPI_W_END) return MUPPI_WE_RANGE;
    out[0] = (uint8_t)(mapper << 5 | n << 2);
    out[1] = (uint8_t)(block * 4);
    out[2] = 0;
    return MUPPI_WE_OK;
}

int muppi_map_apply(const uint8_t cur[128], uint32_t index, const uint8_t entry[3], uint8_t out[128]) {
    if (!cur || !entry || !out) return MUPPI_WE_FORMAT;
    if (cur[0x7F] != 0x00) return MUPPI_WE_FORMAT;
    if (index < 1 || index > 7) return MUPPI_WE_RANGE;
    if (cur[index * 3] != 0xFF || cur[index * 3 + 1] != 0xFF || cur[index * 3 + 2] != 0xFF) return MUPPI_WE_RANGE;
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
    uint8_t m = p->mapEntry[0] >> 5, n = (p->mapEntry[0] >> 2) & 7;
    if ((m != 0 && m != 1 && m != 5) || (p->mapEntry[0] & 3) || p->mapEntry[2] != 0 || n > 5) return MUPPI_WE_FORMAT;   /* 作れる形だけ */
    uint32_t blk = p->mapEntry[1] / 4u, blocks = ((0x8000u << n) + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    if ((p->mapEntry[1] & 3) || blk < 1 || blk + blocks > 8) return MUPPI_WE_RANGE;
    if (p->firstBlock != blk || p->blockCount != blocks) return MUPPI_WE_MISMATCH;
    return MUPPI_WE_OK;
}

int muppi_write_build_w2(uint8_t cartType, uint32_t romSize, uint32_t ramSize, uint32_t block, uint32_t index,
                         const char *title, MuppiWritePlan *out) {
    if (!out || !title) return MUPPI_WE_FORMAT;
    uint8_t *z = (uint8_t *)out;
    for (uint32_t i = 0; i < sizeof *out; i++) z[i] = 0;
    uint8_t e[3];
    int rc = muppi_map_entry(cartType, romSize, ramSize, block, e);
    if (rc) return rc;
    out->version = MUPPI_WRITE_VERSION; out->structSize = sizeof *out; out->flags = MUPPI_W_HAS_MAP;
    out->title = title; out->firstBlock = block; out->blockCount = (romSize + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    out->mapIndex = index; out->mapEntry[0] = e[0]; out->mapEntry[1] = e[1]; out->mapEntry[2] = e[2];
    return muppi_write_check_w2(out);
}

static void put2(uint8_t *o, uint32_t v) { o[0] = (uint8_t)('0' + v / 10 % 10); o[1] = (uint8_t)('0' + v % 10); }

int muppi_dir_record(uint32_t index, uint32_t block, uint32_t count, const char code[12],
                     const uint8_t *sjis, uint32_t sjisLen, const uint8_t bitmap[112],
                     uint32_t year, uint32_t month, uint32_t day, uint32_t hour, uint32_t minute, uint32_t second,
                     const char mark[8], uint8_t out[512]) {
    if (!code || !bitmap || !mark || !out || (sjisLen && !sjis)) return MUPPI_WE_FORMAT;
    if (index < 1 || index > 7 || block < 1 || count < 1 || block + count > 8) return MUPPI_WE_RANGE;
    if (sjisLen > 44 || year < 1000 || year > 9999 || month < 1 || month > 12 || day < 1 || day > 31
        || hour > 23 || minute > 59 || second > 59) return MUPPI_WE_FORMAT;
    for (int i = 0; i < 8; i++) if ((uint8_t)mark[i] < 0x20 || (uint8_t)mark[i] > 0x7E) return MUPPI_WE_FORMAT;
    for (int i = 0; i < 512; i++) out[i] = 0xFF;
    out[0] = (uint8_t)index; out[1] = (uint8_t)block; out[2] = 0; out[3] = (uint8_t)count;
    out[4] = out[5] = out[6] = 0;
    for (int i = 0; i < 12; i++) out[0x07 + i] = (uint8_t)code[i];
    for (int i = 0; i < 44; i++) out[0x13 + i] = i < (int)sjisLen ? sjis[i] : 0x20;
    for (int i = 0; i < 112; i++) out[0x3F + i] = bitmap[i];
    for (int i = 0xAF; i < 0x1BF; i++) out[i] = 0x00;
    uint8_t *r = out + 0x1BF;   /* MM/DD/YYYYHH:MM:SS + 印 8 字 */
    put2(r, month); r[2] = '/'; put2(r + 3, day); r[5] = '/'; put2(r + 6, year / 100); put2(r + 8, year % 100);
    put2(r + 10, hour); r[12] = ':'; put2(r + 13, minute); r[15] = ':'; put2(r + 16, second);
    for (int i = 0; i < 8; i++) r[18 + i] = (uint8_t)mark[i];
    return MUPPI_WE_OK;
}
