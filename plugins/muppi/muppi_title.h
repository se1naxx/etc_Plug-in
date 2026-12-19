/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject) */
/* muppi_title.h — メニューに出す名前の絵（8×8 の字 × 16、128×8 ドット、256 バイト）を作る。libc なし
   字の形は美咲フォント（門真なむ）。メニューのディレクトリの欄に入れる形（ゲームボーイのタイル、2 枚の面が同じ） */
#ifndef MUPPI_TITLE_H
#define MUPPI_TITLE_H
#include <stdint.h>
#define MUPPI_TITLE_CHARS 16
#define MUPPI_TITLE_BYTES (MUPPI_TITLE_CHARS * 16)
/* 名前（UTF-16、n 文字）から絵を作る。英数字・記号（半角）は全角に直す。17 文字目からは使わない（本家・自作どちらのメニューも頭の 16 字まで出す。リコ決定 2026-12-19）。
   答え：絵にできなかった字の数（その字は空白にする）。*used に使った文字数（最大 16） */
int muppi_title_bitmap(const uint16_t *s, int n, uint8_t out[MUPPI_TITLE_BYTES], int *used);
/* 本家（お店）のメニューに書くとき用：頭に（M）の印（くりぬいた M、1 字分）を置き、名前は 15 字まで。
   お店で書いたものでないことが、メニューを見ただけで分かるようにする（転売対策、リコ決定 2026-12-19）。
   自作のメニュー（Muppi メニュー）には付けない（メニューで分かるため） */
int muppi_title_bitmap_marked(const uint16_t *s, int n, uint8_t out[MUPPI_TITLE_BYTES], int *used);
/* 1 字の 8×8（1 行 1 バイト、左がビット 7）。なければ 0 */
const uint8_t *muppi_title_glyph(uint16_t c);
#endif
