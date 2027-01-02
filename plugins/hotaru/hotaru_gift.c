/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_gift.c — 説明は hotaru_gift.h。
 * 光の形は、ムサシの中のクリスタル 2 本を向かい合わせて、光だけを測って決めた（2027-01-01）。ゲームの中身は読んでいない。
 *
 *   呼びかけ：122us の光を 2 つ（始まりから始まりまで 732us）。相手も同じ 2 つで答える
 *   1 文字　：始まりから始まりまで、183us = 0、366us = 1。上の桁から
 *   まとまり：始めの印 122us（次の光まで 916us）、文字、終わりの印 137us（次のまとまりまで 778us）
 *   1 回の話：[5A 長さ] [中身] [5A + 長さ + 中身 の合計 2 文字]。受け取ったら 6C を返す。
 *             そのあと、長さ 0 の話を送り、もう一度 6C
 *   ぜんぶで：先に押した側から、CA → AC（答える側）→ 15 文字 → CA（答える側）→ AC → 15 文字（答える側）→ 長さ 0。
 *             同じことを、43 文字でもう一度 */
#include "hotaru_gift.h"

int gift_is_game(const uint8_t *h) {
    static const char t[] = "PM_CRYSTAL\0BXTJ";       /* 0134-0142。後ろの 4 文字がゲームの番号（J = 日本版） */
    for (int i = 0; i < 15; i++) if (h[0x34 + i] != (uint8_t)t[i]) return 0;
    return 1;
}
int gift_ok(const uint8_t *p) {
    for (int i = 1; i < GIFT_A; i++) if (p[i] != p[GIFT_A + i]) return 0;
    return 1;
}

typedef struct { const ToolLight *l; int64_t now, end; int32_t led, seen; int dead; } Wire;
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
static void flash(Wire *w, int64_t *due, int on, int all) {
    to(w, *due); w->led = 1;
    to(w, *due + US(on)); w->led = 0;
    w->end = w->now; *due += US(all);
}
static void part(Wire *w, int64_t *due, const uint8_t *p, int n, int last) {
    flash(w, due, 122, n ? 916 : 748);
    for (int i = 0; i < n; i++) for (int b = 0x80; b; b >>= 1) flash(w, due, 65, p[i] & b ? 366 : 183);
    flash(w, due, 137, last ? 137 : 778);
}
/* 次の光り始めまでの時間（us）。来なければ -1。光っている所から始めて、光り始めた所で終わる */
static int gap(Wire *w, int max) {
    int64_t s = w->now;
    if (!change(w, 0, 400) || !change(w, 1, max)) return -1;
    return (int)((w->now - s) * 1000000 / TOOL_LIGHT_HZ);
}
/* n 文字のまとまりを 1 つ読む。終わりの印まで読めたら 1 */
static int hear(Wire *w, uint8_t *o, int n, int first) {
    if (!change(w, 1, first) || gap(w, 1200) < 600) return 0;
    for (int i = 0; i < n; i++) {
        uint8_t c = 0;
        for (int k = 0; k < 8; k++) {
            int p = gap(w, 560);
            if (p < 0) return 0;
            c = (uint8_t)(c << 1 | (p > 275));
        }
        o[i] = c;
    }
    if (!change(w, 0, 400)) return 0;
    w->end = w->now;
    return 1;
}
static int call(Wire *w, int answer) {      /* answer = 相手の呼びかけを待って答える。0 = こちらが呼ぶ */
    int64_t due;
    if (!answer) { due = w->end + US(2411); flash(w, &due, 122, 732); flash(w, &due, 122, 122); }
    if (!change(w, 1, 20000)) return 0;
    int64_t s = w->now;
    if (!change(w, 0, 400) || !change(w, 1, 1200)) return 0;
    int64_t p = w->now - s;
    if (p < US(650) || p > US(820) || !change(w, 0, 400)) return 0;
    w->end = w->now;
    if (answer) { due = w->end + US(1907); flash(w, &due, 122, 732); flash(w, &due, 122, 122); }
    return 1;
}
static void yes(Wire *w) { static const uint8_t k = 0x6C; int64_t due = w->end + US(2563); part(w, &due, &k, 1, 1); }

