/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* 窓のいらない計算。rosie_test.c で確かめる。大きさは 0.1 dB きざみ（本体の口と同じ）。 */
#ifndef ROSIE_LOGIC_H
#define ROSIE_LOGIC_H
#include <stdint.h>
#include <stddef.h>
#define DB_MIN (-60)     /* 窓に出す範囲（dB） */

static int bar_at(int tenth, int width) {               /* 0.1 dB → 窓の中の場所 */
    if (tenth <= DB_MIN * 10) return 0;
    if (tenth >= 0) return width;
    return (tenth - DB_MIN * 10) * width / (-DB_MIN * 10);
}
static int line_at(int x, int width) {                  /* 窓の中の場所 → 線（dB） */
    if (x <= 0) return DB_MIN;
    if (x >= width) return 0;
    return DB_MIN + (x * -DB_MIN + width / 2) / width;
}
/* いちばん大きかった音の、すぐ上の線（dB）。音がなければ 1 を返す */
static int line_over(int tenth) {
    if (tenth <= DB_MIN * 10) return 1;
    int db = -(-tenth / 10) + 1;                         /* 切り上げに 1 dB たす */
    if (-tenth % 10 == 0) db = tenth / 10 + 1;
    return db > 0 ? 0 : db;
}
/* 覚え書きから読んだ線。範囲の外なら（手で書きかえた時など）、最初の線 */
#define LINE_FIRST (-12)
static int line_kept(int db) { return db >= DB_MIN && db <= 0 ? db : LINE_FIRST; }
static int round_db(int tenth) { return tenth < 0 ? -((-tenth + 5) / 10) : (tenth + 5) / 10; }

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
