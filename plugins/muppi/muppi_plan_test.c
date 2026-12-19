/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_plan_test.c — ムッピーの計画の決まりのテスト（Linux / macOS）。ROM は要らない（作り物のヘッダー）。
   cc -std=c11 -Wall -Wextra -Werror -o /tmp/muppi_plan_test muppi_plan_test.c muppi_plan.c && /tmp/muppi_plan_test */
#include <stdio.h>
#include <string.h>
#include "muppi_plan.h"

static int npass, nfail;
#define CHECK(c, ...) do { if (c) npass++; else { nfail++; printf("  NG %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t rom[0x100000];

static MuppiRom make(const char *title, uint8_t type, uint32_t size, uint8_t ramCode, int cgb, int goodSum) {
    memset(rom, 0, sizeof rom);
    uint8_t *h = rom + 0x100;
    for (int i = 0; title[i] && i < 16; i++) h[0x34 + i] = (uint8_t)title[i];
    if (cgb) h[0x43] = 0x80;
    h[0x47] = type; h[0x49] = ramCode;
    muppi_fix_header(rom);
    if (!goodSum) h[0x4D] ^= 0x55;
    MuppiRom r; muppi_rom_info(rom, size, &r);
    return r;
}

static void t_rom(void) {
    MuppiRom r = make("TETRIS", 0x00, 32768, 0, 0, 1);
    CHECK(strcmp(r.title, "TETRIS") == 0 && r.blocks == 1 && r.saveUnits == 0 && r.compat == MUPPI_OK && r.headerOk, "テトリス：1 ブロック、書ける");
    r = make("POKEMON CARD GB", 0xFF, 0x100000, 3, 1, 1);
    CHECK(strcmp(r.title, "POKEMON CARD GB") == 0, "カラーの印をタイトルに入れない（%s）", r.title);
    CHECK(r.compat == MUPPI_NG && r.blocks == 8 && r.saveUnits == 4, "HuC1：書けない、8 ブロック、セーブ 4");
    r = make("PM_CRYSTAL", 0x10, 0x200000, 5, 1, 1);
    CHECK(r.compat == MUPPI_WARN && strstr(r.note, "時計") && r.blocks == 16, "MBC3＋時計：注意つきで書ける（%s）", r.note);
    r = make("ZELDA", 0x1B, 0x80000, 2, 0, 1);
    CHECK(r.compat == MUPPI_OK && r.blocks == 4 && r.saveUnits == 1, "MBC5 512 KB：4 ブロック、セーブ 1");
    r = make("GOLF", 0x06, 0x20000, 0, 0, 1);
    CHECK(r.ramSize == 512 && r.saveUnits == 1, "MBC2：セーブ 512 バイトで 1 つ分");
    r = make("HOMEBREW", 0x00, 32768, 0, 0, 0);
    CHECK(!r.headerOk && r.compat == MUPPI_OK, "チェックサムが合わない自作 ROM");
    muppi_fix_header(rom);
    MuppiRom r2; muppi_rom_info(rom, 32768, &r2);
    CHECK(r2.headerOk, "チェックサムを直せる");
    MuppiRom bad; CHECK(!muppi_rom_info(rom, 100, &bad), "小さすぎるファイルは読まない");
}

