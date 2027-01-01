/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_gift.h — クリスタルの「ふしぎなおくりもの」（OS に関係ない部分）。
 * 運ぶだけ。中身は 2 つのゲームが決めたものを、そのまま渡す。作る・選ぶ・書きかえる口は、ここには無い。
 * 中のゲームとの会話は、本体の口（ToolHost.talk_light）で、答える役をする。実機との会話はハチがする。 */
#ifndef HOTARU_GIFT_H
#define HOTARU_GIFT_H
#include <stdint.h>
#include "../../include/tool_plugin.h"

#define GIFT_A 15           /* 1 つ目のまとまり */
#define GIFT_B 43           /* 2 つ目のまとまり。1 つ目と同じ持ち主の名前が、また入っている */
#define GIFT_SIZE (GIFT_A + GIFT_B)
#define GIFT_TALK_MS 5000   /* 1 回の会話はふつう 0.9 秒ほど */

int  gift_is_game(const uint8_t *header);           /* 日本版のクリスタルだけ */
/* 2 つのまとまりの持ち主（番号と名前）が同じなら 1 */
int  gift_ok(const uint8_t *p);

typedef struct {
    int     give;               /* 0 = 読むだけ（止めて待つ）、1 = mine を渡して確定する */
    uint8_t mine[GIFT_SIZE];    /* 渡すもの（give の時だけ） */
    uint8_t got[GIFT_SIZE];     /* ゲームのもの */
    int     n;                  /* 読めた文字の数。どこで止まったかを知るため */
} GiftTalk;
#define GIFT_E_GAME  -30
#define GIFT_E_LIGHT -31        /* ふしぎなおくりものの光ではない */
#define GIFT_E_LOST  -32        /* 途中で読めなくなった */
#define GIFT_E_NO    -33        /* ゲームが、途中で「できない」と決めて、話をやめた */
int32_t gift_talk(void *user, const ToolLight *light);
#endif
