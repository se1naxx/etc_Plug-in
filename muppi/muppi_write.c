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