static void t_layout(void) {
    MuppiPlan p; memset(&p, 0, sizeof p);
    MuppiLayout L;
    muppi_layout(&p, &L);
    CHECK(L.error && L.usedBlocks == 1, "空：書けない、メニューだけ");
    MuppiRom a = make("GAME A", 0x1B, 0x40000, 3, 0, 1);    /* 2 ブロック、セーブ 4 */
    MuppiRom b = make("GAME B", 0x03, 0x20000, 2, 0, 1);    /* 1 ブロック、セーブ 1 */
    MuppiRom h = make("HOMEBREW", 0x00, 32768, 0, 0, 0);    /* 1 ブロック、チェックサム違い */
    muppi_plan_add(&p, &a); muppi_plan_add(&p, &b); muppi_plan_add(&p, &h);
    muppi_layout(&p, &L);
    CHECK(!L.error && L.usedBlocks == 5 && L.freeBlocks == 3, "3 本：5 ブロック使用、空き 3（%d、%d）", L.usedBlocks, L.freeBlocks);
    CHECK(L.blockOf[0] == 1 && L.blockOf[1] == 3 && L.blockOf[2] == 4, "置き場所 1・3・4");
    CHECK(L.usedSaveUnits == 5 && L.freeSaveUnits == 11, "セーブ 5 つ分");
    CHECK(L.warning && strstr(L.warning, "チェックサム"), "チェックサムの注意");
    CHECK(strcmp(p.names[2], "HOMEBREW") == 0, "メニューの名前はタイトルから");
    muppi_plan_move(&p, 2, 0);
    CHECK(strcmp(p.games[0].title, "HOMEBREW") == 0 && strcmp(p.names[0], "HOMEBREW") == 0 && strcmp(p.games[1].title, "GAME A") == 0, "並べ替え");
    muppi_plan_remove(&p, 0);
    CHECK(p.count == 2 && strcmp(p.games[0].title, "GAME A") == 0, "外す");
    /* ブロックが足りない */
    MuppiRom big = make("BIG", 0x1B, 0x80000, 0, 0, 1);    /* 4 ブロック */
    muppi_plan_add(&p, &big);
    muppi_plan_add(&p, &b);
    muppi_layout(&p, &L);
    CHECK(L.error && strstr(L.error, "足りません") && L.freeBlocks == -1, "ブロックが足りない（%s）", L.error ? L.error : "");
    /* 7 本まで */
    memset(&p, 0, sizeof p);
    for (int i = 0; i < 7; i++) CHECK(muppi_plan_add(&p, &h), "%d 本目", i + 1);
    CHECK(!muppi_plan_add(&p, &h), "8 本目は足せない");
    muppi_layout(&p, &L);
    CHECK(!L.error && L.freeBlocks == 0, "1 ブロックを 7 本：ちょうど入る");
    /* 書けない種類 */
    memset(&p, 0, sizeof p);
    MuppiRom ng = make("CARDGB", 0xFF, 0x20000, 0, 0, 1);
    muppi_plan_add(&p, &ng);
    muppi_layout(&p, &L);
    CHECK(L.error && strstr(L.error, "書けない"), "HuC1 は書けない");
    /* 8 ブロック：メニューつきでは入らない、直接起動なら入る */
    memset(&p, 0, sizeof p);
    MuppiRom full = make("FULL", 0x1B, 0x100000, 2, 0, 1);
    muppi_plan_add(&p, &full);
    muppi_layout(&p, &L);
    CHECK(L.error && strstr(L.error, "8 ブロック全部"), "1 MB はメニューつきに入らない（案内する）");
    p.mode = MUPPI_MODE_DIRECT;
    muppi_layout(&p, &L);
    CHECK(!L.error && L.freeBlocks == 0 && L.blockOf[0] == 0, "直接起動なら 8 ブロックちょうど");
    muppi_plan_add(&p, &b);
    muppi_layout(&p, &L);
    CHECK(L.error && strstr(L.error, "1 本だけ"), "直接起動は 1 本だけ");
    /* セーブが足りない */
    memset(&p, 0, sizeof p);
    MuppiRom s32 = make("S32", 0x1B, 0x20000, 3, 0, 1);      /* セーブ 4 つ分 */
    for (int i = 0; i < 5; i++) muppi_plan_add(&p, &s32);
    muppi_layout(&p, &L);
    CHECK(L.error && strstr(L.error, "セーブ"), "セーブ 20 > 16 は書けない");
}


