/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_custom.c — 自作のメニューの組み立て（muppi_custom.h）。libc なし */
#include "muppi_custom.h"
#include "muppi_plan.h"
#include "muppi_menu_rom.h"
#include "../../include/muppi_write.h"

static int header_ok(const uint8_t *rom) {
    uint8_t x = 0;
    for (int i = 0x134; i <= 0x14C; i++) x = (uint8_t)(x - rom[i] - 1);
    return x == rom[0x14D];
}

int muppi_custom_begin(MuppiCustom *c, int lang, const uint8_t *curFlash, const uint8_t *curMap,
                       uint8_t *outFlash, uint8_t *outMap) {
    if (!c || !curFlash || !curMap || !outFlash || !outMap) return MUPPI_WE_FORMAT;
    if (lang != MUPPI_LANG_JA && lang != MUPPI_LANG_EN) return MUPPI_WE_FORMAT;
    /* 元のメニューを自作のメニューで上書きしない。自作のメニューがもうあるカートも相手にしない
       （そちらは、ふつうの書き込み・消す・入れ替えるで扱う） */
    if (muppi_flash_menu_kind(curFlash, MUPPI_W_END) != MUPPI_MENU_NONE) return MUPPI_WE_FORMAT;
    if (!header_ok(curFlash)) return MUPPI_WE_FORMAT;
    int logoZero = 1, logoFF = 1;
    for (int i = 0x104; i < 0x134; i++) {
        if (curFlash[i] != 0x00) logoZero = 0;
        if (curFlash[i] != 0xFF) logoFF = 0;
    }
    if (logoZero || logoFF) return MUPPI_WE_FORMAT;   /* 写すロゴがない（空のカートなど） */
    if (curMap[0x7F] != 0x00) return MUPPI_WE_FORMAT;

    for (uint32_t i = 0; i < MUPPI_W_END; i++) outFlash[i] = 0xFF;
    const uint8_t *menu = lang == MUPPI_LANG_EN ? muppi_menu_en : muppi_menu_ja;
    for (uint32_t i = 0; i < 0x4000; i++) outFlash[i] = menu[i];
    /* ロゴは書き込む先のカートから写す（このリポジトリには置かない） */
    for (int i = 0x104; i < 0x134; i++) outFlash[i] = curFlash[i];

    for (int i = 0; i < 128; i++) outMap[i] = curMap[i];
    outMap[0] = 0xA8; outMap[1] = 0x00; outMap[2] = 0x00;   /* 項目 0：メニュー（MBC5、128 KB、セーブなし） */
    for (int i = 3; i < 24; i++) outMap[i] = 0xFF;          /* 項目 1〜7 は、足すたびに埋める */

    c->flash = outFlash; c->map = outMap; c->count = 0;
    for (int b = 0; b < 8; b++) c->usedBlock[b] = b == 0;
    return MUPPI_WE_OK;
}

