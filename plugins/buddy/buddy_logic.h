/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* 窓のいらない計算。buddy_test.c で確かめる。 */
#ifndef BUDDY_LOGIC_H
#define BUDDY_LOGIC_H
#include <stdint.h>
#include <stddef.h>
#define RATE_MAX 16

/* スライダーの場所（0 から width）と速さ（1 から 16） */
static int rate_at(int x, int width) {
    int r = 1 + (x * (RATE_MAX - 1) + width / 2) / width;
    return x < 0 || r < 1 ? 1 : r > RATE_MAX ? RATE_MAX : r;
}
static int knob_at(int rate, int width) { return (rate - 1) * width / (RATE_MAX - 1); }

/* しっぽの絵の番号（0 から n-1）。1 秒に rate 回、行って帰る。ms は振り始めてからの時間 */
static int tail_at(uint64_t ms, int rate, int n) {
    uint32_t turn = (uint32_t)((ms * (uint64_t)rate) % 1000);     /* 1 往復を 1000 に */
    uint32_t t = (turn + 250) % 1000;                             /* まんなかから振り始める */
    uint32_t up = t < 500 ? t : 1000 - t;                         /* 0 から 500 の行き帰り */
    return (int)((up * (uint32_t)(n - 1) + 250) / 500);
}

/* 覚え書きから読んだ速さとボタン。範囲の外なら、最初の値 */
#define RATE_FIRST 10
static int rate_kept(int r) { return r >= 1 && r <= RATE_MAX ? r : RATE_FIRST; }
static uint32_t buttons_kept(int b) { return b >= 0 && b <= 3 ? (uint32_t)b : 1; }                       /* 初めての時は A */

/* 同じ明るさの灰色（0xRRGGBB）。通信プレイ中の、お休みの色 */
static uint32_t gray_of(uint32_t c) {
    uint32_t y = ((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 + (c & 255) * 29 + 128) >> 8;
    return y << 16 | y << 8 | y;
}

/* art/draw.py の（長さ, 色）の並びをほどく。書いた数を返す。はみ出す分は書かない */
static size_t unpack(uint8_t *out, size_t room, const uint8_t *p, size_t n) {
    size_t at = 0;
    for (size_t i = 0; i + 1 < n; i += 2)
        for (int k = 0; k < p[i]; k++) {
            if (at >= room) return at;
            out[at++] = p[i + 1];
        }
    return at;
}
#endif