/* 本当のカート（1 MB）から今の中身を読む */
static void t_cart(void) {
    static uint8_t f[0x100000];
    memset(f, 0xFF, sizeof f);
    memcpy(f + 0x134, "NP M-MENU  MENU", 15);
    f[0x1C000] = 0;
    uint8_t *s1 = f + 0x1C200; s1[0] = 1; s1[1] = 1; s1[2] = 0; s1[3] = 2;
    memset(f + 0x20000, 0, 0x8000);
    uint8_t *h = f + 0x20100; memcpy(h + 0x34, "HOSHINOKA-BI", 12); h[0x47] = 0x01; h[0x48] = 0x03; h[0x49] = 0;
    muppi_fix_header(f + 0x20000);
    MuppiPlan p;
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == 1 && p.count == 1 && strcmp(p.names[0], "HOSHINOKA-BI") == 0 && p.games[0].blocks == 2,
          "メニュー＋カービィ（2 ブロック）");
    MuppiLayout L; muppi_layout(&p, &L);
    CHECK(L.usedBlocks == 3 && L.freeBlocks == 5, "空きは 5 ブロック（あきメモリの画面と同じ）");
    MuppiRom t = make("TETRIS", 0x00, 32768, 0, 0, 1);
    muppi_plan_add(&p, &t); muppi_layout(&p, &L);
    CHECK(L.blockOf[1] == 3, "次に足すゲームはブロック 3 から");
    /* ブロック 3 にメニューに未登録のデータ（W1 で書いたあと）：次のゲームはブロック 4 から */
    f[0x60000] = 0x12;
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == 1 && p.reserved[3] == 1 && p.reserved[4] == 0 && p.reserved[1] == 0, "未登録のブロックが分かる");
    muppi_layout(&p, &L);
    CHECK(L.freeBlocks == 4, "未登録のブロックは空きに数えない（%d）", L.freeBlocks);
    muppi_plan_add(&p, &t); muppi_layout(&p, &L);
    CHECK(L.blockOf[1] == 4 && !L.error, "次に足すゲームはブロック 4 から（%d）", L.blockOf[1]);
    { MuppiRom big = make("BIG", 0x19, 0x80000, 0, 0, 1); muppi_plan_add(&p, &big); muppi_layout(&p, &L);
      CHECK(L.error && L.freeBlocks < 0, "未登録をよけると入らない大きさは断る（%d）", L.freeBlocks); }
    p.mode = MUPPI_MODE_DIRECT; p.count = 0; { MuppiRom e = make("E", 0x19, 0x100000, 0, 0, 1); muppi_plan_add(&p, &e); }
    muppi_layout(&p, &L);
    CHECK(L.blockOf[0] == 0 && L.freeBlocks == 0, "直接起動（全部書く）は未登録を気にしない");
    f[0x60000] = 0xFF;
    /* メニューだけでゲームが 1 本もないカート：ブロック 1〜7 は全部空き、次のゲームはブロック 1 から */
    {
        static uint8_t e[0x100000];
        memset(e, 0xFF, sizeof e); memcpy(e, f, 0x20000);           /* メニューのブロック 0 だけ */
        memset(e + 0x1C200, 0xFF, 0x200);                            /* 欄 1 も空き */
        MuppiPlan q;
        CHECK(muppi_cart_from_flash(e, sizeof e, &q) == 0 && q.count == 0, "メニューだけ：ゲーム 0 本");
        int nr = 0; for (int b = 0; b < MUPPI_BLOCKS; b++) nr += q.reserved[b];
        CHECK(nr == 0, "メニューだけ：未登録のブロックはない");
        muppi_layout(&q, &L);
        CHECK(L.freeBlocks == 7 && L.usedBlocks == 1, "メニューだけ：空き 7 ブロック（%d）", L.freeBlocks);
        muppi_plan_add(&q, &t); muppi_layout(&q, &L);
        CHECK(L.blockOf[0] == 1 && !L.error, "メニューだけ：最初のゲームはブロック 1 から（%d）", L.blockOf[0]);
    }
    s1[1] = 2;   /* すき間：ブロック 1 を飛ばして、ブロック 2 から（メニューは受け付ける。2026-12-12 ミューズのシミュレーション） */
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == 1 && p.reserved[1] == 1 && p.reserved[2] == 0,
          "すき間のあるディレクトリも読める。飛ばしたブロックに中身があれば未登録");
    muppi_layout(&p, &L);
    CHECK(L.blockOf[0] == 2 && L.freeBlocks == 4, "すき間があっても、ゲームは本当の場所に出す（%d、空き %d）", L.blockOf[0], L.freeBlocks);
    muppi_plan_add(&p, &t); muppi_layout(&p, &L);
    CHECK(L.blockOf[1] == 4, "次に足すゲームは、そのあと（%d）", L.blockOf[1]);
    s1[1] = 0;
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == -2, "メニューのブロック 0 に重なる欄は -2");
    s1[1] = 1; s1[3] = 9;
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == -2, "はみ出すディレクトリは -2");
    s1[3] = 2; f[0x134] = 'X';
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == -1, "GB メモリのメニューでなければ -1");
    CHECK(muppi_flash_menu_kind(f, sizeof f) == MUPPI_MENU_NONE, "メニューがないカートは NONE（自作メニューを書ける相手）");
    CHECK(muppi_cart_from_flash(f, 0x80000, &p) == -1, "1 MB でなければ -1");
    /* 自作のメニュー（MUPPI MENU）も、元のメニューと同じ形で読める */
    memset(f + 0x134, 0, 15); memcpy(f + 0x134, "MUPPI MENU", 10);
    CHECK(muppi_flash_menu_kind(f, sizeof f) == MUPPI_MENU_CUSTOM, "自作のメニューは CUSTOM");
    CHECK(muppi_cart_from_flash(f, sizeof f, &p) == 1 && p.menuKind == MUPPI_MENU_CUSTOM
          && p.count == 1 && strcmp(p.names[0], "HOSHINOKA-BI") == 0, "自作のメニューの中身も読める");
    memset(f + 0x134, 0, 15); memcpy(f + 0x134, "NP M-MENU  MENU", 15);
    CHECK(muppi_flash_menu_kind(f, sizeof f) == MUPPI_MENU_STORE, "元のメニューは STORE");
}

