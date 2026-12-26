/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_pinball.h — ポケモンピンボールの点のこうかん（OS に関係ない部分）。
 * 中のゲームとの会話は、本体の口（ToolHost.talk_light）で、答える役をする。実機との会話はハチがする。 */
#ifndef HOTARU_PINBALL_H
#define HOTARU_PINBALL_H
#include <stdint.h>
#include "../../include/tool_plugin.h"

#define PIN_SIZE   134      /* 頭 2 + （点 6 + 名前 3 + ほか 4）x 5 位 x 2 台 + 検算 2 */
#define PIN_RANKS  5
#define PIN_TALK_MS 3000    /* 1 回の会話はふつう 0.3 秒ほど */

/* 0100-014F を見て、このゲームなら 1（日本版だけ。ほかの国の版は試していない） */
int  pin_is_game(const uint8_t *header);
/* 頭と検算が合っていれば 1 */
int  pin_ok(const uint8_t *p);
/* 点と名前が、ゲームで作れる形なら 1。点は 1 文字に 2 桁（00-99）、名前は名前入れの画面にある字（0A-37）だけ。
 * ゲームは形を見ずに受け取り、保存して次の相手にも渡すので、渡す前にここで止める */
int  pin_fair(const uint8_t *p);
/* 名前と点を "REC 247,167,150" の形で。table 0 = 赤、1 = 青。rank は 0 から。返り値 = 文字数（out は 32 以上） */
int  pin_row(const uint8_t *p, int table, int rank, uint16_t *out);

typedef struct {
    int     give;               /* 0 = 読むだけ（止めて待つ）、1 = mine を渡して確定する */
    uint8_t mine[PIN_SIZE];     /* 渡す点 */
    uint8_t got[PIN_SIZE];      /* ゲームの点 */
    int     unfair;             /* PIN_E_SCORE で止めたら 1。本体は、道具の細かい番号を 1 つにまとめて返す */
} PinTalk;
#define PIN_E_GAME  -20         /* 動いているのがピンボールではない */
#define PIN_E_LIGHT -21         /* ピンボールの光ではない（合図の形がちがう） */
#define PIN_E_LOST  -22         /* 途中で読めなくなった */
#define PIN_E_SCORE -23         /* 読めたが、点か名前がゲームで作れる形ではない */
/* ToolTalk.talk に渡す関数。user は PinTalk */
int32_t pin_talk(void *user, const ToolLight *light);
#endif