int muppi_custom_add(MuppiCustom *c, const uint8_t *rom, uint32_t romSize, uint32_t block, int fixHeader,
                     const uint8_t bitmap[MUPPI_DIR_TITLE_BYTES], const char *titleAscii,
                     uint32_t year, uint32_t month, uint32_t day, uint32_t hour, uint32_t minute, uint32_t second) {
    if (!c || !c->flash || !c->map || !rom || !bitmap || !titleAscii) return MUPPI_WE_FORMAT;
    if (c->count >= MUPPI_MAX_TITLES) return MUPPI_WE_RANGE;
    if (romSize < 0x8000 || block < 1 || block >= MUPPI_BLOCKS) return MUPPI_WE_RANGE;
    if (!fixHeader && !header_ok(rom)) return MUPPI_WE_FORMAT;
    uint8_t type = rom[0x147], romCode = rom[0x148], ramCode = rom[0x149];
    /* 地図の項目の大きさ：ファイルの大きさとヘッダーの大きさの、大きいほうを 2 のべき乗にそろえる */
    uint32_t entrySize = 0x8000;
    while (entrySize < romSize && entrySize < MUPPI_W_END) entrySize <<= 1;
    if (romCode <= 5 && (0x8000u << romCode) > entrySize) entrySize = 0x8000u << romCode;
    uint32_t entryBlocks = (entrySize + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
    if (block + entryBlocks > MUPPI_BLOCKS) return MUPPI_WE_RANGE;
    for (uint32_t b = block; b < block + entryBlocks; b++) if (c->usedBlock[b]) return MUPPI_WE_RANGE;
    if (block * MUPPI_W_BLOCK + romSize > MUPPI_W_END) return MUPPI_WE_RANGE;

    uint8_t scode = 0; uint32_t units = 0, ramBlock = 0;
    int rc = muppi_save_code(type, ramCode, &scode, &units);
    if (rc != MUPPI_WE_OK) return rc;
    if (units) {
        rc = muppi_map_sram_alloc(c->map, units, &ramBlock);
        if (rc != MUPPI_WE_OK) return rc;
    }
    uint8_t entry[3];
    rc = muppi_map_entry(type, entrySize, ramCode, block, ramBlock, entry);
    if (rc != MUPPI_WE_OK) return rc;

    int slot = c->count + 1;
    uint32_t titleLen = 0; while (titleAscii[titleLen] && titleLen < 44) titleLen++;
    uint8_t rec[512];
    rc = muppi_dir_record((uint32_t)slot, entry, "DMG -    -  ", (const uint8_t *)titleAscii, titleLen, bitmap,
                          year, month, day, hour, minute, second, rec);
    if (rc != MUPPI_WE_OK) return rc;

    uint8_t *dst = c->flash + block * MUPPI_W_BLOCK;
    for (uint32_t i = 0; i < romSize; i++) dst[i] = rom[i];
    if (fixHeader) muppi_fix_header(dst);
    uint8_t *dir = c->flash + 0x1C000 + 0x200 * (uint32_t)slot;
    for (int i = 0; i < 512; i++) dir[i] = rec[i];
    for (int i = 0; i < 3; i++) c->map[slot * 3 + i] = entry[i];
    for (uint32_t b = block; b < block + entryBlocks; b++) c->usedBlock[b] = 1;
    c->count++;
    return MUPPI_WE_OK;
}

int muppi_custom_check(const MuppiCustom *c, const uint8_t *curFlash, const uint8_t *curMap) {
    if (!c || !c->flash || !c->map || !curFlash || !curMap) return MUPPI_WE_FORMAT;
    if (c->count < 1 || c->count > MUPPI_MAX_TITLES) return MUPPI_WE_RANGE;
    if (muppi_flash_menu_kind(c->flash, MUPPI_W_END) != MUPPI_MENU_CUSTOM) return MUPPI_WE_FORMAT;
    if (c->flash[0x147] != 0x19 || c->flash[0x148] != 0x02 || !header_ok(c->flash)) return MUPPI_WE_FORMAT;
    for (int i = 0x104; i < 0x134; i++) if (c->flash[i] != curFlash[i]) return MUPPI_WE_MISMATCH;
    if (c->map[0] != 0xA8 || c->map[1] != 0x00 || c->map[2] != 0x00) return MUPPI_WE_FORMAT;
    for (int i = 24; i < 128; i++) if (c->map[i] != curMap[i]) return MUPPI_WE_MISMATCH;   /* 項目の外は温存 */
    /* 欄と項目が合い、ゲームが重ならないこと（読む側の決まりでも確かめる） */
    MuppiPlan p;
    if (muppi_cart_from_flash(c->flash, MUPPI_W_END, &p) != c->count) return MUPPI_WE_FORMAT;
    if (p.menuKind != MUPPI_MENU_CUSTOM) return MUPPI_WE_FORMAT;
    for (int n = 1; n <= MUPPI_MAX_TITLES; n++) {
        const uint8_t *slot = c->flash + 0x1C000 + 0x200 * n;
        const uint8_t *e = c->map + n * 3;
        if (n > c->count) {
            if (slot[0] == n) return MUPPI_WE_FORMAT;
            if (e[0] != 0xFF || e[1] != 0xFF || e[2] != 0xFF) return MUPPI_WE_FORMAT;
            continue;
        }
        if (slot[0] != n || (e[1] & 3) || slot[1] != (e[1] & 0x7F) / 4) return MUPPI_WE_FORMAT;
        uint32_t blocks = ((0x8000u << ((e[0] >> 2) & 7)) + MUPPI_W_BLOCK - 1) / MUPPI_W_BLOCK;
        if (slot[3] != blocks) return MUPPI_WE_FORMAT;
    }
    uint8_t used[16];
    if (muppi_map_sram_used(c->map, used) != MUPPI_WE_OK) return MUPPI_WE_FORMAT;
    return MUPPI_WE_OK;
}
