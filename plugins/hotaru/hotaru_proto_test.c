/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
 * etc_Plug-in: MusashiGB の公式プラグイン集 / official plugins for MusashiGB */
/* hotaru_proto_test.c — 行を読む所と文字の表のテスト（Linux / macOS） */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hotaru_proto.h"
#include "hotaru_pinball.h"
#include "hotaru_gift.h"
#include "hotaru_file.h"
#include "hotaru_games.h"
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
    /* ---- 書いた文字を手紙にする ---- */
    uint8_t m[HOTARU_MAIL], m2[HOTARU_MAIL]; uint16_t bad = 0;
    OK(hotaru_encode(u"Hello World", u"MusashiIR Test\r\nほたるてすと", m, &bad) == HE_OK);
    OK(!memcmp(m, a, 13) && m[17] == 0x4D && m[34] == 0x7E && m[33] == 0x20 && m[152] == 0x20);
    for (int c = 1; c < 256; c++) {                         /* どの文字も、読んで書くと元に戻る */
        uint8_t one[1] = { (uint8_t)c }; uint16_t t[2];
        if (hotaru_text(one, 1, t) == 0) continue;
        OK(hotaru_encode(u"", t, m, &bad) == HE_OK && m[17] == c);
    }
    OK(hotaru_encode(u"ホタルー１！", u"　Ａ", m, &bad) == HE_OK && hotaru_text(m, 17, o) == 6 && same(o, u"ホタルー1!") && m[17] == ' ' && m[18] == 'A');
    /* 「、」「。」。画面の文字盤で「ー 、 . ！」を打つと 2D 2C 2E 21 になる */
    OK(hotaru_encode(u"てすと、です。", u"ー", m, &bad) == HE_CHAR);
    OK(hotaru_encode(u"てすと、です。", u"あ、ー", m, &bad) == HE_CHAR);   /* 長音は、かなのすぐ後だけ */
    OK(hotaru_encode(u"てすと、です。", u"1、000､2｡", m, &bad) == HE_OK && m[3] == 0x2C && m[6] == 0x2E && m[18] == 0x2C && m[22] == 0x2C && m[24] == 0x2E);
    OK(hotaru_text(m, 17, o) == 7 && same(o, u"てすと、です."));
    OK(hotaru_text(m + 17, 17, o) == 8 && same(o, u"1,000,2."));
    OK(hotaru_encode(u"てすと、です.", u"", m, &bad) == HE_OK && m[3] == 0x2C && m[6] == 0x2E);   /* 受け取った文を、そのまま送り返せる */
    OK(hotaru_encode(u"漢", u"", m, &bad) == HE_CHAR && bad == 0x6F22);
    OK(hotaru_encode(u"Aー", u"", m, &bad) == HE_CHAR && bad == 0x30FC);
    OK(hotaru_encode(u"", u"", m, &bad) == HE_EMPTY && hotaru_encode(u"  ", u" \r\n ", m, &bad) == HE_EMPTY);
    OK(hotaru_encode(u"123456789012", u"", m, &bad) == HE_OK && hotaru_encode(u"1234567890123", u"", m, &bad) == HE_TITLE);
    OK(hotaru_encode(u"", u"1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n", m, &bad) == HE_OK && m[136] == '8');
    OK(hotaru_encode(u"", u"1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n9", m, &bad) == HE_BODY);
    OK(hotaru_encode(u"", u"12345678901234567X", m, &bad) == HE_OK && m[33] == '7' && m[34] == 'X');
    /* ---- Uno に預ける ---- */
    for (int i = 0; i < HOTARU_MAIL; i++) m2[i] = (uint8_t)(i * 7 + 1);
    HotaruPost q; char l[HOTARU_OUT]; uint64_t now = 1000; int lines = 0, k0;
    hotaru_post_begin(&q, m2);
    for (int i = 0; i < HOTARU_MAIL; i++) m[i] = 0;
    while (q.state == HP_LOAD && lines < 100) {
        k0 = hotaru_post_next(&q, now, l); lines++;
        OK(k0 > 0 && k0 < HOTARU_OUT - 8 && l[k0 - 1] == '\n' && hotaru_post_next(&q, now, l + 0) == 0);
        l[k0] = 0; int at = atoi(l + 3); const char *x = strchr(l + 3, ',') + 1;
        for (int i = 0; x[0] != '*'; x += 2, i++) { char z2[3] = { x[0], x[1], 0 }; m[at + i] = (uint8_t)strtol(z2, 0, 16); }
        hotaru_post_ack(&q, at == 32 ? 16 : at);             /* ちがう番号の返事では進まない */
        if (at == 32) { OK(q.at == 32); now += 600; hotaru_post_next(&q, now, l); hotaru_post_ack(&q, 32); }
    }
    OK(!memcmp(m, m2, HOTARU_MAIL) && q.state == HP_START && lines == 10);
    k0 = hotaru_post_next(&q, now, l); l[k0] = 0; OK(l[1] == 'S' && k0 == 6);
    hotaru_post_ack(&q, 200); OK(q.state == HP_RUN && hotaru_post_next(&q, now + 99999, l) == 0);
    hotaru_post_stop(&q); k0 = hotaru_post_next(&q, now, l); OK(k0 == 6 && l[1] == 'C');
    hotaru_post_ack(&q, 201); OK(q.state == HP_IDLE && hotaru_post_next(&q, now, l) == 0);
    hotaru_post_begin(&q, m2); int gave = 0;
    for (int i = 0; i < 100 && !gave; i++) { gave = hotaru_post_next(&q, now, l) < 0; now += 600; }
    OK(gave && q.state == HP_IDLE);
    OK(say("H,HOTARU,MUSASHI-IR,0.4.0,1") == HT_HELLO && say("V,SEND,1") == HT_CAP && h.canSend == 1);
    OK(say("K,144") == HT_ACK && h.ack == 144 && say("E,3") == HT_SENT && h.sent == HS_BROKEN && say("V,SEND,2") == HT_NONE);
    /* ---- ピンボールの点 ---- */
    OK(say("V,GIFT,1") == HT_CAP && h.canGift == 1 && say("V,GIFT,2") == HT_NONE);
    OK(say("V,PINBALL,1") == HT_CAP && h.canTrade == 1 && say("V,PINBALL,2") == HT_NONE);
    uint8_t pin[PIN_SIZE] = { 0x5A, 130 };
    static const uint8_t row[13] = { 0x15, 0x67, 0x71, 0x24, 0, 0, 0x1B, 0x0E, 0x0C, 1, 2, 3, 4 };
    memcpy(pin + 2 + 3 * 13, row, 13); pin[2 + 65 + 6] = 0x36; pin[2 + 65 + 7] = 0x37; pin[2 + 65 + 8] = 0x24;
    unsigned sum = 0; for (int i = 0; i < 132; i++) sum += pin[i];
    pin[132] = (uint8_t)sum; pin[133] = (uint8_t)(sum >> 8);
    OK(pin_ok(pin)); pin[40] ^= 1; OK(!pin_ok(pin)); pin[40] ^= 1; pin[0] = 0; OK(!pin_ok(pin)); pin[0] = 0x5A;
    OK(!pin_fair(pin));                         /* 名前が 00 の欄がある */
    uint8_t fair[PIN_SIZE]; memcpy(fair, pin, PIN_SIZE);
    for (int k = 0; k < 10; k++) for (int i = 6; i < 9; i++) if (!fair[2 + k * 13 + i]) fair[2 + k * 13 + i] = 0x0A;
    OK(pin_fair(fair));
    for (int k = 0; k < 10; k++) for (int i = 0; i < 9; i++) {
        uint8_t *c = fair + 2 + k * 13 + i, was = *c; int bad = 0;
        for (int v = 0; v < 256; v++) {
            int want = i < 6 ? (v & 15) < 10 && v < 0xA0 : v >= 0x0A && v <= 0x37;
            *c = (uint8_t)v; bad += pin_fair(fair) != want;
        }
        *c = was; OK(!bad);
    }
    for (int k = 0; k < 10; k++) for (int i = 9; i < 13; i++) fair[2 + k * 13 + i] = 0xFF;
    OK(pin_fair(fair));                         /* ほかの 4 文字は見ない */
    OK(pin_row(pin, 0, 3, o) == 15 && same(o, u"REC 247,167,150"));
    OK(pin_row(pin, 1, 0, o) == 5 && same(o, u"♥ 0 0"));
    hotaru_trade_begin(&q, pin, PIN_SIZE); lines = 0;
    while (q.state == HP_LOAD && lines++ < 20) { hotaru_post_next(&q, now, l); hotaru_post_ack(&q, q.at); }
    k0 = hotaru_post_next(&q, now, l); OK(lines == 10 && k0 == 6 && l[1] == 'P');
    hotaru_post_ack(&q, 200); OK(q.state == HP_START); hotaru_post_ack(&q, 202); OK(q.state == HP_RUN);
    data(0, -1); OK(hotaru_have(&h, PIN_SIZE)); hotaru_clear(&h); OK(!hotaru_have(&h, 1)); data(0, 16); OK(hotaru_have(&h, 16) && !hotaru_have(&h, 17));
    OK(say("U,2") == HT_AGAIN && h.way == 2 && say("W,3") == HT_CAP && h.way == 3);
    OK(say("Q,5") == HT_TRADED && h.traded == HQ_UNSURE && say("Q") == HT_NONE);
    /* ---- リモコンの光 ---- */
    OK(say("V,REMOTE,1") == HT_CAP && h.canBurst == 1 && say("V,REMOTE,2") == HT_NONE);
    OK(say("B,FFFFFFF0,000008CA0AFC008C") == HT_BURST && h.bursts == 2 && h.at[0] == 0xFFFFFFF0u && h.len[0] == 9000 && h.at[1] == 0xFFFFFFF0u + 11248 && h.len[1] == 560);
    OK(say("B,00000000,0000008C0000008C0000008C0000008C0000008C0000008C0000008C0000008C") == HT_BURST && h.bursts == 8);
    OK(say("B,00000000,0000008C0000008C0000008C0000008C0000008C0000008C0000008C0000008C0000008C") == HT_NONE);
    OK(say("B,00000000,") == HT_NONE && say("B,0000000,0000008C") == HT_NONE && say("B,00000000,0000008") == HT_NONE && say("B,00000000,00000000") == HT_NONE && say("B,00000000,000G008C") == HT_NONE);
    /* ---- KISS メニューのファイル ---- */
    OK(say("V,FILE,1") == HT_CAP && h.canFile == 1 && say("V,FILE,2") == HT_NONE);
    hotaru_clear(&h);
    static uint8_t fl[FILE_BYTES]; uint8_t ml[HOTARU_MAIL];
    fl[0] = 4; fl[1] = 0x81; fl[2] = 0x0F; fl[3] = 'A'; fl[4] = 'B'; for (int i = 0; i < FILE_BODY; i++) fl[FILE_AT_BODY + i] = (uint8_t)(i + 1);
    for (int at = 0; at < FILE_BYTES; at += 16) {
        char b[64]; int n = sprintf(b, "F,%d,", at);
        for (int i = at; i < at + 16 && i < FILE_BYTES; i++) n += sprintf(b + n, "%02X", fl[i]);
        if (at == 96) { OK(say("N,0,13,0") == HT_FILE && !h.fileComplete); }       /* まだ足りない */
        OK(say(b) == HT_DATA);
    }
    OK(say("N,0,13,0") == HT_FILE && h.fileComplete && !memcmp(h.file, fl, FILE_BYTES) && !hotaru_have(&h, 1));
    OK(say("N,6,3,0") == HT_FILE && !h.fileComplete && h.fileResult == 6 && say("N,0,13") == HT_NONE);
    OK(say("F,192,000000000000") == HT_DATA && say("F,192,00000000000000") == HT_NONE && say("F,198,00") == HT_NONE);
    OK(file_is_letter(fl)); file_to_mail(fl, ml);
    OK(ml[0] == 'A' && ml[1] == 'B' && ml[2] == ' ' && ml[16] == ' ' && ml[17] == 1 && ml[152] == 136);
    fl[0] = 2; OK(!file_is_letter(fl)); fl[0] = 15; OK(!file_is_letter(fl)); fl[0] = 4; fl[1] = 0x80; OK(!file_is_letter(fl));
    /* ---- ゲームの表 ---- */
    uint8_t hd[80] = { 0 }; uint16_t nm[48];
    OK(hotaru_game(hd, 0, nm) == GK_NONE && !pin_is_game(hd));
    memcpy(hd + 0x34, "POKEPINBALLVPHJ", 15); OK(pin_is_game(hd) && hotaru_game(hd, 0, nm) == GK_PINBALL && same(nm, u"ポケモンピンボール"));
    memcpy(hd + 0x34, "POKEPINBALLVPHE", 15); OK(!pin_is_game(hd) && hotaru_game(hd, 0, nm) == GK_NONE);
    memset(hd + 0x34, 0, 16); memcpy(hd + 0x34, "SOME GAME ", 10); hd[0x47] = 0xFF; OK(hotaru_game(hd, 1, nm) == GK_MAIL && same(nm, u"SOME GAME"));
    memcpy(hd + 0x34, "PM_CRYSTAL\0BXTJ", 15); OK(gift_is_game(hd) && hotaru_game(hd, 0, nm) == GK_GIFT);
    memcpy(hd + 0x34, "PM_CRYSTAL\0BYTE", 15); OK(!gift_is_game(hd) && hotaru_game(hd, 0, nm) == GK_LATER);
    { uint8_t g[GIFT_SIZE]; for (int k = 0; k < GIFT_SIZE; k++) g[k] = (uint8_t)(k < GIFT_A ? k : k - GIFT_A); g[0] = 9;
      OK(gift_ok(g)); g[GIFT_A + 3] ^= 1; OK(!gift_ok(g));
      HotaruPost o; char l[HOTARU_OUT]; hotaru_gift_begin(&o, g, GIFT_SIZE);
      for (int k = 0; k < 160; k += 16) { OK(hotaru_post_next(&o, 1, l) > 0 && l[1] == 'T'); hotaru_post_ack(&o, k); }
      OK(hotaru_post_next(&o, 1, l) > 0 && l[1] == 'O' && o.state == HP_START);
      hotaru_post_ack(&o, 202); OK(o.state == HP_START); hotaru_post_ack(&o, 203); OK(o.state == HP_RUN); }
    memcpy(hd + 0x34, "POKEMON CARD GB", 15); OK(hotaru_game(hd, 1, nm) == GK_LATER && same(nm, u"Pokemon Card GB"));
    memset(hd + 0x34, 0, 16); memcpy(hd + 0x34, "C-ALIEN", 7); OK(hotaru_game(hd, 0, nm) == GK_REMOTE && same(nm, u"ちっちゃいエイリアン"));
    printf("hotaru_proto_test: %d checks, %d NG\n", checks, fails);
    return fails != 0;
}
