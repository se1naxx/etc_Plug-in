/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
#include "hotaru_pinball.h"

int pin_is_game(const uint8_t *h) {
    static const char t[] = "POKEPINBALLVPHJ";         /* 0134-0142。後ろの 4 文字がゲームの番号 */
    for (int i = 0; i < 15; i++) if (h[0x34 + i] != (uint8_t)t[i]) return 0;
    return 1;
}

int pin_ok(const uint8_t *p) {
    uint32_t sum = 0;
    for (int i = 0; i < PIN_SIZE - 2; i++) sum += p[i];
    return p[0] == 0x5A && p[1] == PIN_SIZE - 4 && p[PIN_SIZE - 2] == (uint8_t)sum && p[PIN_SIZE - 1] == (uint8_t)(sum >> 8);
}

int pin_fair(const uint8_t *p) {
    for (int k = 0; k < 2 * PIN_RANKS; k++) {
        const uint8_t *r = p + 2 + k * 13;
        for (int i = 0; i < 6; i++) if ((r[i] & 15) > 9 || r[i] >> 4 > 9) return 0;
        for (int i = 6; i < 9; i++) if (r[i] < 0x0A || r[i] > 0x37) return 0;
    }
    return 1;
}

/* ゲームの名前入れの画面の並び。0A から */
static uint16_t name_char(uint8_t c) {
    static const uint16_t t[] = { '!', '?', '/', '-', 0x30FB, '.', '\'', '&', 0x2665, ' ' };
    if (c >= 0x0A && c <= 0x23) return (uint16_t)('A' + c - 0x0A);
    if (c >= 0x24 && c <= 0x2D) return (uint16_t)('0' + c - 0x24);
    if (c >= 0x2E && c <= 0x37) return t[c - 0x2E];
    return '?';
}

int pin_row(const uint8_t *p, int table, int rank, uint16_t *out) {
    const uint8_t *r = p + 2 + (table * PIN_RANKS + rank) * 13;
    int n = 0, any = 0;
    for (int i = 0; i < 3; i++) out[n++] = name_char(r[6 + i]);
    out[n++] = ' ';
    /* 点は 6 文字、下の桁から 2 桁ずつ。画面では、最後に 0 が 1 つ付く */
    for (int left = 12; left >= 0; left--) {
        int d = left ? (r[(left - 1) / 2] >> ((left - 1) % 2 * 4)) & 15 : 0;
        if (!d && !any && left) continue;
        out[n++] = (uint16_t)(d < 10 ? '0' + d : '?'); any = 1;
        if (left && left % 3 == 0) out[n++] = ',';
    }
    out[n] = 0;
    return n;
}

/* ---- 光 ---- 長さは us。ハチの Pinball.h と同じ数字 */
#define BIT_ON  55
#define BIT0    108
#define BIT1    160
#define MARK_ON 112
#define HEAD    240
#define MID     121         /* 読むとき。0 = 105、1 = 138 のまんなか */
#define MARK    180         /* これより長い間かくは、まとまりの区切り */

typedef struct {
    const ToolLight *l;
    int64_t now;            /* T サイクル */
    int32_t led, seen;
    int dead;
} Wire;
#define US(us) ((int64_t)(us) * TOOL_LIGHT_HZ / 1000000)

static void step(Wire *w, int64_t until) {
    int32_t out = w->seen, el = w->l->run(w->l->ctx, (int32_t)(until - w->now), w->led, &out);
    if (el < 0) { w->dead = 1; return; }
    w->now += el; w->seen = out;
}
static void to(Wire *w, int64_t t) { while (!w->dead && w->now < t) step(w, t); }
static int change(Wire *w, int want, int us) {
    int64_t end = w->now + US(us);
    while (w->seen != want) {
        if (w->dead || w->now >= end) return 0;
        step(w, end);
    }
    return 1;
}
/* 光って、始めから all まで待つ。ずれがたまらないように、時刻を足していく */
static void flash(Wire *w, int64_t *due, int on, int all) {
    to(w, *due); w->led = 1;
    to(w, *due + US(on)); w->led = 0;
    *due += US(all);
}
static void say(Wire *w, int64_t *due, const uint8_t *p, int n, int after) {
    flash(w, due, MARK_ON, HEAD);
    for (int i = 0; i < n; i++)
        for (int b = 0x80; b; b >>= 1) flash(w, due, BIT_ON, p[i] & b ? BIT1 : BIT0);
    flash(w, due, MARK_ON, after);
}
/* n 文字読む。1 = 終わりの印まで読めた */
static int hear(Wire *w, uint8_t *to_, int n) {
    int got = 0, bits = 0; uint8_t c = 0;
    if (!change(w, 1, 5000)) return 0;
    int64_t s = w->now;
    for (;;) {
        if (!change(w, 0, 1000)) return 0;
        if (got == n) return 1;
        if (!change(w, 1, 1000)) return 0;
        int64_t p = w->now - s; s = w->now;
        if (p > US(MARK)) { if (bits) return 0; continue; }
        c = (uint8_t)(c << 1 | (p > US(MID)));
        if (++bits == 8) { to_[got++] = c; bits = 0; }
    }
}

int32_t pin_talk(void *user, const ToolLight *l) {
    PinTalk *t = user;
    Wire wire = { l, 0, 0, 0, 0 }, *w = &wire;
    if (!pin_is_game(l->header)) return PIN_E_GAME;
    t->unfair = t->give && (!pin_ok(t->mine) || !pin_fair(t->mine));
    if (t->unfair) return PIN_E_SCORE;
    step(w, 0);                                     /* いまの光を見る */
    /* 合図：112us の光が 2 つ、始まりから始まりまで 325us */
    int64_t s = w->now;
    if (!w->seen || !change(w, 0, 400) || !change(w, 1, 1000)) return PIN_E_LIGHT;
    int64_t p = w->now - s;
    if (p < US(300) || p > US(350) || !change(w, 0, 400)) return PIN_E_LIGHT;
    int64_t due = w->now + US(160);
    flash(w, &due, 112, 225); flash(w, &due, 112, 112);
    if (!hear(w, t->got, PIN_SIZE) || !pin_ok(t->got)) return PIN_E_LOST;
    if (!pin_fair(t->got)) { t->unfair = 1; return PIN_E_SCORE; }
    if (!t->give) return TOOL_TALK_HOLD;
    static const uint8_t ok = 0; uint8_t back = 0xFF;
    due = w->now + US(150);
    say(w, &due, &ok, 1, 426);
    say(w, &due, t->mine, 2, 230);
    say(w, &due, t->mine + 2, PIN_SIZE - 4, 235);
    say(w, &due, t->mine + PIN_SIZE - 2, 2, MARK_ON);
    if (!hear(w, &back, 1) || back) return PIN_E_LOST;
    return w->dead ? PIN_E_LOST : TOOL_TALK_COMMIT;
}