int main(void) {
    t_cart();
    printf("ムッピーの計画のテスト\n");
    t_rom();
    t_layout();
    /* ムッピーの印の目じるしは、並べ替え・外すでもゲームについていく */
    {
        MuppiPlan q; memset(&q, 0, sizeof q); q.mode = MUPPI_MODE_MENU;
        MuppiRom a = make("A", 0x01, 0x20000, 0, 0, 1), b2 = make("B", 0x01, 0x20000, 0, 0, 1), c2 = make("C", 0x01, 0x20000, 0, 0, 1);
        muppi_plan_add(&q, &a); muppi_plan_add(&q, &b2); muppi_plan_add(&q, &c2);
        q.muppi[1] = 1;
        muppi_plan_move(&q, 1, 2);
        CHECK(q.muppi[2] == 1 && q.muppi[1] == 0 && q.names[2][0] == 'B', "並べ替えても印の目じるしはゲームについていく");
        muppi_plan_remove(&q, 0);
        CHECK(q.muppi[1] == 1 && q.muppi[2] == 0 && q.count == 2, "外しても印の目じるしはゲームについていく");
        muppi_plan_add(&q, &a);
        CHECK(q.muppi[2] == 0, "新しく足したゲームには印の目じるしはない");
    }
    {   /* 英語（本体の言語が英語のとき）：判定の理由と計画の誤りが英語になる。日本語に戻せる */
        extern int muppi_en;
        muppi_en = 1;
        MuppiRom r = make("PM_CRYSTAL", 0x10, 0x200000, 5, 1, 1);
        CHECK(strcmp(r.note, "The clock won't run") == 0, "英語：MBC3＋時計の注意（%s）", r.note);
        MuppiPlan e; memset(&e, 0, sizeof e); MuppiLayout lo; muppi_layout(&e, &lo);
        CHECK(lo.error && strcmp(lo.error, "No games") == 0, "英語：ゲームがない（%s）", lo.error ? lo.error : "");
        muppi_en = 0;
        muppi_layout(&e, &lo);
        CHECK(lo.error && strcmp(lo.error, "ゲームがありません") == 0, "日本語に戻る（%s）", lo.error ? lo.error : "");
    }
    printf("%d 項目 OK、%d 項目 NG\n", npass, nfail);
    return nfail ? 1 : 0;
}