static const uint8_t END[2] = { 0x5A, 0 };
/* 1 回の話を受け取る。1 = できた、0 = 切れた、-1 = 中身のない話だった（相手が、やめると決めた） */
static int take(Wire *w, uint8_t *o, int n) {
    uint8_t h[2], s[2]; uint32_t sum = 0x5A;
    if (!hear(w, h, 2, 9000) || h[0] != 0x5A) return 0;
    if (h[1]) {
        if (h[1] != n || !hear(w, o, n, 1200) || !hear(w, s, 2, 1200)) return 0;
        sum += (uint32_t)n;
        for (int i = 0; i < n; i++) sum += o[i];
        if (s[0] != (uint8_t)sum || s[1] != (uint8_t)(sum >> 8)) return 0;
        yes(w);
        if (!hear(w, h, 2, 9000)) return 0;
    } else n = -1;
    if (h[0] != 0x5A || h[1] || !hear(w, h, 0, 1200) || !hear(w, s, 2, 1200) || s[0] != 0x5A || s[1]) return 0;
    yes(w);
    return n < 0 ? -1 : 1;
}
static int give(Wire *w, const uint8_t *p, int n) {
    uint8_t h[2] = { 0x5A, (uint8_t)n }, s[2], k; uint32_t sum = 0x5Au + (uint32_t)n;
    for (int i = 0; i < n; i++) sum += p[i];
    s[0] = (uint8_t)sum; s[1] = (uint8_t)(sum >> 8);
    int64_t due = w->end + US(3952);
    part(w, &due, h, 2, 0); part(w, &due, p, n, 0); part(w, &due, s, 2, 1);
    if (!hear(w, &k, 1, 9000) || k != 0x6C) return 0;
    due = w->end + US(2579);
    part(w, &due, END, 2, 0); part(w, &due, END, 0, 0); part(w, &due, END, 2, 1);
    return hear(w, &k, 1, 9000) && k == 0x6C;
}

int32_t gift_talk(void *user, const ToolLight *l) {
    GiftTalk *t = user;
    Wire wire = { l, 0, 0, 0, 0, 0 }, *w = &wire;
    static const int at[3] = { 0, GIFT_A, GIFT_SIZE };
    static const uint8_t ca = 0xCA, ac = 0xAC;
    uint8_t c;
    t->n = 0;
    if (!gift_is_game(l->header)) return GIFT_E_GAME;
    step(w, 0);
    if (!w->seen || !call(w, 1)) return GIFT_E_LIGHT;
    for (int k = 0; k < 2; k++) {
        const uint8_t *mine = (t->give ? t->mine : t->got) + at[k];     /* 読むだけの時は、聞いた物をそのまま返す（あとで丸ごと戻る） */
        int n = at[k + 1] - at[k], r = take(w, &c, 1);
        if (r != 1 || c != ca) return r < 0 ? GIFT_E_NO : k ? GIFT_E_LOST : GIFT_E_LIGHT;
        if (!call(w, 0) || !give(w, &ac, 1) || !call(w, 1)) return GIFT_E_LOST;
        if ((r = take(w, t->got + at[k], n)) != 1) return r < 0 ? GIFT_E_NO : GIFT_E_LOST;
        t->n = at[k + 1];
        if (k && !t->give) return gift_ok(t->got) ? TOOL_TALK_HOLD : GIFT_E_LOST;
        if (!call(w, 0) || !give(w, &ca, 1) || !call(w, 1)) return GIFT_E_LOST;
        if ((r = take(w, &c, 1)) != 1 || c != ac) return r < 0 ? GIFT_E_NO : GIFT_E_LOST;
        if (!call(w, 0) || !give(w, mine, n) || !call(w, 1)) return GIFT_E_LOST;
        if (take(w, &c, 1) != -1) return GIFT_E_LOST;
        if (!k && !call(w, 1)) return GIFT_E_NO;
    }
    return w->dead ? GIFT_E_LOST : TOOL_TALK_COMMIT;
}
