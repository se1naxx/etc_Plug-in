/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_proto.h — Uno から来る行を読む所と、手紙の文字を直す所（OS に関係ない部分）。
 * 行の形は firmware/Hotaru_Uno/Hotaru_Uno.ino の頭に書いてある。 */
#ifndef HOTARU_PROTO_H
#define HOTARU_PROTO_H
#include <stdint.h>

#define HOTARU_MAIL     153   /* 題名 17 + 本文 17 字 x 8 行 */
#define HOTARU_COLS     17
#define HOTARU_PROTO    1     /* 話し方の版 */

enum { HT_NONE, HT_HELLO, HT_METER, HT_LIGHT, HT_GO, HT_DATA, HT_RESULT };

typedef struct {
    char     line[96];
    uint32_t n;
    int      over;             /* 長すぎる行。次の改行まで捨てる */
    /* 名乗り */
    int      hello;            /* 1 = ホタルだと分かった、-1 = ホタルだが話し方の版がちがう */
    char     fw[12];
    /* つながり具合 */
    int      heard, reached, light;
    /* 手紙 */
    uint8_t  mail[HOTARU_MAIL];
    uint8_t  have[HOTARU_MAIL];
    /* 結果 */
    int      result, steps, fixed, count;
    int      complete;         /* 1 = 153 文字がそろい、Uno も「受け取れた」と言っている */
    uint32_t bad;              /* 壊れていて捨てた行の数 */
} Hotaru;

void hotaru_init(Hotaru *h);
/* 1 文字ずつ渡す。行がそろって意味が分かったら HT_* を返す */
int  hotaru_feed(Hotaru *h, uint8_t c);

/* 手紙の n 文字を UTF-16 にする。行の終わりの空白は落とす。返り値 = 文字数（out は n+1 以上） */
int  hotaru_text(const uint8_t *src, int n, uint16_t *out);
#endif
