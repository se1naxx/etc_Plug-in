/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* muppi_custom.h — 自作のメニュー（Muppi メニュー）を書くための、フラッシュ全部と地図の組み立て。
 *
 * 相手は、元のメニューがない GB メモリカートリッジ（8 ブロック全部で 1 本など）。
 * ブロック 0 に自作のメニュー（tools/muppi_menu で作り、muppi_menu_rom.h に入れたもの）を置き、
 * ゲームをブロック 1 から並べ、名前一覧の欄と地図の項目（項目 0 は A8 00 00）を作る。
 * できあがりは本体に渡し、本体が控え・確認画面のあと、まるごと消して書き直す（rewriteAll）。
 *
 * ロゴ（$0104〜$0133）は、メニューの ROM では 0 のままにしてある。ここで、書き込む先の
 * カート（curFlash）から写す。吸い出し機の rewriteAll は、書く中身のロゴが今のカートと
 * 同じことを、消す前に確かめる。
 *
 * メニューに出す名前には「(M)」のような印を付けない。自作のメニューそのものが目印になるため。
 * （ディレクトリの記録の MUPPI001 と、地図の書き込み記録は、今までどおり入る。）
 * libc を使わない。 */
#ifndef MUPPI_CUSTOM_H
#define MUPPI_CUSTOM_H
#include <stdint.h>
#include "../../include/muppi_write.h"

/* 本体の言語（MuppiWriter.language と同じ番号） */
enum { MUPPI_LANG_JA = 0, MUPPI_LANG_EN = 1 };

typedef struct MuppiCustom {
    uint8_t *flash;      /* 組み立て先（1 MB） */
    uint8_t *map;        /* 組み立て先（地図の前半 128 バイト） */
    int      count;      /* 足したゲームの数（欄の番号は count + 1） */
    uint8_t  usedBlock[8];
} MuppiCustom;

/* 組み立てを始める。curFlash は読んだカート全部（1 MB）、curMap は読んだ地図の前半 128 バイト。
   元のメニュー・自作のメニューがすでにあるカート、ロゴが読めないカート、地図の形がおかしいときは断る
   （MUPPI_WE_* を返す）。outFlash・outMap は呼び出し側の置き場所。 */
int muppi_custom_begin(MuppiCustom *c, int lang, const uint8_t *curFlash, const uint8_t *curMap,
                       uint8_t *outFlash, uint8_t *outMap);

/* ゲームを 1 本足す。block は置くブロック（1〜7）、bitmap はメニューに出す名前の絵（256 バイト、16 字まで。
   印は付けない）、titleAscii は名前一覧の文字の名前（ヘッダーのタイトル）。
   fixHeader が 1 なら、写したあとでヘッダーのチェックサムを直す。
   地図の項目で表せない大きさ・種類、セーブの空きがない、ほかのゲームと重なるときは断る。 */
int muppi_custom_add(MuppiCustom *c, const uint8_t *rom, uint32_t romSize, uint32_t block, int fixHeader,
                     const uint8_t bitmap[MUPPI_DIR_TITLE_BYTES], const char *titleAscii,
                     uint32_t year, uint32_t month, uint32_t day, uint32_t hour, uint32_t minute, uint32_t second);

/* できあがりを確かめる（本体に渡す前にもう一度）。ゲームが 1 本もない、メニューの題が違う、
   ロゴが今のカートと違う、地図の項目 0 が A8 00 00 でない、地図の項目の外が今の地図と違う、
   欄と項目が合わないときは断る。 */
int muppi_custom_check(const MuppiCustom *c, const uint8_t *curFlash, const uint8_t *curMap);

#endif
