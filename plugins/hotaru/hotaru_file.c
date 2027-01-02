/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
#include "hotaru_file.h"

/* ---- 光 ---- 長さは us。本体の手紙の口（ir_letter.go）と同じ数字 */
typedef struct { const ToolLight *l; int64_t now; int32_t led, seen; int nod, dead; } Wire;
#define US(us) ((int64_t)(us) * TOOL_LIGHT_HZ / 1000000)

static void step(Wire *w, int64_t max) {
    int32_t out = w->seen, el = w->l->run(w->l->ctx, (int32_t)max, w->led, &out);
    if (el < 0) { w->dead = 1; return; }
    w->now += el; w->seen = out;
    if (out) w->nod = 1;
}
static void wait_us(Wire *w, int us) { for (int64_t e = w->now + US(us); w->now < e && !w->dead;) step(w, e - w->now); }
static int until(Wire *w, int want, int us) {
    int64_t e = w->now + US(us);
    while (w->seen != want) { if (w->dead || w->now >= e) return 0; step(w, e - w->now); }
    return 1;
}
static void flash(Wire *w, int us) { w->led = 1; wait_us(w, us); w->led = 0; }
static void pulse(Wire *w, int dark) { flash(w, 50); wait_us(w, dark); }
static void bits(Wire *w, int v) { for (int b = 0x80; b; b >>= 1) pulse(w, v & b ? 145 : 58); }

/* あいさつ */
static void say_hello(Wire *w, int v) { wait_us(w, 150); bits(w, v); pulse(w, 260); pulse(w, 0); }
static int hear_hello(Wire *w, int first) {
    if (!until(w, 1, first) || !until(w, 0, 400)) return -1;
    int64_t e = w->now; int n = 0, v = 0;
    for (;;) {
        if (!until(w, 1, 400) || !until(w, 0, 200)) return -1;
        int64_t p = w->now - e; e = w->now;
        if (p >= US(230)) return n >= 8 ? v & 0xFF : -1;
        if (++n > 9) return -1;
        v = v << 1 | (p >= US(140));
    }
}
static int call(Wire *w) {              /* こちらから呼ぶ */
    for (int i = 0, ok = 0; i < 120 && !w->dead; i++) {
        say_hello(w, 0xAA);
        if (hear_hello(w, 2300) != 0x55) continue;
        if (++ok < 6) { wait_us(w, 2600); continue; }
        say_hello(w, 0xC3);
        if (hear_hello(w, 2300) == 0x3C) return 1;
    }
    return 0;
}
static int answer(Wire *w) {            /* 呼ばれる */
    for (int i = 0; i < 120 && !w->dead; i++) {
        if (hear_hello(w, 6000) != 0xAA) continue;
        say_hello(w, 0x55);
        if (hear_hello(w, 3000) != 0xC3) continue;
        say_hello(w, 0x3C);
        wait_us(w, 200);
        return 1;
    }
    return 0;
}

/* 中身。1 文字ごとに、光でうなずき合う */
static int put(Wire *w, int v) {
    w->nod = 0; flash(w, 220); wait_us(w, 250);
    if (!w->nod) return 0;
    bits(w, v); pulse(w, 0); wait_us(w, 400);
    return 1;
}
static int get(Wire *w) {
    if (!until(w, 1, 6000)) return -1;
    flash(w, 220);
    if (!until(w, 0, 1000)) return -1;
    int64_t e = w->now; int n = 0, v = 0;
    for (int first = 1500; until(w, 1, first) && until(w, 0, 110); first = 260) {
        int64_t p = w->now - e; e = w->now;
        if (n && p >= US(205)) return -1;
        v = v << 1 | (p >= US(140)); n++;
    }
    return n == 8 || n == 9 ? v & 0xFF : -1;
}

static int put_block(Wire *w, const uint8_t *p, int n) {
    uint8_t s = 0;
    for (int i = 0; i < n; i++) { uint8_t c = p ? p[i] : 0; if (!put(w, c)) return 0; s = (uint8_t)(s + c); }
    return put(w, (uint8_t)-s);
}
static int get_block(Wire *w, uint8_t *p, int n) {
    uint8_t s = 0;
    for (int i = 0; i <= n; i++) { int c = get(w); if (c < 0) return 0; if (i < n) p[i] = (uint8_t)c; s = (uint8_t)(s + c); }
    return s == 0;
}

/* ---- ファイル ---- */
int file_is_letter(const uint8_t *f) {
    return f[0] > 2 && f[0] <= FILE_NAME_MAX && f[1] == 0x81 && f[2] == 0x0F;
}

void file_to_mail(const uint8_t *f, uint8_t *mail) {
    for (int i = 0; i < 17; i++) mail[i] = i < f[0] - 2 ? f[3 + i] : ' ';
    for (int i = 0; i < FILE_BODY; i++) mail[17 + i] = f[FILE_AT_BODY + i];
}

