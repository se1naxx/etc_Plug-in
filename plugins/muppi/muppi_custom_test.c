/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_custom_test.c — 自作のメニューの組み立てのテスト（Linux / macOS）。ROM は作り物だけ。
   cc -std=c11 -Wall -Wextra -Werror -o /tmp/muppi_custom_test muppi_custom_test.c muppi_custom.c muppi_plan.c muppi_write.c && /tmp/muppi_custom_test */
#include <stdio.h>
#include <string.h>
#include "muppi_custom.h"
#include "muppi_plan.h"
#include "../../include/muppi_write.h"

static int npass, nfail;
#define CHECK(c, ...) do { if (c) npass++; else { nfail++; printf("  NG %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t cur[0x100000], flash[0x100000], map_[128], curMap[128];
static uint8_t rom[0x40000];

/* メニューがないカート（8 ブロック全部で 1 本）の作り物。ロゴの場所には、ロゴではない目印を入れる
   （写したかどうかを見るため。本物のロゴはこのリポジトリに置かない） */
static void make_cur(const char *title) {
    memset(cur, 0x5A, sizeof cur);
    for (int i = 0x104; i < 0x134; i++) cur[i] = (uint8_t)(0xA0 + (i & 0x1F));
    memset(cur + 0x134, 0, 15); memcpy(cur + 0x134, title, strlen(title));
    cur[0x147] = 0x1B; cur[0x148] = 0x05; cur[0x149] = 0x03;
    muppi_fix_header(cur);
    memset(curMap, 0xFF, sizeof curMap);
    curMap[0] = 0xB8; curMap[1] = 0x00; curMap[2] = 0x00;   /* 項目 0：今の 1 本（MBC5 1 MB） */
    for (int i = 0x6E; i < 0x78; i++) curMap[i] = (uint8_t)(0x30 + i);
    curMap[0x7F] = 0x00;
}

static void make_rom(const char *title, uint8_t type, uint8_t romCode, uint8_t ramCode, uint32_t size) {
    memset(rom, 0x42, sizeof rom);
    for (int i = 0x104; i < 0x134; i++) rom[i] = (uint8_t)(0xA0 + (i & 0x1F));
    memset(rom + 0x134, 0, 15); memcpy(rom + 0x134, title, strlen(title));
    rom[0x147] = type; rom[0x148] = romCode; rom[0x149] = ramCode;
    (void)size;
    muppi_fix_header(rom);
}

int main(void) {
    printf("自作のメニューの組み立てのテスト\n");
    uint8_t bm[MUPPI_DIR_TITLE_BYTES]; memset(bm, 0x3C, sizeof bm);

    make_cur("BIG GAME");
    MuppiCustom c;
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) == MUPPI_WE_OK, "メニューがないカートで始められる");
    CHECK(memcmp(flash + 0x134, "MUPPI MENU", 10) == 0 && flash[0x147] == 0x19 && flash[0x148] == 0x02,
          "ブロック 0 は自作のメニュー（MBC5 128 KB）");
    CHECK(memcmp(flash + 0x104, cur + 0x104, 0x30) == 0, "ロゴは今のカートから写した");
    CHECK(map_[0] == 0xA8 && map_[1] == 0 && map_[2] == 0, "地図の項目 0 は A8 00 00");
    CHECK(memcmp(map_ + 0x6E, curMap + 0x6E, 0x12) == 0, "地図の後ろ（0x6E〜）は温存");
    CHECK(muppi_custom_check(&c, cur, curMap) == MUPPI_WE_RANGE, "ゲームが 0 本では渡せない");

    make_rom("TETRIS", 0x00, 0x00, 0x00, 0x8000);
    CHECK(muppi_custom_add(&c, rom, 0x8000, 1, 0, bm, "TETRIS", 2026, 12, 19, 7, 0, 0) == MUPPI_WE_OK, "テトリス（ROM のみ 32 KB）をブロック 1 に");
    CHECK(memcmp(flash + 0x20000, rom, 0x8000) == 0 && flash[0x28000] == 0xFF, "ゲームの後ろは FF");
    CHECK(map_[3] == 0x00 && map_[4] == 0x04 && map_[5] == 0x00, "項目 1 は 00 04 00");
    const uint8_t *s1 = flash + 0x1C200;
    CHECK(s1[0] == 1 && s1[1] == 1 && s1[3] == 1 && memcmp(s1 + 0x3F, bm, sizeof bm) == 0, "欄 1：番号・ブロック・名前の絵（印なし、そのまま）");
    CHECK(memcmp(s1 + 0x13, "TETRIS", 6) == 0, "欄 1 の文字の名前に (M) は付かない");

    make_rom("SAVE GAME", 0x1B, 0x02, 0x03, 0x20000);   /* MBC5 128 KB、セーブ 32 KB */
    CHECK(muppi_custom_add(&c, rom, 0x20000, 2, 0, bm, "SAVE GAME", 2026, 12, 19, 7, 0, 0) == MUPPI_WE_OK, "セーブありをブロック 2 に");
    const uint8_t *s2 = flash + 0x1C400;
    CHECK(s2[2] == 0 && s2[5] == 0x00 && s2[6] == 0x01, "欄 2：セーブの枠 0、大きさ 256（128 バイト単位）");
    CHECK(muppi_custom_check(&c, cur, curMap) == MUPPI_WE_OK, "できあがりの確かめが通る");
    MuppiPlan p;
    CHECK(muppi_cart_from_flash(flash, sizeof flash, &p) == 2 && p.menuKind == MUPPI_MENU_CUSTOM, "読む側でも自作のメニューとして読める");

    /* 重なる場所・表せない種類は断る */
    make_rom("OVER", 0x00, 0x00, 0x00, 0x8000);
    CHECK(muppi_custom_add(&c, rom, 0x8000, 2, 0, bm, "OVER", 2026, 12, 19, 7, 0, 0) == MUPPI_WE_RANGE, "使っているブロックには置かない");
    make_rom("CLOCK", 0x10, 0x02, 0x03, 0x20000);
    CHECK(muppi_custom_add(&c, rom, 0x20000, 3, 0, bm, "CLOCK", 2026, 12, 19, 7, 0, 0) == MUPPI_WE_FUTURE, "時計つきはまだ表せない");

    /* 英語のメニュー */
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_EN, cur, curMap, flash, map_) == MUPPI_WE_OK, "英語でも始められる");
    uint8_t ja[0x4000]; memcpy(ja, flash, sizeof ja);
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) == MUPPI_WE_OK, "日本語でも始められる");
    CHECK(memcmp(ja, flash, sizeof ja) != 0, "日本語と英語でメニューの中身が違う");

    /* 元のメニュー・自作のメニューがあるカートには書かない */
    make_cur("NP M-MENU  MENU");
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) != MUPPI_WE_OK, "元のメニューは上書きしない");
    make_cur("MUPPI MENU");
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) != MUPPI_WE_OK, "自作のメニューがもうあれば相手にしない");
    /* ロゴが読めないカート（空）には書かない */
    make_cur("BIG GAME");
    memset(cur + 0x104, 0xFF, 0x30); muppi_fix_header(cur);
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) != MUPPI_WE_OK, "ロゴが FF のカートには書かない");
    /* 地図の形がおかしければ書かない */
    make_cur("BIG GAME"); curMap[0x7F] = 0x12;
    CHECK(muppi_custom_begin(&c, MUPPI_LANG_JA, cur, curMap, flash, map_) != MUPPI_WE_OK, "地図の形がおかしければ書かない");

    printf("%d 項目 OK、%d 項目 NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
