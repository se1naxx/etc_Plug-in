/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
#include "hotaru_games.h"
#include "hotaru_gift.h"

/* 題名は 0134 から。比べるのは、書いてある文字の数だけ（同じ題名で始まる別の版も拾う） */
static const struct { const char *title; int kind; const uint16_t *ja, *en; } GAMES[] = {
    { "POKEPINBALLVPHJ", GK_PINBALL, (const uint16_t *)u"ポケモンピンボール", (const uint16_t *)u"Pokemon Pinball" },
    { "POKEMON CARD GB", GK_LATER,   (const uint16_t *)u"ポケモンカードGB", (const uint16_t *)u"Pokemon Card GB" },
    { "PM_CRYSTAL",      GK_GIFT,    (const uint16_t *)u"ポケットモンスター クリスタル", (const uint16_t *)u"Pokemon Crystal" },
    { "C-ALIEN",         GK_REMOTE,  (const uint16_t *)u"ちっちゃいエイリアン", (const uint16_t *)u"Chee-Chai Alien" },
    { "ROBOPON SUN",     GK_MAIL,    (const uint16_t *)u"ロボットポンコッツ 太陽", (const uint16_t *)u"Robot Ponkottsu Sun" },
};

int hotaru_game(const uint8_t *h, int en, uint16_t *name) {
    for (uint32_t g = 0; g < sizeof GAMES / sizeof GAMES[0]; g++) {
        int i = 0;
        while (GAMES[g].title[i] && h[0x34 + i] == (uint8_t)GAMES[g].title[i]) i++;
        if (GAMES[g].title[i]) continue;
        const uint16_t *s = en ? GAMES[g].en : GAMES[g].ja;
        for (i = 0; s[i] && i < 47; i++) name[i] = s[i];
        name[i] = 0;
        return GAMES[g].kind == GK_GIFT && !gift_is_game(h) ? GK_LATER : GAMES[g].kind;      /* ほかの国の版は試していない */
    }
    if (h[0x47] != 0xFE && h[0x47] != 0xFF) return GK_NONE;       /* HuC-3 / HuC-1 = 赤外線つきのカート */
    int n = 0;
    for (int i = 0x34; i < 0x43 && h[i] >= 0x20 && h[i] < 0x7F; i++) name[n++] = h[i];
    while (n && name[n - 1] == ' ') n--;
    name[n] = 0;
    return n ? GK_MAIL : GK_NONE;
}
