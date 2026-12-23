/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_proto_test.c — 行を読む所と文字の表のテスト（Linux / macOS） */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hotaru_proto.h"
static int fails, checks;
#define OK(c) do { checks++; if (!(c)) { fails++; printf("NG %d: %s\n", __LINE__, #c); } } while (0)
static Hotaru h;
static int raw(const char *s) { int e = 0; for (; *s; s++) { int x = hotaru_feed(&h, (uint8_t)*s); if (x) e = x; } return e; }
static void wrap(char *out, const char *body) {
    uint8_t c = 0;
    for (const char *p = body; *p; p++) { c ^= (uint8_t)*p; for (int k = 0; k < 8; k++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 7) : (uint8_t)(c << 1); }
    sprintf(out, "@%s*%02X\r\n", body, c);
}
static int say(const char *body) { char b[300]; wrap(b, body); return raw(b); }
static void data(int from, int skip) {
    for (int at = from; at < HOTARU_MAIL; at += 16) {
        if (at == skip) continue;
        char b[80]; int n = sprintf(b, "D,%d,", at);
        for (int i = at; i < HOTARU_MAIL && i < at + 16; i++) n += sprintf(b + n, "%02X", i & 255);
        OK(say(b) == HT_DATA);
    }
}
static int same(const uint16_t *a, const uint16_t *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
int main(void) {
    hotaru_init(&h);
    OK(say("M,25,25,50") == HT_NONE);                      /* 名乗る前は信じない */
    OK(raw("garbage\r\n@@*\n@*\n*\n@\n") == HT_NONE);
    OK(say("H,CHIBI,L1,1") == HT_NONE && h.hello == 0);
    OK(say("H,HOTARU,MUSASHI-IR,9.0.0,2") == HT_HELLO && h.hello == -1);
    OK(say("H,HOTARU,MUSASHI-IR,0.3.0,1") == HT_HELLO && h.hello == 1 && !strcmp(h.fw, "0.3.0"));
    OK(say("M,25,24,47") == HT_METER && h.heard == 25 && h.reached == 24 && h.light == 47);
    OK(say("M,24,25,47") == HT_NONE && say("M,26,1,1") == HT_NONE && say("M,1,1") == HT_NONE);
    OK(raw("@M,25,24,47*00\r\n") == HT_NONE);
    OK(raw("@M,2") == HT_NONE && say("L") == HT_LIGHT);    /* 行の途中で切れても、次の @ から読める */
    OK(say("G") == HT_GO); data(0, -1); OK(say("R,0,3,0,153") == HT_RESULT && h.complete == 1);
    for (int i = 0; i < HOTARU_MAIL; i++) OK(h.mail[i] == (i & 255));
    OK(say("G") == HT_GO); data(0, 32); OK(say("R,0,3,0,153") == HT_RESULT && h.complete == 0);
    OK(say("G") == HT_GO); data(0, 32); data(0, 64); OK(say("R,0,3,0,153") == HT_RESULT && h.complete == 1);
    OK(say("G") == HT_GO); data(0, -1); OK(say("R,4,2,0,152") == HT_RESULT && h.complete == 0);
    OK(say("D,152,0102") == HT_NONE && say("D,200,01") == HT_NONE && say("D,0,0") == HT_NONE);
    { char b[300]; memset(b, 'x', 250); b[0] = '@'; b[250] = '\n'; b[251] = 0; OK(raw(b) == HT_NONE); OK(say("L") == HT_LIGHT); }
    srand(1); for (int i = 0; i < 2000000; i++) hotaru_feed(&h, (uint8_t)("@*,0123456789ABCDEFHMLGDR\n\r"[rand() % 28]));
    OK(h.heard >= 0 && h.heard <= 25 && h.count <= HOTARU_MAIL);
    uint16_t o[40];
    static const uint8_t a[] = { 0x48, 5, 12, 12, 15, 0x20, 0x57, 15, 18, 12, 4, 0x20, 0x20 };
    OK(hotaru_text(a, sizeof a, o) == 11 && same(o, u"Hello World"));
    static const uint8_t k[] = { 0x7E, 0x61, 0x73, 0x8A, 0x20, 0xCE, 0xC0, 0xD9, 0x2D, 0x31, 0x2D, 0x1B, 0x8D, 0x1D };
    hotaru_text(k, sizeof k, o);
    OK(same(o, u"ほあてれ ホタルー1-「ん」"));
    static const uint8_t z[] = { 0x5E + 1, 0xAF, 0xFF, 0xB0, 0x60, 0xFB, 0xA2, 0xF2, 0x8E, 0xDE };
    hotaru_text(z, sizeof z, o); OK(same(o, u"_っッヲをォぱパがガ"));
    static const uint8_t sp[17] = { 32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32 };
    OK(hotaru_text(sp, 17, o) == 0 && o[0] == 0);
    printf("hotaru_proto_test: %d checks, %d NG\n", checks, fails);
    return fails != 0;
}
