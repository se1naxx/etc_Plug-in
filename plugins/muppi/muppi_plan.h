/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_plan.h — ムッピー（G-MMC1 書き込み）の「計画」の決まり。画面にも機械にもよらない部分。
 *
 * カートの大きさ（リコ調べ、カートが届いたら実物で確かめる）：
 *   フラッシュ 1 MB = 128 KB のブロック × 8。メニューに 1 ブロック、ゲームに 7 ブロック、最大 7 本。
 *   8 ブロック全部を使う 1 本は、メニューなしで直接起動する。
 *   SRAM 128 KB = 8 KB × 16。
 * libc を使わない（Windows の DLL でも、Linux のテストでも同じソース）。 */
#ifndef MUPPI_PLAN_H
#define MUPPI_PLAN_H
#include <stdint.h>

#define MUPPI_BLOCK_SIZE   0x20000u   /* 128 KB */
#define MUPPI_BLOCKS       8
#define MUPPI_MAX_TITLES   7
#define MUPPI_SAVE_UNIT    0x2000u    /* 8 KB */
#define MUPPI_SAVE_UNITS   16

/* カートの種類の判定 */
enum { MUPPI_OK = 0, MUPPI_WARN = 1, MUPPI_NG = 2 };

typedef struct MuppiRom {
    char     title[17];      /* ヘッダーのタイトル（見える ASCII だけ） */
    uint8_t  type;           /* $0147 */
    uint32_t romSize;        /* ファイルの大きさ（バイト） */
    uint32_t ramSize;        /* $0149 から */
    uint8_t  blocks;         /* 128 KB ブロックの数（切り上げ、最低 1） */
    uint8_t  saveUnits;      /* 8 KB の数（切り上げ） */
    uint8_t  headerOk;       /* ヘッダーのチェックサムが合う */
    uint8_t  cgb;            /* カラー対応（$0143 の bit7） */
    uint8_t  compat;         /* MUPPI_OK / WARN / NG */
    const char *mapper;      /* 基板の名前（UTF-8） */
    const char *note;        /* 判定の理由（UTF-8、なければ ""） */
} MuppiRom;

/* ROM の先頭（0x150 バイト以上）と大きさから調べる。読めないヘッダーなら 0 */
int muppi_rom_info(const uint8_t *rom, uint32_t size, MuppiRom *out);
/* ヘッダーのチェックサム（$014D）を直す */
void muppi_fix_header(uint8_t *rom);

/* 書き方 */
enum { MUPPI_MODE_MENU = 0, MUPPI_MODE_DIRECT = 1 };

/* ブロック 0 のメニューの種類（読んだカートのもの） */
enum { MUPPI_MENU_NONE = 0,   /* メニューがない（8 ブロック全部で 1 本など）。自作メニューを書ける */
       MUPPI_MENU_STORE = 1,  /* 元のメニュー（NP M-MENU）。書き換えない */
       MUPPI_MENU_CUSTOM = 2  /* 自作のメニュー（MUPPI MENU） */
};

typedef struct MuppiPlan {
    int       mode;
    int       count;                      /* ゲームの数 */
    MuppiRom  games[MUPPI_MAX_TITLES];
    char      names[MUPPI_MAX_TITLES][49]; /* メニューに出す名前（UTF-8。16 字 × 3 バイト + 終端） */
    uint8_t   reserved[MUPPI_BLOCKS];      /* 1：ディレクトリにないが FF ではない（メニューに未登録）。計画では使わない */
    uint8_t   at[MUPPI_MAX_TITLES];        /* カートで読んだゲームの本当の先頭ブロック（0 = 計画で決める）。すき間があってもずらさない */
    uint8_t   muppi[MUPPI_MAX_TITLES];     /* 1：ディレクトリの記録にムッピーの印がある（画面で「（Muppi）」と出す） */
    uint8_t   menuKind;                    /* MUPPI_MENU_*（読んだカートのメニュー。計画だけのときは NONE） */
} MuppiPlan;

/* 計画の数え。blockOf[g] = ゲーム g の最初のブロック（メニューつきなら 1 から） */
typedef struct MuppiLayout {
    int usedBlocks, freeBlocks;
    int usedSaveUnits, freeSaveUnits;
    uint8_t blockOf[MUPPI_MAX_TITLES];
    const char *error;                    /* 書けない理由（UTF-8）、書けるなら 0 */
    const char *warning;                  /* 書けるが気をつけること、なければ 0 */
} MuppiLayout;

void muppi_layout(const MuppiPlan *p, MuppiLayout *out);
int  muppi_plan_add(MuppiPlan *p, const MuppiRom *r);   /* 足せたら 1（数はまだ確かめない。muppi_layout が判定） */
void muppi_plan_remove(MuppiPlan *p, int i);
void muppi_plan_move(MuppiPlan *p, int i, int to);

/* 読んだ 1 MB のブロック 0 が、どのメニューか（MUPPI_MENU_*）。
   元のメニュー（タイトル「NP M-MENU」）と自作のメニュー（「MUPPI MENU」）のどちらでもなければ NONE。
   1 MB でない・読めないときも NONE。これだけでは GB メモリカートリッジかどうかは分からない
   （地図が読めるかどうかは、本体と吸い出し機が確かめる）。 */
int muppi_flash_menu_kind(const uint8_t *flash, uint32_t size);

/* 本当のカート（吸い出した 1 MB）から、今の中身を読む。メニュー（元の「NP M-MENU」でも
   自作の「MUPPI MENU」でも）のディレクトリ
   （0x1C000 + 0x200 × n の欄 1〜7：[0] 欄番号、[1] 最初のブロック、[3] ブロック数）とゲームのヘッダーを見る。
   戻り値：ゲームの数（0〜7）。-1 = GB メモリのメニューではない、-2 = ディレクトリがおかしい（すき間・はみ出し）。
   名前はヘッダーの英数字のタイトル（メニューの絵の名前は使わない）。p->menuKind にメニューの種類が入る。 */
int muppi_cart_from_flash(const uint8_t *flash, uint32_t size, MuppiPlan *p);

#endif