static int order(Wire *w, int cmd, int l, int h, int e, int d, int c, int b) {
    const uint8_t o[8] = { 0x30, (uint8_t)cmd, (uint8_t)l, (uint8_t)h, (uint8_t)e, (uint8_t)d, (uint8_t)c, (uint8_t)b };
    return call(w) && put(w, 'H') && put(w, 'u') && put_block(w, o, 8);
}
/* 相手の決まった場所に 1 文字書く（いま何段目かを知らせる）。返事は確かめ算と同じ数 */
static int stage(Wire *w, int v, int b) {
    const uint8_t c = (uint8_t)v;
    return order(w, 0x0B, 0, 0xCE, 0, 0xCE, 1, b) && put_block(w, &c, 1) && get(w) == (uint8_t)-c;
}
static int reply(Wire *w, uint8_t *st) { return answer(w) && get_block(w, st, 8); }

/* 命令の並びと場所は、ゲーム（KISS メニューの「送信」）が送る時と同じ。
 * box は、相手が返してくる見出し。封筒の絵などが入っているので、そのまま返す。ここには何も持たない */
int32_t file_talk(void *user, const ToolLight *l) {
    static const uint8_t menu[12] = { 'G', 'B', ' ', 'K', 'I', 'S', 'S', ' ', 'M', 'E', 'N', 'U' };
    const uint8_t *f = user;
    uint8_t me[16], st[8], box[256];
    Wire wire = { l, 0, 0, 0, 0, 0 }, *w = &wire;
    int n = f[0];
    if (!file_is_letter(f)) return FILE_E_OTHER;
    if (!order(w, 0x08, 0, 0xCE, 0, 0xCE, sizeof me, 0) || !answer(w) || !get_block(w, me, sizeof me)) return FILE_E_OTHER;
    for (int i = 0; i < 12; i++) if (me[2 + i] != menu[i]) return FILE_E_OTHER;
    int slot = me[15];                                             /* 選んである棚 */
    if (!stage(w, 1, 0) || !order(w, 0x00, 0, 0xCE, 0, 0xCE, 1, 0)) return FILE_E_CUT;
    wait_us(w, 240000);
    /* 同じ名前をさがす。90 = ない */
    if (!order(w, 0x02, 0, 0xC7, 0x0C, 0xC5, n, 0) || !put_block(w, f + 1, n) || !reply(w, st) || !get_block(w, box, 256)) return FILE_E_CUT;
    if (st[0] != 0x90) return FILE_E_HAVE;
    if (!stage(w, 5, slot)) return FILE_E_CUT;
    /* 作る */
    box[10] = 0xFF;
    if (!order(w, 0x03, 0, 0xC7, FILE_BODY, 0, slot, 1) || !put_block(w, box, 256) || !reply(w, st) || !get_block(w, box, 256)) return FILE_E_CUT;
    if (st[0] != 0x80 || st[3] != 0xC5 || st[4] != 0x0C || st[5] != 0xC5) return FILE_E_CUT;
    if (!order(w, 0x08, 0, 0xCE, 0xFC, 0xDF, 2, st[7]) || !answer(w) || !get_block(w, box, 2)) return FILE_E_CUT;
    /* 見出しの続き、本文、しめくくり */
    if (!order(w, 0x04, 0, 0xC5, 0xD2, 0xFF, FILE_HEAD, 0) || !reply(w, st) || st[0] != 0xC0) return FILE_E_CUT;
    if (!order(w, 0x0A, 0, 0xC5, 0, 0xC6, FILE_HEAD, 0) || !put_block(w, f + FILE_AT_HEAD, FILE_HEAD) || !reply(w, st) || st[0] != 0x80) return FILE_E_CUT;
    if (!order(w, 0x0A, 0, 0xC5, 0, 0xC6, FILE_BODY, 0) || !put_block(w, f + FILE_AT_BODY, FILE_BODY) || !reply(w, st) || st[0] != 0x80) return FILE_E_CUT;
    if (!order(w, 0x04, 0x0B, 0xC5, 0xD0 - n, 0xFF, 0, 0) || !reply(w, st) || st[0] != 0xC0) return FILE_E_CUT;
    if (!order(w, 0x0A, 0, 0xC5, 0x0A, 0xC5, 1, 0) || !put_block(w, f + FILE_AT_LAST, 1) || !reply(w, st) || st[0] != 0x80) return FILE_E_CUT;
    if (!stage(w, 2, 0)) return FILE_E_CUT;
    wait_us(w, 240000);
    if (!order(w, 0x00, 0, 0xCE, 0, 0xCE, 1, 0)) return FILE_E_CUT;
    wait_us(w, 2600);
    return w->dead ? FILE_E_CUT : TOOL_TALK_COMMIT;
}
