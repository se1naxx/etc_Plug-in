/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_games.h — 赤外線のゲームの表。本体の一覧から来た 80 バイトで見分ける（OS に関係ない部分） */
#ifndef HOTARU_GAMES_H
#define HOTARU_GAMES_H
#include <stdint.h>
enum { GK_NONE, GK_MAIL, GK_PINBALL, GK_REMOTE /* リモコンの光を待つゲーム */, GK_GIFT /* ふしぎなおくりもの */, GK_LATER };   /* LATER = 赤外線はあるが、まだ話し方を知らない */
/* 0100-014F からゲームの種類を返す。name は 48 以上。表にない手紙のカートは、カートの題名のまま */
int hotaru_game(const uint8_t *header, int en, uint16_t *name);
#endif
