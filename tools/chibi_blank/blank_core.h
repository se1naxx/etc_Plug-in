/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* blank_core.h — 中身の分からないカートを、読むだけで控える（窓やファイルのない部分） */
#ifndef BLANK_CORE_H
#define BLANK_CORE_H
#include "chibi_gbx.h"

#define BLANK_BANK   0x4000u
#define BLANK_BANKS  256u                       /* 4MB。売り場の表示からの仮定で、確かめた大きさではない */
#define BLANK_SIZE   (BLANK_BANK * BLANK_BANKS)

/* 全部のバンクを一度読む。backward = 1 なら後ろのバンクから。
 * カートへ書くのは、MBC5 のバンクの番号（0x2000 と 0x3000）だけ。
 * フラッシュへの命令、GB メモリの問い合わせ、ID の問い合わせ、RAM への書き込みは送らない。
 * tick は 1 バンクごとに呼ぶ（NULL でもよい） */
int blank_read(const GbxIo *io, uint8_t *buf, int backward, void (*tick)(uint32_t done));

typedef struct BlankLook {
    int      same;        /* 全部が同じ値なら 1 */
    uint8_t  value;       /* その値 */
    uint32_t period;      /* これごとに同じ中身がくり返す（くり返しがなければ BLANK_SIZE） */
    int      rest;        /* 1 番から後ろのバンクが全部同じなら 1（先頭とは比べない） */
    int      flat;        /* rest の時、その中身が 1 つの値だけなら 1（FF だけ、など） */
    uint8_t  fill;        /* flat の時の、その値 */
    uint32_t used;        /* FF だけではないバンクの数 */
    int      header;      /* 先頭のヘッダーのチェックサムが合えば 1 */
} BlankLook;
void blank_look(const uint8_t *buf, BlankLook *out);

/* 違うバイトの数。first に最初に違った場所 */
uint32_t blank_diff(const uint8_t *a, const uint8_t *b, uint32_t n, uint32_t *first);
uint32_t blank_crc32(const uint8_t *b, uint32_t n);
#endif
